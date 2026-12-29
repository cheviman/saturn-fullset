/**
 *    Name:         document.cpp
 *    Description:  The model editor's document (#1049): the conversion, the faces' kinds and the export.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "document.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>

#include "asset/model.h"
#include "capture.h"

namespace satmodel
{
	namespace
	{
		constexpr int CORNERS = 4;
		// The sine mesh_opt.c joins two triangles within (its MESH_OPT_BEND), and the least one of a corner's turn
		// (MESH_OPT_TURN): under it a corner is on a line, or turns the other way.
		constexpr double TWIST = 1.0 / 64.0;

		struct Vector
		{
			double x, y, z;
			Vector operator-(const Vector& b) const { return { this->x - b.x, this->y - b.y, this->z - b.z }; }
			Vector operator+(const Vector& b) const { return { this->x + b.x, this->y + b.y, this->z + b.z }; }
			double dot(const Vector& b) const { return this->x * b.x + this->y * b.y + this->z * b.z; }
			Vector cross(const Vector& b) const
			{
				return { this->y * b.z - this->z * b.y, this->z * b.x - this->x * b.z, this->x * b.y - this->y * b.x };
			}
			Vector one() const
			{
				const double length = std::sqrt(this->dot(*this));
				return length > 0.0 ? Vector{ this->x / length, this->y / length, this->z / length } : Vector{ 0.0, 0.0, 0.0 };
			}
		};

		// A whole file, or nothing when it can't be read.
		std::string fileText(const std::string& path)
		{
			std::string text;
			FILE* f = std::fopen(path.c_str(), "rb");
			if(!f) return text;
			char part[4096];
			for(size_t n; (n = std::fread(part, 1, sizeof(part), f)) > 0;) text.append(part, n);
			std::fclose(f);
			return text;
		}

		// The arguments of a run, whose strings model_run may not change but takes as main's.
		int runWith(std::vector<std::string> arguments, const ModelRunAsk* ask, std::string& messages, std::string* errors = nullptr)
		{
			std::vector<char*> argv;
			for(std::string& a : arguments) argv.push_back(a.data());
			argv.push_back(nullptr);
			Capture capture;
			const int code = model_run(static_cast<int>(arguments.size()), argv.data(), ask);
			messages = capture.text();
			if(errors) *errors = capture.errors();
			return code;
		}
	}

	Document::~Document()
	{
		model_run_free(&this->_run);
		mesh_cost_free(&this->_cost);
	}

	bool Document::open(const std::string& model, const std::vector<std::string>& options)
	{
		this->_path = model;
		this->optionsRead(options);
		this->_saved = this->_left ? "" : fileText(this->_decisionsPath);
		this->_history.assign(1, this->_saved);
		this->_at = 0;
		return this->convert();
	}

	bool Document::optionsSet(const std::vector<std::string>& options)
	{
		const std::string path = this->_decisionsPath;
		const bool left = this->_left;
		this->optionsRead(options);
		return path == this->_decisionsPath && left == this->_left ? this->convert() : this->open(this->_path, options);
	}

	void Document::optionsRead(const std::vector<std::string>& options)
	{
		this->_options = options;
		this->_decisionsPath = this->_path + MESH_DECISIONS_EXTENSION;
		this->_left = false;
		for(size_t i = 0; i < options.size(); i++)
		{
			if(options[i] == "--decisions" && i + 1 < options.size()) this->_decisionsPath = options[i + 1];
			this->_left = this->_left || options[i] == "--no-decisions";
		}
	}

	bool Document::convert()
	{
		model_run_free(&this->_run);
		mesh_cost_free(&this->_cost);
		std::vector<std::string> arguments = { "satasset", MODEL_FORMAT, this->_path, "-", "-", "model" };
		arguments.insert(arguments.end(), this->_options.begin(), this->_options.end());
		const ModelRunAsk ask = { 1, this->asked(), &this->_run, &this->_cost, 0 };
		runWith(arguments, &ask, this->_messages, &this->_errors);
		this->classify();
		this->places();
		return this->isOpen();
	}

	// What satasset is asked to decide: with nothing decided and no file, no more than the first line.
	const char* Document::asked() const
	{
		return this->_left ? nullptr : this->decisions().empty() ? MESH_DECISIONS_FIRST : this->decisions().c_str();
	}

	bool Document::take(const std::string& text, int from, std::string& error)
	{
		const std::string before = this->decisions();
		const size_t at = this->_at;
		const std::vector<std::string> history = this->_history;
		this->_history.resize(at + 1);
		this->_history.push_back(text);
		this->_at++;
		this->convert();
		error.clear();
		if(!this->converted())
		{
			// The reason is the last thing satasset complained of.
			error = this->_errors.substr(0, this->_errors.find_last_not_of('\n') + 1);
			error = error.substr(error.find_last_of('\n') + 1);
			if(error.empty()) error = "the model can't be converted with it";
		}
		const MeshDecisions& decided = this->_run.decisions;
		for(int i = 0; error.empty() && i < decided.count; i++)
			if(decided.items[i].line >= from && !decided.items[i].fits) error = decided.items[i].why;
		if(error.empty()) return true;
		this->_history = history;
		this->_at = at;
		this->convert();
		return false;
	}

	bool Document::decide(const std::string& lines, std::string& error)
	{
		if(this->_left)
		{
			error = "--no-decisions leaves the model's decisions out";
			return false;
		}
		if(!this->converted())
		{
			error = "there is no converted model";
			return false;
		}
		std::string text = this->decisions().empty() ? MESH_DECISIONS_FIRST : this->decisions();
		if(text.back() != '\n') text += '\n';
		const int from = static_cast<int>(std::count(text.begin(), text.end(), '\n')) + 1;
		return this->take(text + lines, from, error);
	}

	bool Document::forget(const std::vector<int>& lines, std::string& error)
	{
		std::string text;
		const std::string& now = this->decisions();
		int number = 1;
		for(size_t at = 0; at < now.size(); number++)
		{
			const size_t end = std::min(now.find('\n', at), now.size() - 1) + 1;
			// The first line is what the file is.
			if(number == 1 || std::find(lines.begin(), lines.end(), number) == lines.end()) text += now.substr(at, end - at);
			at = end;
		}
		if(text == now)
		{
			error = "there is no such line";
			return false;
		}
		// What was decided over them may not fit any more: that is said in the list, as when the model changes.
		return this->take(text, number, error);
	}

	bool Document::undo()
	{
		if(!this->canUndo()) return false;
		this->_at--;
		this->convert();
		return true;
	}

	bool Document::redo()
	{
		if(!this->canRedo()) return false;
		this->_at++;
		this->convert();
		return true;
	}

	bool Document::save(std::string& error)
	{
		if(!this->changed()) return true;
		const std::string& text = this->decisions();
		FILE* f = std::fopen(this->_decisionsPath.c_str(), "wb");
		bool written = f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
		if(f) written = std::fclose(f) == 0 && written;
		if(!written)
		{
			error = this->_decisionsPath + " can't be written";
			return false;
		}
		this->_saved = text;
		return true;
	}

	void Document::places()
	{
		const MeshDoc& doc = this->_run.decided;
		const size_t count = this->_run.decided_done ? static_cast<size_t>(doc.v_count) : 0;
		this->_placeOf.resize(count);
		std::iota(this->_placeOf.begin(), this->_placeOf.end(), 0);
		if(count == 0) return;
		// Sorted by all their frames, the ones together are beside each other; a decision's number joins them too.
		const size_t size = static_cast<size_t>(doc.frames) * 3;
		const auto compare = [&](int a, int b)
		{
			const double* p = mesh_doc_v(&doc, a, 0);
			const double* q = mesh_doc_v(&doc, b, 0);
			for(size_t i = 0; i < size; i++)
				if(p[i] != q[i]) return p[i] < q[i] ? -1 : 1;
			return 0;
		};
		std::vector<int> order(this->_placeOf);
		std::sort(order.begin(), order.end(), [&](int a, int b) { const int c = compare(a, b); return c != 0 ? c < 0 : a < b; });
		for(size_t i = 1; i < count; i++)
			if(compare(order[i - 1], order[i]) == 0)
				this->_placeOf[static_cast<size_t>(order[i])] = this->_placeOf[static_cast<size_t>(order[i - 1])];
		std::vector<int> named(count, -1);
		for(size_t v = 0; v < count; v++)
		{
			const int set = this->_run.decisions.places ? this->_run.decisions.places[v] : -1;
			if(set < 0) continue;
			if(static_cast<size_t>(set) >= named.size()) named.resize(static_cast<size_t>(set) + 1, -1);
			int& first = named[static_cast<size_t>(set)];
			if(first < 0) first = this->_placeOf[v];
			else this->_placeOf[v] = first;
		}
	}

	bool Document::exportTo(const std::string& c, const std::string& h, const std::string& symbol, std::string& messages) const
	{
		std::vector<std::string> arguments = { "satasset", MODEL_FORMAT, this->_path, c, h, symbol };
		arguments.insert(arguments.end(), this->_options.begin(), this->_options.end());
		const ModelRunAsk ask = { 0, this->asked(), nullptr, nullptr, 0 };
		return runWith(arguments, &ask, messages) == 0;
	}

	bool Document::costsTo(const std::string& path, std::string& messages) const
	{
		std::vector<std::string> arguments = { "satasset", MODEL_FORMAT, this->_path, "-", "-", "model" };
		arguments.insert(arguments.end(), this->_options.begin(), this->_options.end());
		MeshCost cost{};
		const ModelRunAsk ask = { 0, this->asked(), nullptr, &cost, 0 };
		const bool done = runWith(arguments, &ask, messages) == 0
			&& mesh_cost_write(&cost, path.c_str(), this->_path.substr(this->_path.find_last_of("/\\") + 1).c_str()) == 0;
		mesh_cost_free(&cost);
		return done;
	}

	std::string Document::symbol() const
	{
		const size_t slash = this->_path.find_last_of("/\\");
		std::string name = this->_path.substr(slash == std::string::npos ? 0 : slash + 1);
		name = name.substr(0, name.find('.'));
		for(char& c : name)
			if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) c = '_';
		return name.empty() || (name[0] >= '0' && name[0] <= '9') ? "_" + name : name;
	}

	void Document::classify()
	{
		this->_kinds.assign(static_cast<size_t>(this->_run.face_count), FaceKind());
		const MeshDoc& doc = this->_run.decided;
		for(int f = 0; f < this->_run.face_count; f++)
		{
			const ModelRunFace& face = this->_run.faces[f];
			FaceKind& kind = this->_kinds[static_cast<size_t>(f)];
			kind.alone = face.count == 3;
			kind.problem = face.problem != 0;
			for(int frame = 0; frame < this->_run.frames && face.count == CORNERS; frame++)
			{
				Vector p[CORNERS];
				for(int k = 0; k < CORNERS; k++)
				{
					const double* v = mesh_doc_v(&doc, this->_run.vertices[face.corners[k]], frame);
					p[k] = { v[0], v[1], v[2] };
				}
				const Vector first = (p[1] - p[0]).cross(p[2] - p[0]), second = (p[2] - p[0]).cross(p[3] - p[0]);
				const Vector halves = first.one().cross(second.one());
				const double twist = first.dot(second) > 0.0 ? std::sqrt(halves.dot(halves)) : 1.0;
				const Vector normal = (first + second).one();
				bool concave = false;
				for(int k = 0; k < CORNERS; k++)
				{
					const Vector in = (p[k] - p[(k + 3) % CORNERS]).one(), out = (p[(k + 1) % CORNERS] - p[k]).one();
					concave = concave || !(in.cross(out).dot(normal) >= TWIST);
				}
				kind.concave = kind.concave || concave;
				// Two halves that look away from each other are a concave corner's, when they are in one plane.
				kind.twist = std::max(kind.twist, concave && first.dot(second) <= 0.0 && halves.dot(halves) < TWIST * TWIST ? 0.0 : twist);
			}
			kind.twisted = kind.twist > TWIST;
		}
	}

	std::vector<bool> Document::unseen(Vdp1& vdp1, const View& view, bool everywhere) const
	{
		std::vector<bool> unseen(static_cast<size_t>(this->_run.face_count), true);
		// Everywhere: sixteen turns at five heights, and from over and under it.
		constexpr int TURNS = 16;
		static const int heights[] = { 0, 0x1000, -0x1000, 0x2000, -0x2000, 0x3FC0, -0x3FC0 };
		std::vector<View> views;
		for(int height : heights)
			for(int turn = 0; everywhere && turn < TURNS; turn++)
			{
				View from = view;
				from.yaw = turn * (ANGLE_TURN / TURNS);
				from.pitch = height;
				views.push_back(from);
			}
		if(!everywhere) views.push_back(view);
		Picture picture;
		std::string error;
		for(int frame = 0; frame < this->_run.frames; frame++)
			for(const View& from : views)
			{
				if(!vdp1.draw(this->_run, frame, from, Back(), picture, error)) return std::vector<bool>(unseen.size(), false);
				for(int face : picture.face)
					if(face >= 0) unseen[static_cast<size_t>(face)] = false;
			}
		return unseen;
	}
}

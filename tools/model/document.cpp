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

		// The arguments of a run, whose strings model_run may not change but takes as main's.
		int runWith(std::vector<std::string> arguments, const ModelRunAsk* ask, std::string& messages)
		{
			std::vector<char*> argv;
			for(std::string& a : arguments) argv.push_back(a.data());
			argv.push_back(nullptr);
			Capture capture;
			const int code = model_run(static_cast<int>(arguments.size()), argv.data(), ask);
			messages = capture.text();
			return code;
		}
	}

	Document::~Document() { model_run_free(&this->_run); }

	bool Document::open(const std::string& model, const std::vector<std::string>& options)
	{
		this->_path = model;
		this->_options = options;
		return this->convert();
	}

	bool Document::convert()
	{
		model_run_free(&this->_run);
		std::vector<std::string> arguments = { "satasset", MODEL_FORMAT, this->_path, "-", "-", "model" };
		arguments.insert(arguments.end(), this->_options.begin(), this->_options.end());
		const ModelRunAsk ask = { 1, &this->_run };
		runWith(arguments, &ask, this->_messages);
		this->classify();
		return this->isOpen();
	}

	bool Document::exportTo(const std::string& c, const std::string& h, const std::string& symbol, std::string& messages) const
	{
		std::vector<std::string> arguments = { "satasset", MODEL_FORMAT, this->_path, c, h, symbol };
		arguments.insert(arguments.end(), this->_options.begin(), this->_options.end());
		return runWith(arguments, nullptr, messages) == 0;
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

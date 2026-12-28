/**
 *    Name:         edit.cpp
 *    Description:  The model editor's actions (#1049), each into the lines of the model's decisions file.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: a face's rectangle of a picture, #1083)
 *    Author:       Sebastian Toyos
 */

#include "edit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace satmodel
{
	namespace
	{
		constexpr int AXES = 3, TRIANGLE = 3, QUAD = 4;

		const MeshDoc& docOf(const Document& document) { return document.run().decided; }

		// Nine digits: more than the reader's distance asks for, and a coordinate typed by hand comes back as it was.
		std::string number(double value)
		{
			char text[32];
			// -0 is 0.
			std::snprintf(text, sizeof(text), "%.9g", value == 0.0 ? 0.0 : value);
			return text;
		}
		std::string vector(const double* v) { return number(v[0]) + " " + number(v[1]) + " " + number(v[2]); }
		std::string color(const int* rgb) { return std::to_string(rgb[0]) + " " + std::to_string(rgb[1]) + " " + std::to_string(rgb[2]); }
		std::string quoted(const std::string& name)
		{
			std::string out = "\"";
			for(char c : name)
			{
				if(c == '"' || c == '\\') out += '\\';
				out += c;
			}
			return out + "\"";
		}

		// The lines of one step: a point that has no number yet gets a line of its own before the one that names it.
		class Lines
		{
		public:
			explicit Lines(const Document& document) : _document(document)
			{
				const MeshDecisions& decisions = document.run().decisions;
				for(int i = 0; i < decisions.point_count; i++)
				{
					const MeshDecisionPoint& point = decisions.points[i];
					this->_next = std::max(this->_next, point.number + 1);
					if(point.vertex >= 0) this->_names.emplace(document.placeOf(point.vertex), point.number);
				}
			}
			int fresh() { return this->_next++; }
			std::string point(int vertex)
			{
				const int place = this->_document.placeOf(vertex);
				const auto found = this->_names.find(place);
				if(found != this->_names.end()) return std::to_string(found->second);
				const int name = this->fresh(), which = mesh_decisions_which(&docOf(this->_document), place);
				this->_names.emplace(place, name);
				this->_points += "point " + std::to_string(name) + " " + vector(mesh_doc_v(&docOf(this->_document), place, 0))
					+ (which > 0 ? " " + std::to_string(which) : "") + "\n";
				return std::to_string(name);
			}
			std::string points(const int* vertices, int count)
			{
				std::string out;
				for(int k = 0; k < count; k++) out += " " + this->point(vertices[k]);
				return out;
			}
			// A face's points, from its corner first.
			std::string face(int f, int first = 0)
			{
				const MeshDocFace& face = docOf(this->_document).faces[f];
				std::string out;
				for(int k = 0; k < face.count; k++) out += " " + this->point(face.corners[(k + first) % face.count]);
				return out;
			}
			// The names come first: they are of the model as it is before the step, which moves points.
			void add(const std::string& line) { this->_lines += line + "\n"; }
			bool decide(Document& document, std::string& error) const { return document.decide(this->_points + this->_lines, error); }

		private:
			const Document& _document;
			std::map<int, int> _names;
			int _next = 1;
			std::string _points, _lines;
		};

		bool right(const Document& document, const Numbers& numbers, bool points, size_t least, size_t most, std::string& error)
		{
			const std::string what = points ? "point" : "face";
			const int count = document.converted() ? points ? docOf(document).v_count : docOf(document).face_count : 0;
			for(int n : numbers)
				if(n < 0 || n >= count)
				{
					error = "there is no " + what + " " + std::to_string(n);
					return false;
				}
			if(numbers.size() < least || numbers.size() > most)
			{
				error = "it takes " + (least == most ? std::to_string(least) : std::to_string(least) + " or more") + " " + what + (least == 1 ? "" : "s");
				return false;
			}
			return true;
		}
		constexpr size_t ANY = static_cast<size_t>(-1);

		// A decision a face, in one step.
		bool eachFace(Document& document, const Numbers& faces, const char* word, const std::string& after, std::string& error)
		{
			if(!right(document, faces, false, 1, ANY, error)) return false;
			Lines lines(document);
			for(int f : faces) lines.add(word + lines.face(f) + after);
			return lines.decide(document, error);
		}

		// The quad two triangles make: the first's corners from its own first, with the second's other one in the edge they
		// share. False when they share none.
		bool quadOf(const Document& document, const Numbers& two, int* corners, std::string& error)
		{
			if(!right(document, two, false, 2, 2, error)) return false;
			const MeshDocFace& a = docOf(document).faces[two[0]];
			const MeshDocFace& b = docOf(document).faces[two[1]];
			for(int i = 0; a.count == TRIANGLE && b.count == TRIANGLE && i < TRIANGLE; i++)
				for(int j = 0; j < TRIANGLE; j++)
				{
					const auto place = [&](const MeshDocFace& face, int k) { return document.placeOf(face.corners[k % TRIANGLE]); };
					if(place(a, i) != place(b, j + 1) || place(a, i + 1) != place(b, j)) continue;
					int count = 0;
					for(int k = 0; k < TRIANGLE; k++)
					{
						corners[count++] = a.corners[k];
						if(k == i) corners[count++] = b.corners[(j + 2) % TRIANGLE];
					}
					return true;
				}
			error = "they aren't two triangles with a side between them";
			return false;
		}
		bool eachPair(Document& document, const Numbers& two, const char* word, std::string& error)
		{
			int corners[QUAD];
			if(!quadOf(document, two, corners, error)) return false;
			Lines lines(document);
			lines.add(word + lines.points(corners, QUAD));
			return lines.decide(document, error);
		}
	}

	bool facesJoin(Document& document, const Numbers& two, std::string& error) { return eachPair(document, two, "join", error); }
	bool facesFlip(Document& document, const Numbers& two, std::string& error) { return eachPair(document, two, "flip", error); }
	bool facesKeep(Document& document, const Numbers& faces, std::string& error) { return eachFace(document, faces, "keep", "", error); }
	bool facesDelete(Document& document, const Numbers& faces, std::string& error) { return eachFace(document, faces, "delete", "", error); }
	bool facesColor(Document& document, const Numbers& faces, const int* rgb, std::string& error)
	{
		return eachFace(document, faces, "color", " to " + color(rgb), error);
	}
	bool facesWarp(Document& document, const Numbers& faces, double dots, std::string& error)
	{
		return eachFace(document, faces, ("warp " + number(dots) + " for").c_str(), "", error);
	}

	bool facesPicture(Document& document, int face, const std::string* material, const double* rectangle, int first, bool mirrored,
		std::string& error)
	{
		if(!right(document, { face }, false, 1, 1, error)) return false;
		const int count = docOf(document).faces[face].count;
		if(first < 0 || first >= count)
		{
			error = "there is no corner " + std::to_string(first) + " of the face: 0 to " + std::to_string(count - 1);
			return false;
		}
		Lines lines(document);
		std::string line = "picture" + lines.face(face, first) + (material ? " material " + quoted(*material) : "") + " at";
		for(int k = 0; k < 4; k++) line += " " + number(rectangle[k]);
		lines.add(line + (mirrored ? " mirrored" : ""));
		return lines.decide(document, error);
	}

	bool facesApart(Document& document, const Numbers& faces, std::string& error)
	{
		if(!right(document, faces, false, 1, ANY, error)) return false;
		Lines lines(document);
		for(int f : faces) lines.add((docOf(document).faces[f].count == QUAD ? "split" : "keep") + lines.face(f));
		return lines.decide(document, error);
	}

	bool facesTurn(Document& document, const Numbers& faces, std::string& error)
	{
		if(!right(document, faces, false, 1, ANY, error)) return false;
		Lines lines(document);
		for(int f : faces)
		{
			if(docOf(document).faces[f].count != QUAD)
			{
				error = "a triangle has no other corner to be drawn from";
				return false;
			}
			lines.add("turn" + lines.face(f, 1));
		}
		return lines.decide(document, error);
	}

	bool facesExtrude(Document& document, const Numbers& faces, const double* by, std::string& error)
	{
		if(!right(document, faces, false, 1, ANY, error)) return false;
		Lines lines(document);
		// The points there are take their numbers before the new ones.
		std::vector<std::string> named;
		for(int f : faces) named.push_back("extrude" + lines.face(f) + " by " + vector(by) + " as");
		for(size_t i = 0; i < faces.size(); i++)
		{
			for(int k = 0; k < docOf(document).faces[faces[i]].count; k++) named[i] += " " + std::to_string(lines.fresh());
			lines.add(named[i]);
		}
		return lines.decide(document, error);
	}

	bool pointsMove(Document& document, const Numbers& points, const double* by, std::string& error)
	{
		if(!right(document, points, true, 1, ANY, error)) return false;
		Lines lines(document);
		Numbers done;
		for(int v : points)
		{
			const int place = document.placeOf(v);
			if(std::find(done.begin(), done.end(), place) != done.end()) continue;
			done.push_back(place);
			double to[AXES];
			for(int k = 0; k < AXES; k++) to[k] = mesh_doc_v(&docOf(document), place, 0)[k] + by[k];
			lines.add("move " + lines.point(place) + " to " + vector(to));
		}
		return lines.decide(document, error);
	}

	bool pointsWeld(Document& document, const Numbers& points, std::string& error)
	{
		if(!right(document, points, true, 2, ANY, error)) return false;
		// To the first, a line each: a line has room for so many.
		Lines lines(document);
		const std::string to = lines.point(points[0]);
		for(size_t i = 1; i < points.size(); i++) lines.add("weld " + to + " " + lines.point(points[i]));
		return lines.decide(document, error);
	}

	bool pointAdd(Document& document, const double* at, std::string& error)
	{
		Lines lines(document);
		lines.add("add " + std::to_string(lines.fresh()) + " " + vector(at));
		return lines.decide(document, error);
	}

	bool pointsFace(Document& document, const Numbers& points, const std::string* material, const int* rgb, std::string& error)
	{
		if(!right(document, points, true, TRIANGLE, ANY, error)) return false;
		if(points.size() > QUAD)
		{
			error = "a face has three or four points";
			return false;
		}
		Lines lines(document);
		lines.add("face" + lines.points(points.data(), static_cast<int>(points.size()))
			+ (material ? " material " + quoted(*material) : rgb ? " color " + color(rgb) : ""));
		return lines.decide(document, error);
	}

	bool materialColor(Document& document, const std::string& name, const int* rgb, std::string& error)
	{
		return document.decide("material " + quoted(name) + " to " + color(rgb) + "\n", error);
	}
	bool materialAs(Document& document, const std::string& name, const std::string& other, std::string& error)
	{
		return document.decide("material " + quoted(name) + " as " + quoted(other) + "\n", error);
	}
	bool weldNear(Document& document, double distance, std::string& error) { return document.decide("weld-near " + number(distance) + "\n", error); }
	bool mirror(Document& document, int axis, double at, std::string& error)
	{
		return document.decide(std::string("mirror ") + "xyz"[axis] + " at " + number(at) + "\n", error);
	}
	bool warp(Document& document, double dots, std::string& error) { return document.decide("warp " + number(dots) + "\n", error); }

	bool forgetUnfit(Document& document, std::string& error)
	{
		Numbers lines;
		const MeshDecisions& decisions = document.run().decisions;
		for(int i = 0; i < decisions.count; i++)
			if(!decisions.items[i].fits) lines.push_back(decisions.items[i].line);
		if(!lines.empty()) return document.forget(lines, error);
		error = "every decision fits the model";
		return false;
	}

	void outward(const Document& document, int face, double distance, double* by)
	{
		const MeshDoc& doc = docOf(document);
		const MeshDocFace& f = doc.faces[face];
		double p[AXES], q[AXES], length = 0.0;
		for(int k = 0; k < AXES; k++)
		{
			p[k] = mesh_doc_v(&doc, f.corners[2], 0)[k] - mesh_doc_v(&doc, f.corners[0], 0)[k];
			q[k] = mesh_doc_v(&doc, f.corners[f.count - 1], 0)[k] - mesh_doc_v(&doc, f.corners[1], 0)[k];
		}
		for(int k = 0; k < AXES; k++)
		{
			by[k] = p[(k + 1) % AXES] * q[(k + 2) % AXES] - p[(k + 2) % AXES] * q[(k + 1) % AXES];
			length += by[k] * by[k];
		}
		for(int k = 0; k < AXES; k++) by[k] = length > 0.0 ? by[k] / std::sqrt(length) * distance : 0.0;
	}

	const char* const EDIT_WORDS =
		"  --do <action>           changes the model, once each, in their order: numbers are of faces, or points, of --parts\n"
		"      join <f> <f>, flip <f> <f>, apart <f>..., keep <f>..., turn <f>..., delete <f>..., color <f>... to <r> <g> <b>,\n"
		"      extrude <f>... by <x> <y> <z>, extrude <f>... out <distance>, move <p>... by <x> <y> <z>, weld <p> <p>...,\n"
		"      weld-near <distance>, add <x> <y> <z>, face <p> <p> <p> [<p>] [material \"<name>\" | color <r> <g> <b>],\n"
		"      material \"<name>\" to <r> <g> <b>, material \"<name>\" as \"<other>\", mirror x|y|z at <v>,\n"
		"      picture <f> <x> <y> <w> <h> [material \"<name>\"] [from <corner>] [mirrored],\n"
		"      warp <dots> [for <f>...], forget <line>..., forget-unfit, undo, redo, save\n";

	namespace
	{
		// The words of an action, a name in double quotes one of them.
		class Words
		{
		public:
			explicit Words(const std::string& text)
			{
				std::string word;
				bool in = false, any = false;
				for(char c : text + " ")
				{
					if(c == '"') { in = !in; any = true; }
					else if(c == ' ' && !in)
					{
						if(any || !word.empty()) this->_words.push_back(word);
						word.clear();
						any = false;
					}
					else word += c;
				}
				this->bad = in;
			}
			bool is(const char* word)
			{
				if(this->_at >= this->_words.size() || this->_words[this->_at] != word) return false;
				this->_at++;
				return true;
			}
			std::string word() { return this->_at < this->_words.size() ? this->_words[this->_at++] : (this->bad = true, std::string()); }
			double real()
			{
				const std::string s = this->word();
				char* end;
				const double value = std::strtod(s.c_str(), &end);
				this->bad = this->bad || s.empty() || *end != '\0' || !std::isfinite(value);
				return value;
			}
			void reals(double* out) { for(int k = 0; k < AXES; k++) out[k] = this->real(); }
			void color(int* rgb)
			{
				for(int k = 0; k < 3; k++)
				{
					const double value = this->real();
					this->bad = this->bad || value < 0.0 || value > 255.0 || std::floor(value) != value;
					rgb[k] = this->bad ? 0 : static_cast<int>(value);
				}
			}
			Numbers numbers()
			{
				Numbers out;
				while(this->_at < this->_words.size() && !this->_words[this->_at].empty() && this->_words[this->_at][0] >= '0' && this->_words[this->_at][0] <= '9')
				{
					const double value = this->real();
					this->bad = this->bad || value > 0x7FFFFFFF || std::floor(value) != value;
					out.push_back(this->bad ? 0 : static_cast<int>(value));
				}
				return out;
			}
			// Whether all of them were taken, each right.
			bool whole() const { return !this->bad && this->_at == this->_words.size(); }
			bool bad = false;

		private:
			std::vector<std::string> _words;
			size_t _at = 0;
		};
	}

	bool editDo(Document& document, const std::string& text, std::string& error)
	{
		Words words(text);
		const std::string action = words.word();
		int rgb[3];
		double v[AXES];
		const std::string wrong = "'" + text + "' isn't an action, or lacks something";
		error = wrong;
		if(action == "save") return words.whole() && document.save(error);
		if(action == "undo" || action == "redo")
		{
			if(!words.whole()) return false;
			error = "there is nothing to " + action;
			return action == "undo" ? document.undo() : document.redo();
		}
		if(action == "add") return words.reals(v), words.whole() && pointAdd(document, v, error);
		if(action == "forget") { const Numbers lines = words.numbers(); return words.whole() && document.forget(lines, error); }
		if(action == "forget-unfit") return words.whole() && forgetUnfit(document, error);
		if(action == "picture")
		{
			const double face = words.real();
			double rectangle[4];
			for(double& side : rectangle) side = words.real();
			std::string name;
			const bool named = words.is("material");
			if(named) name = words.word();
			const double first = words.is("from") ? words.real() : 0.0;
			const bool mirrored = words.is("mirrored");
			if(!words.whole() || std::floor(face) != face || std::floor(first) != first || std::fabs(face) > 0x7FFFFFFF || std::fabs(first) > 4) return false;
			return facesPicture(document, static_cast<int>(face), named ? &name : nullptr, rectangle, static_cast<int>(first), mirrored, error);
		}
		if(action == "weld-near") { const double d = words.real(); return words.whole() && weldNear(document, d, error); }
		if(action == "warp")
		{
			const double dots = words.real();
			if(!words.is("for")) return words.whole() && warp(document, dots, error);
			const Numbers faces = words.numbers();
			return words.whole() && facesWarp(document, faces, dots, error);
		}
		if(action == "mirror")
		{
			const std::string axis = words.word();
			const int n = axis == "x" ? 0 : axis == "y" ? 1 : axis == "z" ? 2 : -1;
			if(n < 0 || !words.is("at")) return false;
			const double at = words.real();
			return words.whole() && mirror(document, n, at, error);
		}
		if(action == "material")
		{
			const std::string name = words.word();
			if(words.is("as")) { const std::string other = words.word(); return words.whole() && materialAs(document, name, other, error); }
			if(!words.is("to")) return false;
			words.color(rgb);
			return words.whole() && materialColor(document, name, rgb, error);
		}
		const Numbers numbers = words.numbers();
		if(action == "join") return words.whole() && facesJoin(document, numbers, error);
		if(action == "flip") return words.whole() && facesFlip(document, numbers, error);
		if(action == "apart") return words.whole() && facesApart(document, numbers, error);
		if(action == "keep") return words.whole() && facesKeep(document, numbers, error);
		if(action == "turn") return words.whole() && facesTurn(document, numbers, error);
		if(action == "delete") return words.whole() && facesDelete(document, numbers, error);
		if(action == "weld") return words.whole() && pointsWeld(document, numbers, error);
		if(action == "color")
		{
			if(!words.is("to")) return false;
			words.color(rgb);
			return words.whole() && facesColor(document, numbers, rgb, error);
		}
		if(action == "move" || action == "extrude")
		{
			if(action == "extrude" && words.is("out"))
			{
				const double distance = words.real();
				if(!words.whole() || !right(document, numbers, false, 1, 1, error)) return false;
				outward(document, numbers[0], distance, v);
				return facesExtrude(document, numbers, v, error);
			}
			if(!words.is("by")) return false;
			words.reals(v);
			return words.whole() && (action == "move" ? pointsMove(document, numbers, v, error) : facesExtrude(document, numbers, v, error));
		}
		if(action == "face")
		{
			if(words.is("material")) { const std::string name = words.word(); return words.whole() && pointsFace(document, numbers, &name, nullptr, error); }
			if(words.is("color")) { words.color(rgb); return words.whole() && pointsFace(document, numbers, nullptr, rgb, error); }
			return words.whole() && pointsFace(document, numbers, nullptr, nullptr, error);
		}
		return false;
	}
}

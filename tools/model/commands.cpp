/**
 *    Name:         commands.cpp
 *    Description:  satmodel's command line without a window (#1049).
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     28-12-2026 (0.2.0: --show picture, #1083)
 *    Author:       Sebastian Toyos
 */

#include "commands.h"
#include "edit.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace satmodel
{
	const char* const USAGE =
		"usage: satmodel [options] <model.obj|model.gltf|model.glb|model.dae> [satasset mesh's options]\n"
		"       With none of the first eight options, the window.\n"
		"  --draw <out.png>        the converted model, as the VDP1 draws it\n"
		"  --original <out.png>    the model as its file has it\n"
		"  --shot <out.png>        the editor's window, drawn with no display\n"
		"  --list                  the faces, and what is wrong with each\n"
		"  --export <c> <h> <symbol>  what satasset mesh writes\n"
		"  --costs <out.json>      what satasset estimates it costs, as satasset mesh --costs writes it\n"
		"  --parts                 the model's own faces and points, once its decisions are applied\n"
		"  --do <action>           changes the model, before the rest; as many as there are, in their order\n"
		"  --frames <n>[,<n>]...   the frames of the pictures, from 0; more than one add their number to the name\n"
		"  --show <mark>[,<mark>]...  over the window's pictures: wireframe, triangles, quads, unseen; edit, its tools;\n"
		"                          picture, the selected quad's picture to choose its rectangle on\n"
		"  --select <face>[,<face>]...  the converted faces the window has selected\n"
		"  --points <p>[,<p>]...   and the points, in the order they were\n"
		"  --input <what>          what the mouse or a key does in --shot's window, before it is drawn, as many as there are:\n"
		"                          click <x> <y>, ctrl+click <x> <y>, drag <x> <y> <x> <y>, press <x> <y>, move <x> <y>, release, open <model>,\n"
		"                          or a key: J, Delete, Ctrl+S\n"
		"  --enlarge <times>       each dot of --draw as a square, and --original that much finer\n"
		"  --camera <yaw> <pitch> <x> <y> <z>  the model's turn, 65536 a turn, and the camera in units, as the viewer sample's\n"
		"  --scale <n>             the model's size, times 2 to the n (with --camera; 0)\n"
		"  --fov <angle> --near <level> --far <level> --lists <count>  libmic3d's; 16384, 7, 1 and 256\n"
		"  --screen <w>x<h>        352x224\n"
		"  --back <r> <g> <b>      the back screen, 0 to 31\n";

	namespace
	{
		bool number(const char* s, long& out)
		{
			char* end;
			out = std::strtol(s, &end, 0);
			return end != s && *end == '\0';
		}
		bool numberIn(const char* s, long low, long high, int& out)
		{
			long v;
			if(!number(s, v) || v < low || v > high) return false;
			out = static_cast<int>(v);
			return true;
		}
		std::vector<std::string> split(const std::string& s)
		{
			std::vector<std::string> parts(1);
			for(char c : s)
				if(c == ',') parts.emplace_back();
				else parts.back() += c;
			return parts;
		}
		bool numbers(const char* s, long high, std::vector<int>& out)
		{
			for(const std::string& part : split(s))
			{
				int n;
				if(!numberIn(part.c_str(), 0, high, n)) return false;
				out.push_back(n);
			}
			return true;
		}
		// Units into fix16.
		bool units(const char* s, int32_t& out)
		{
			char* end;
			const double v = std::strtod(s, &end);
			if(end == s || *end != '\0' || !(std::fabs(v) < 32768.0)) return false;
			out = static_cast<int32_t>(std::floor(v * FIX16_ONE + 0.5));
			return true;
		}
	}

	bool argumentsRead(int argc, char** argv, Arguments& out, std::string& error)
	{
		int i = 1;
		for(; i < argc && std::strncmp(argv[i], "--", 2) == 0; i++)
		{
			const std::string option = argv[i];
			const int left = argc - 1 - i;
			const char* const* a = argv + i + 1;
			int takes = 1;
			bool right = left >= 1;
			if(option == "--draw" && right) out.draw = a[0];
			else if(option == "--original" && right) out.original = a[0];
			else if(option == "--shot" && right) out.shot = a[0];
			else if(option == "--costs" && right) out.costs = a[0];
			else if(option == "--list") { out.list = true; takes = 0; right = true; }
			else if(option == "--parts") { out.parts = true; takes = 0; right = true; }
			else if(option == "--do" && right) out.actions.push_back(a[0]);
			else if(option == "--input" && right) out.inputs.push_back(a[0]);
			else if(option == "--export") { takes = 3; right = left >= 3; if(right) out.exported.assign(a, a + 3); }
			else if(option == "--frames" && right) right = numbers(a[0], 65535, out.frames);
			else if(option == "--select" && right) right = numbers(a[0], 0x7FFFFFFF, out.picked);
			else if(option == "--points" && right) right = numbers(a[0], 0x7FFFFFFF, out.points);
			else if(option == "--show" && right)
			{
				for(const std::string& mark : split(a[0]))
				{
					right = right && (mark == "wireframe" || mark == "triangles" || mark == "quads" || mark == "unseen" || mark == "edit" || mark == "picture");
					out.shown.push_back(mark);
				}
			}
			else if(option == "--enlarge" && right) right = numberIn(a[0], 1, 16, out.times);
			else if(option == "--camera")
			{
				takes = 5;
				right = left >= 5 && numberIn(a[0], -65536, 65536, out.view.yaw) && numberIn(a[1], -65536, 65536, out.view.pitch)
					&& units(a[2], out.view.camera[0]) && units(a[3], out.view.camera[1]) && units(a[4], out.view.camera[2]);
				out.viewed = true;
			}
			else if(option == "--scale" && right) right = numberIn(a[0], -15, 14, out.view.scale);
			else if(option == "--fov" && right) right = numberIn(a[0], 1, 32767, out.view.fov);
			else if(option == "--near" && right) right = numberIn(a[0], 0, 7, out.view.nearLevel);
			else if(option == "--far" && right) right = numberIn(a[0], 0, 3, out.view.farLevel);
			else if(option == "--lists" && right)
				right = numberIn(a[0], 2, 16384, out.view.lists) && (out.view.lists & (out.view.lists - 1)) == 0;
			else if(option == "--screen" && right)
			{
				char* end;
				const long w = std::strtol(a[0], &end, 10);
				long h = 0;
				right = *end == 'x' && number(end + 1, h) && w >= 8 && w <= 512 && h >= 8 && h <= 256;
				out.view.width = static_cast<int>(w);
				out.view.height = static_cast<int>(h);
			}
			else if(option == "--back")
			{
				takes = 3;
				right = left >= 3 && numberIn(a[0], 0, 31, out.back.r) && numberIn(a[1], 0, 31, out.back.g) && numberIn(a[2], 0, 31, out.back.b);
			}
			else
			{
				error = left < 1 ? "'" + option + "' lacks its arguments, or isn't an option" : "'" + option + "' isn't an option";
				return false;
			}
			if(!right)
			{
				error = "'" + option + "' has wrong arguments, or not enough";
				return false;
			}
			i += takes;
		}
		if(i < argc) out.model = argv[i++];
		out.options.assign(argv + i, argv + argc);
		if(out.model.empty() && !out.window())
		{
			error = "no model";
			return false;
		}
		return true;
	}

	bool actionsRun(const Arguments& arguments, Document& document, std::string& error)
	{
		for(const std::string& action : arguments.actions)
			if(!editDo(document, action, error))
			{
				error = "--do " + action + ": " + error;
				return false;
			}
		return true;
	}

	std::string framePath(const Arguments& arguments, const std::string& path, int frame)
	{
		if(arguments.frames.size() < 2) return path;
		const size_t dot = path.find_last_of('.');
		return path.substr(0, dot) + "_" + std::to_string(frame) + (dot == std::string::npos ? "" : path.substr(dot));
	}

	int commandsRun(const Arguments& arguments, Document& document)
	{
		const ModelRun& run = document.run();
		const View view = arguments.viewed || !document.converted() ? arguments.view : viewOf(run);
		const std::vector<int> frames = arguments.frames.empty() ? std::vector<int>{ 0 } : arguments.frames;
		int code = 0;
		for(int frame : frames)
			if(frame >= (document.converted() ? run.frames : run.read.frames))
			{
				std::fprintf(stderr, "satmodel: there is no frame %d: the model has %d\n", frame, run.read.frames);
				return 1;
			}
		if(!document.converted() && (!arguments.draw.empty() || arguments.list))
		{
			std::fprintf(stderr, "satmodel: %s isn't converted\n", document.path().c_str());
			return 1;
		}
		Vdp1 vdp1;
		std::string error;
		const auto write = [&code](const std::string& path, const Picture& picture)
		{
			if(!writePicture(path, picture))
			{
				std::fprintf(stderr, "satmodel: cannot write %s\n", path.c_str());
				code = 1;
			}
		};
		for(int frame : frames)
		{
			Picture picture;
			if(!arguments.draw.empty())
			{
				if(!vdp1.draw(run, frame, view, arguments.back, picture, error))
				{
					std::fprintf(stderr, "satmodel: %s\n", error.c_str());
					return 1;
				}
				const List& list = vdp1.list();
				std::printf("frame %d: %d faces drawn, %d turned away, %d off the screen, %d past the far plane, %d turned at the screen's sides; %ld dots written\n", frame,
					static_cast<int>(list.commands.size()), list.back, list.off, list.far_, list.turned, vdp1.dots());
				if(!list.cut.empty())
					std::printf("frame %d: %d faces reach past the near plane or the VDP1's coordinates: libmic3d cuts them, and they aren't drawn here\n",
						frame, static_cast<int>(list.cut.size()));
				write(framePath(arguments, arguments.draw, frame), arguments.times > 1 ? enlarged(picture, arguments.times) : picture);
			}
			if(!arguments.original.empty())
			{
				drawOriginal(run, run.read, frame, view, arguments.back, arguments.times, picture);
				write(framePath(arguments, arguments.original, frame), picture);
			}
		}
		if(arguments.list)
		{
			const std::vector<bool> here = document.unseen(vdp1, view, false), anywhere = document.unseen(vdp1, view, true);
			for(int f = 0; f < run.face_count; f++)
			{
				const ModelRunFace& face = run.faces[f];
				const FaceKind& kind = document.kinds()[static_cast<size_t>(f)];
				std::printf("face %d: %d corners, of %d", f, face.count, face.part_count);
				if(face.material >= 0) std::printf(", %s", run.decided.materials[face.material].name);
				if(kind.problem) std::printf(", can't be drawn");
				if(kind.alone) std::printf(", a triangle alone");
				if(kind.concave) std::printf(", concave");
				if(kind.twisted) std::printf(", twisted %.4f", kind.twist);
				if(anywhere[static_cast<size_t>(f)]) std::printf(", never seen");
				else if(here[static_cast<size_t>(f)]) std::printf(", not seen from here");
				std::printf("\n");
			}
		}
		if(arguments.parts && document.converted())
		{
			const MeshDoc& doc = run.decided;
			for(int v = 0; v < doc.v_count; v++)
			{
				const double* p = mesh_doc_v(&doc, v, 0);
				std::printf("point %d: %.9g %.9g %.9g", v, p[0], p[1], p[2]);
				if(document.placeOf(v) != v) std::printf(", with %d", document.placeOf(v));
				std::printf("\n");
			}
			for(int f = 0; f < doc.face_count; f++)
			{
				const MeshDocFace& face = doc.faces[f];
				std::printf("face %d:", f);
				for(int k = 0; k < face.count; k++) std::printf(" %d", face.corners[k]);
				if(face.material >= 0) std::printf(", %s", doc.materials[face.material].name);
				if(face.fixed) std::printf(", as decided");
				std::printf("\n");
			}
		}
		if(!arguments.exported.empty())
		{
			std::string messages;
			const bool written = document.exportTo(arguments.exported[0], arguments.exported[1], arguments.exported[2], messages);
			std::fputs(messages.c_str(), written ? stdout : stderr);
			code = written ? code : 1;
		}
		if(!arguments.costs.empty())
		{
			std::string messages;
			const bool written = document.costsTo(arguments.costs, messages);
			std::fputs(messages.c_str(), written ? stdout : stderr);
			code = written ? code : 1;
		}
		return code;
	}
}

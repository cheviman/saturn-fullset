/**
 *    Name:         window.cpp
 *    Description:  The model editor's window (#1049): the file's model and the Saturn's side by side, the views over them, the
 *                  faces' list and the animation's time.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     28-12-2026 (0.2.0: the picture's rectangle chosen on it, #1083)
 *    Author:       Sebastian Toyos
 *
 *    It holds what is on the screen and nothing of the model: the document converts, draw.h draws and classifies. The look
 *    is chevoz's (emu/src/app/ui_theme.cpp), whose fonts and colours it takes.
 */

// The program has its own main: SDL's isn't needed on a desktop.
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <functional>
#include <mutex>
#include <set>

#include "app/icons.h"
#include "app/ui_theme.h"
#include "edit.h"
#include "window.h"

namespace satmodel
{
	namespace
	{
		namespace theme = saturn::app::theme;

		constexpr int WINDOW_WIDTH = 1480, WINDOW_HEIGHT = 920;
		// The side panel has the picture at the Saturn's size in it, 352 dots and the margins.
		constexpr float SIDE = 392.0f;
		// A press that moves less than this is a click.
		constexpr float CLICK = 4.0f;
		// How near a click takes a point.
		constexpr float REACH = 9.0f;
		constexpr int TICKS_A_SECOND = 60;

		// The marks over the pictures, apart from any colour of the interface's.
		constexpr ImU32 MARK_ALONE = IM_COL32(0xF2, 0xA9, 0x00, 0xFF), MARK_QUAD = IM_COL32(0xE0, 0x2F, 0x8A, 0xFF),
			MARK_UNSEEN = IM_COL32(0x00, 0xA8, 0xB8, 0xFF), MARK_WIRE = IM_COL32(0xFF, 0xFF, 0xFF, 0x90),
			MARK_PICKED = IM_COL32(0x4D, 0x7C, 0xFF, 0xFF), MARK_PROBLEM = IM_COL32(0xE5, 0x2D, 0x20, 0xFF);
		constexpr int MARK_ALPHA = 0x78;

		ImU32 faint(ImU32 colour, int alpha) { return (colour & ~IM_COL32_A_MASK) | static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT; }

		enum class Layout { Both, Original, Saturn };
		enum class After { Nothing, Quit, Open };
		enum class Filter { All, Alone, Quads, Unseen, Problems, Picked };

		struct Texture
		{
			SDL_Texture* texture = nullptr;
			int width = 0, height = 0;
		};

		class Window
		{
		public:
			Window(const Arguments& arguments, Document& document, SDL_Renderer* renderer, float scale)
				: _arguments(arguments), _document(document), _renderer(renderer), _scale(scale)
			{
				IMGUI_CHECKVERSION();
				ImGui::CreateContext();
				ImGuiIO& io = ImGui::GetIO();
				io.IniFilename = nullptr;
				io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
				this->_fonts = theme::loadFonts(scale);
				theme::apply(scale);
				ImGui_ImplSDLRenderer3_Init(renderer);
				for(const std::string& option : arguments.options) this->_optionsText += (this->_optionsText.empty() ? "" : " ") + quoted(option);
				if(!arguments.frames.empty()) this->_frame = arguments.frames[0];
				this->_wire = arguments.shows("wireframe");
				this->_alone = arguments.shows("triangles");
				this->_quads = arguments.shows("quads");
				this->_unseen = arguments.shows("unseen");
				this->_editing = this->_editingShown = arguments.shows("edit");
				this->_picture = arguments.shows("picture");
				if(this->_document.converted())
				{
					for(int f : arguments.picked)
						if(f < this->run().face_count) this->pickParts(f);
					for(int v : arguments.points)
						if(v < this->run().decided.v_count) this->_points.push_back(this->_document.placeOf(v));
				}
				this->_onPoints = !this->_points.empty();
				this->modelNew();
			}
			~Window()
			{
				for(Texture* t : { &this->_saturnTexture, &this->_originalTexture, &this->_smallTexture, &this->_saturnMarks, &this->_originalMarks,
						&this->_pictureTexture })
					if(t->texture) SDL_DestroyTexture(t->texture);
				ImGui_ImplSDLRenderer3_Shutdown();
				ImGui::DestroyContext();
			}

			SDL_Window* sdl = nullptr;
			bool quit = false;

			void frameSet(int frame)
			{
				this->_frame = frame;
				this->_dirty = true;
			}
			// The model at a path, once what isn't saved of this one is.
			void open(const std::string& path)
			{
				this->laterDo();
				this->_next = path;
				this->leave(After::Open);
			}
			void close()
			{
				// An edit that waits is one that isn't saved.
				this->laterDo();
				this->leave(After::Quit);
			}
			bool playing() const { return this->_playing; }
			bool waiting() const { return !this->_later.empty(); }

			// The interface, between ImGui's NewFrame and Render.
			void draw()
			{
				this->laterDo();
				// The rest of a press that began on another model does nothing to this one, its release included.
				bool pressed = false;
				for(int button : { ImGuiMouseButton_Left, ImGuiMouseButton_Right, ImGuiMouseButton_Middle })
					pressed = pressed || ImGui::IsMouseDown(button) || ImGui::IsMouseReleased(button);
				this->_stale = this->_stale && pressed;
				this->dialogsRead();
				this->keys();
				if(this->_playing && this->frames() > 1)
				{
					this->_clock += ImGui::GetIO().DeltaTime * TICKS_A_SECOND;
					const int steps = static_cast<int>(this->_clock / this->_ticks);
					if(steps > 0)
					{
						this->_clock -= steps * this->_ticks;
						this->frameSet((this->_frame + steps) % this->frames());
					}
				}

				const ImGuiViewport* viewport = ImGui::GetMainViewport();
				ImGui::SetNextWindowPos(viewport->WorkPos);
				ImGui::SetNextWindowSize(viewport->WorkSize);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::Begin("satmodel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
					| ImGuiWindowFlags_NoBringToFrontOnFocus);
				ImGui::PopStyleVar(2);
				this->toolbar();
				const float side = SIDE * this->_scale, gap = ImGui::GetStyle().ItemSpacing.x;
				const float bottom = ImGui::GetFrameHeightWithSpacing() * (this->frames() > 1 ? 2.0f : 1.0f);
				const ImVec2 room = ImGui::GetContentRegionAvail();
				ImGui::BeginChild("views", ImVec2(room.x - side - gap, room.y - bottom), ImGuiChildFlags_AlwaysUseWindowPadding,
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
				this->views();
				ImGui::EndChild();
				ImGui::SameLine();
				ImGui::BeginChild("side", ImVec2(side, room.y - bottom), ImGuiChildFlags_Borders);
				this->sidePanel();
				ImGui::EndChild();
				this->bottomBar();
				ImGui::End();
				this->messagesPopup();
				this->savePopup();
			}

		private:
			void leave(After what)
			{
				if(this->_document.changed()) this->_after = what;
				else this->left(what);
			}
			void left(After what)
			{
				this->_after = After::Nothing;
				if(what == After::Quit) this->quit = true;
				if(what != After::Open) return;
				this->later([this](std::string&)
				{
					this->_picked.clear();
					this->_pickedCorners.clear();
					this->_points.clear();
					this->_document.open(this->_next, this->_document.options());
					this->_frame = 0;
					this->_viewKept = false;
					return true;
				});
			}
			void noteSet(const std::string& text, bool bad)
			{
				this->_note = text;
				this->_noteBad = bad;
			}
			static std::string quoted(const std::string& word) { return word.find(' ') == std::string::npos ? word : "\"" + word + "\""; }
			static std::vector<std::string> split(const std::string& line)
			{
				std::vector<std::string> out;
				std::string word;
				bool in = false, any = false;
				for(char c : line)
				{
					if(c == '"') { in = !in; any = true; }
					else if((c == ' ' || c == '\t') && !in)
					{
						if(any || !word.empty()) out.push_back(word);
						word.clear();
						any = false;
					}
					else word += c;
				}
				if(any || !word.empty()) out.push_back(word);
				return out;
			}
			const ModelRun& run() const { return this->_document.run(); }
			int frames() const { return this->_document.isOpen() ? std::max(1, this->_document.converted() ? this->run().frames : this->run().read.frames) : 1; }

			// After a conversion: the view of the whole model unless there is one already.
			void modelNew()
			{
				// What was drawn, and a press under way, are of the model before.
				this->_drawn = false;
				this->_pictureLoaded = -1;
				this->_pictureFace = -1;
				this->_pictureDrag = false;
				this->_places.clear();
				this->_originalPlaces.clear();
				this->_here.clear();
				this->_saturn = Picture();
				this->_original = Picture();
				this->_stale = this->_held || this->_dragging;
				this->_held = this->_dragging = false;
				this->_heldWas = -1;
				this->_heldBy = ImVec2(0.0f, 0.0f);
				if(this->_frame >= this->frames()) this->_frame = 0;
				if(!this->_viewKept && this->_document.converted())
				{
					this->_view = this->_arguments.view;
					View whole = viewOf(this->run(), this->_target, &this->_distance);
					if(this->_arguments.viewed) this->_free = true;
					else
					{
						whole.fov = this->_view.fov; whole.nearLevel = this->_view.nearLevel; whole.farLevel = this->_view.farLevel;
						whole.lists = this->_view.lists; whole.width = this->_view.width; whole.height = this->_view.height;
						this->_view = whole;
					}
					this->_viewKept = true;
				}
				const MeshDoc& doc = this->run().decided;
				const bool converted = this->_document.converted();
				this->_partsOf.assign(this->_document.isOpen() ? static_cast<size_t>(this->run().read.face_count) : 0, std::vector<int>());
				this->_convertedOf.assign(converted ? static_cast<size_t>(doc.face_count) : 0, -1);
				this->_shown.assign(converted ? static_cast<size_t>(doc.v_count) : 0, false);
				if(converted)
				{
					for(int f = 0; f < this->run().face_count; f++)
						for(int p = 0; p < this->run().faces[f].part_count; p++)
							this->_convertedOf[static_cast<size_t>(this->run().parts[this->run().faces[f].first_part + p])] = f;
					for(int f = 0; f < doc.face_count; f++)
					{
						const MeshDocFace& face = doc.faces[f];
						for(int origin : { face.origin, face.other })
							if(origin >= 0) this->_partsOf[static_cast<size_t>(origin)].push_back(f);
						for(int k = 0; k < face.count; k++) this->_shown[static_cast<size_t>(this->_document.placeOf(face.corners[k]))] = true;
					}
					// A point of no face yet is there to make one.
					for(int i = 0; i < this->run().decisions.point_count; i++)
					{
						const int v = this->run().decisions.points[i].vertex;
						if(v >= 0) this->_shown[static_cast<size_t>(this->_document.placeOf(v))] = true;
					}
				}
				for(auto i = this->_picked.begin(); i != this->_picked.end();)
					i = *i < 0 || static_cast<size_t>(*i) >= this->_convertedOf.size() ? this->_picked.erase(i) : std::next(i);
				std::vector<int> points;
				for(int v : this->_points)
				{
					if(static_cast<size_t>(v) >= this->_shown.size()) continue;
					v = this->_document.placeOf(v);
					if(this->_shown[static_cast<size_t>(v)] && std::find(points.begin(), points.end(), v) == points.end()) points.push_back(v);
				}
				this->_points = points;
				this->_everywhere.clear();
				this->_dirty = true;
				if(this->sdl)
				{
					const std::string path = this->_document.path();
					const size_t slash = path.find_last_of("/\\");
					SDL_SetWindowTitle(this->sdl, path.empty() ? "satmodel" : (path.substr(slash == std::string::npos ? 0 : slash + 1) + " - satmodel").c_str());
				}
			}

			void textureSet(Texture& t, const uint8_t* rgba, int width, int height, SDL_ScaleMode mode)
			{
				if(!t.texture || t.width != width || t.height != height)
				{
					if(t.texture) SDL_DestroyTexture(t.texture);
					t.texture = SDL_CreateTexture(this->_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
					t.width = width;
					t.height = height;
					if(!t.texture) return;
					SDL_SetTextureBlendMode(t.texture, SDL_BLENDMODE_BLEND);
				}
				SDL_SetTextureScaleMode(t.texture, mode);
				SDL_UpdateTexture(t.texture, nullptr, rgba, width * 4);
			}

			// What is selected is faces of the model as decided; a converted one is when any of those it is made of is.
			void pickParts(int converted, bool on = true)
			{
				const ModelRunFace& face = this->run().faces[converted];
				for(int p = 0; p < face.part_count; p++)
				{
					const int part = this->run().parts[face.first_part + p];
					if(on) this->_picked.insert(part);
					else this->_picked.erase(part);
				}
			}
			bool isPicked(int converted) const
			{
				const ModelRunFace& face = this->run().faces[converted];
				for(int p = 0; p < face.part_count; p++)
					if(this->_picked.count(this->run().parts[face.first_part + p])) return true;
				return false;
			}
			// The model on the left: the file's, or, with the tools, the one with its decisions, whose faces they take.
			const MeshDoc& leftDoc() const { return this->_editing ? this->run().decided : this->run().read; }
			std::vector<int> leftParts(int face) const { return this->_editing ? std::vector<int>{ face } : this->_partsOf[static_cast<size_t>(face)]; }

			// The mark a converted face has, 0 for none: the first that stands for something worse.
			ImU32 markOf(int face) const
			{
				if(face < 0 || face >= this->run().face_count) return 0;
				const FaceKind& kind = this->_document.kinds()[static_cast<size_t>(face)];
				if(kind.problem) return MARK_PROBLEM;
				if(this->_quads && (kind.concave || kind.twisted)) return MARK_QUAD;
				if(this->_alone && kind.alone) return MARK_ALONE;
				return 0;
			}
			void marks(Texture& t, const Picture& picture, bool original)
			{
				std::vector<uint32_t> dots(picture.face.size(), 0u);
				std::vector<ImU32> left(original ? static_cast<size_t>(this->leftDoc().face_count) : 0, 0u);
				for(size_t f = 0; f < left.size(); f++)
					for(int part : this->leftParts(static_cast<int>(f)))
					{
						const ImU32 mark = this->_picked.count(part) ? MARK_PICKED : this->markOf(this->_convertedOf[static_cast<size_t>(part)]);
						if(mark && left[f] != MARK_PICKED) left[f] = mark;
					}
				for(size_t i = 0; i < dots.size(); i++)
				{
					const int face = picture.face[i];
					if(face < 0) continue;
					const ImU32 mark = original ? left[static_cast<size_t>(face)] : this->isPicked(face) ? MARK_PICKED : this->markOf(face);
					if(mark) dots[i] = faint(mark, MARK_ALPHA);
				}
				this->textureSet(t, reinterpret_cast<const uint8_t*>(dots.data()), picture.width, picture.height, SDL_SCALEMODE_NEAREST);
			}

			// Draws both pictures again when anything they are of changed, finer dots for the size they are shown at.
			void pictures(int finer)
			{
				if((!this->_dirty && finer == this->_finer) || !this->_document.isOpen()) return;
				this->_dirty = false;
				this->_finer = finer;
				if(!this->_free) aim(this->_view, this->_target, this->_distance);
				this->_drawn = this->_document.converted()
					&& this->_vdp1.draw(this->run(), this->_frame, this->_view, this->_arguments.back, this->_saturn, this->_drawError);
				if(this->_drawn)
				{
					// Enlarged by whole dots, and the rest of the way smoothly: every dot is the same size.
					const Picture large = enlarged(this->_saturn, finer);
					this->textureSet(this->_saturnTexture, large.rgba.data(), large.width, large.height, SDL_SCALEMODE_LINEAR);
					this->textureSet(this->_smallTexture, this->_saturn.rgba.data(), this->_saturn.width, this->_saturn.height, SDL_SCALEMODE_NEAREST);
					this->marks(this->_saturnMarks, this->_saturn, false);
					this->_here.assign(static_cast<size_t>(this->run().face_count), true);
					for(int face : this->_saturn.face)
						if(face >= 0) this->_here[static_cast<size_t>(face)] = false;
				}
				else
				{
					this->_saturn = Picture();
					this->_here.clear();
				}
				if(this->_document.converted())
				{
					// The points are the conversion's: they are there whether the VDP1 could draw it or not.
					this->_places = placesOf(this->run().decided, this->_frame, this->_view);
					drawOriginal(this->run(), this->leftDoc(), this->_frame, this->_view, this->_arguments.back, finer, this->_original);
					this->textureSet(this->_originalTexture, this->_original.rgba.data(), this->_original.width, this->_original.height, SDL_SCALEMODE_LINEAR);
					this->marks(this->_originalMarks, this->_original, true);
					this->_originalPlaces = placesOf(this->leftDoc(), this->_frame, this->_view);
				}
			}

			bool toggle(const char* label, bool& on, ImU32 mark, const char* help)
			{
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float swatch = 10.0f * this->_scale, pad = ImGui::GetStyle().FramePadding.x;
				if(on) ImGui::PushStyleColor(ImGuiCol_Button, theme::ACCENT_SOFT);
				const ImVec2 text = ImGui::CalcTextSize(label);
				const float height = ImGui::GetFrameHeight();
				const bool pressed = ImGui::Button((std::string("##") + label).c_str(), ImVec2(text.x + swatch + pad * 2.6f, height));
				if(on) ImGui::PopStyleColor();
				ImDrawList* list = ImGui::GetWindowDrawList();
				const ImVec2 corner(at.x + pad, at.y + (height - swatch) / 2.0f);
				if(on) list->AddRectFilled(corner, ImVec2(corner.x + swatch, corner.y + swatch), mark, 2.0f * this->_scale);
				list->AddRect(corner, ImVec2(corner.x + swatch, corner.y + swatch), on ? mark : theme::DIM, 2.0f * this->_scale);
				list->AddText(ImVec2(corner.x + swatch + pad * 0.6f, at.y + (height - text.y) / 2.0f), theme::TEXT, label);
				ImGui::SetItemTooltip("%s", help);
				if(pressed)
				{
					on = !on;
					this->_dirty = true;
				}
				return pressed;
			}
			bool choice(const char* label, bool on)
			{
				if(on) ImGui::PushStyleColor(ImGuiCol_Button, theme::ACCENT_SOFT);
				const bool pressed = ImGui::Button(label);
				if(on) ImGui::PopStyleColor();
				return pressed;
			}
			void apart() { ImGui::SameLine(0.0f, 18.0f * this->_scale); }

			void toolbar()
			{
				if(ImGui::Button(ICON_FOLDER_OPEN "  Open")) this->dialogOpen();
				ImGui::SetItemTooltip("Open a model (Ctrl+O): OBJ, glTF, GLB or COLLADA");
				ImGui::SameLine();
				ImGui::BeginDisabled(!this->_document.converted());
				if(ImGui::Button(ICON_FLOPPY_DISK "  Export")) this->dialogExport();
				ImGui::SetItemTooltip("Write the C files satasset mesh writes (Ctrl+E)");
				ImGui::EndDisabled();
				this->apart();
				if(this->choice("Both", this->_layout == Layout::Both)) this->_layout = Layout::Both;
				ImGui::SameLine();
				if(this->choice("Original", this->_layout == Layout::Original)) this->_layout = Layout::Original;
				ImGui::SameLine();
				if(this->choice("Saturn", this->_layout == Layout::Saturn)) this->_layout = Layout::Saturn;
				this->apart();
				this->toggle("Wireframe", this->_wire, theme::DIM, "The faces' sides (W)");
				ImGui::SameLine();
				this->toggle("Triangles alone", this->_alone, MARK_ALONE, "Triangles no other made a quad with: a whole VDP1 command each (T)");
				ImGui::SameLine();
				this->toggle("Concave or twisted", this->_quads, MARK_QUAD, "Quads whose corners turn both ways or aren't in one plane: the VDP1's lines leave their outline (Q)");
				ImGui::SameLine();
				this->toggle("Not seen", this->_unseen, MARK_UNSEEN, "Faces with no dot in this frame's picture (U)");
				this->apart();
				if(ImGui::Button(ICON_EXPAND "  Whole model")) this->viewReset();
				ImGui::SetItemTooltip("The camera back to where the whole model is seen (Home)");
			}

			void viewReset()
			{
				this->_viewKept = false;
				this->_free = false;
				if(!this->_document.converted()) return;
				const View before = this->_view;
				this->_view = viewOf(this->run(), this->_target, &this->_distance);
				this->_view.fov = before.fov; this->_view.nearLevel = before.nearLevel; this->_view.farLevel = before.farLevel;
				this->_view.lists = before.lists; this->_view.width = before.width; this->_view.height = before.height;
				this->_viewKept = true;
				this->_dirty = true;
			}

			// The two pictures, beside each other or one over the other, whichever leaves them larger.
			void views()
			{
				const ImVec2 room = ImGui::GetContentRegionAvail();
				const float gap = ImGui::GetStyle().ItemSpacing.x, title = ImGui::GetFrameHeight();
				const float width = static_cast<float>(this->_view.width), height = static_cast<float>(this->_view.height);
				const auto fits = [&](float w, float h) { return std::max(0.25f, std::min(w / width, (h - title) / height)); };
				const float beside = fits((room.x - gap) / 2.0f, room.y), over = fits(room.x, (room.y - gap) / 2.0f), alone = fits(room.x, room.y);
				const bool both = this->_layout == Layout::Both || this->picturing(), side = beside >= over;
				float scale = both ? std::max(beside, over) : alone;
				// Whole dots when there is room for two or more.
				if(scale >= 2.0f) scale = std::floor(scale);
				this->pictures(std::max(1, static_cast<int>(std::ceil(scale))));
				const ImVec2 size(width * scale, height * scale);
				const ImVec2 start = ImGui::GetCursorPos();
				const ImVec2 cell(both && side ? (room.x - gap) / 2.0f : room.x, both && !side ? (room.y - gap) / 2.0f : room.y);
				if(this->picturing())
				{
					ImGui::SetCursorPos(start);
					this->pictureView(cell);
				}
				else if(this->_layout != Layout::Saturn)
				{
					ImGui::SetCursorPos(ImVec2(start.x + (cell.x - size.x) / 2.0f, start.y));
					this->view(this->_editing ? "With its decisions" : "The file's", this->_originalTexture, this->_originalMarks, size, scale, true);
				}
				if(this->_layout != Layout::Original || this->picturing())
				{
					const ImVec2 at(start.x + (both && side ? cell.x + gap : 0.0f), start.y + (both && !side ? cell.y + gap : 0.0f));
					ImGui::SetCursorPos(ImVec2(at.x + (cell.x - size.x) / 2.0f, at.y));
					this->view("The Saturn's", this->_saturnTexture, this->_saturnMarks, size, scale, false);
				}
			}

			// The quad whose picture is being chosen, -1 when the picture isn't shown: the Edit tab, asked for, with that face alone.
			int pictureFace() const
			{
				if(!this->_picture || !this->_editing || this->_onPoints || !this->_document.converted() || this->_picked.size() != 1) return -1;
				const int f = *this->_picked.begin();
				return this->run().decided.faces[f].count == 4 && this->pictureCount() > 0 ? f : -1;
			}
			bool picturing() const { return this->pictureFace() >= 0; }
			int pictureCount() const
			{
				int n = 0;
				const MeshDoc& doc = this->run().decided;
				for(int m = 0; m < this->run().read.material_count; m++) n += doc.materials[m].picture >= 0;
				return n;
			}

			// The rectangle the face has now, and how it is turned on it; with none, a whole picture's, its upper left corner
			// the face's that is upper left on the screen.
			void pictureRead(int f)
			{
				if(f == this->_pictureFace) return;
				this->_pictureFace = f;
				const MeshDoc& doc = this->run().decided;
				const MeshDocFace& face = doc.faces[f];
				const int materials = this->run().read.material_count;
				int material = -1;
				for(int m = 0; m < materials && material < 0; m++)
					if(doc.materials[m].picture >= 0 && face.material >= 0
						&& (m == face.material || std::string(doc.materials[m].name) == doc.materials[face.material].name)) material = m;
				for(int m = 0; m < materials && material < 0; m++)
					if(doc.materials[m].picture >= 0) material = m;
				this->_pictureMaterial = material;
				const int w = doc.materials[material].width, h = doc.materials[material].height;
				this->_rect[0] = this->_rect[1] = 0;
				this->_rect[2] = std::min(w / MESH_CHAR_WIDTH_STEP * MESH_CHAR_WIDTH_STEP, MESH_CHAR_WIDTH_MAX);
				this->_rect[3] = std::min(h, MESH_CHAR_HEIGHT_MAX);
				this->_first = 0;
				this->_mirrored = false;
				if(face.material == material)
				{
					double px[4], py[4];
					for(int k = 0; k < 4; k++)
					{
						px[k] = face.uv[k][0] * w;
						py[k] = (1.0 - face.uv[k][1]) * h;
					}
					const double x0 = std::min({ px[0], px[1], px[2], px[3] }), x1 = std::max({ px[0], px[1], px[2], px[3] });
					const double y0 = std::min({ py[0], py[1], py[2], py[3] }), y1 = std::max({ py[0], py[1], py[2], py[3] });
					const auto at = [&](int k, double x, double y) { return std::fabs(px[k % 4] - x) < 0.5 && std::fabs(py[k % 4] - y) < 0.5; };
					for(int k = 0; k < 4; k++)
					{
						const bool straight = at(k, x0, y0) && at(k + 1, x0, y1) && at(k + 2, x1, y1) && at(k + 3, x1, y0);
						const bool mirrored = at(k, x1, y0) && at(k + 1, x1, y1) && at(k + 2, x0, y1) && at(k + 3, x0, y0);
						if(!straight && !mirrored) continue;
						this->_rect[0] = static_cast<int>(std::lround(x0));
						this->_rect[1] = static_cast<int>(std::lround(y0));
						this->_rect[2] = static_cast<int>(std::lround(x1 - x0));
						this->_rect[3] = static_cast<int>(std::lround(y1 - y0));
						this->_first = k;
						this->_mirrored = mirrored;
						break;
					}
				}
				else if(this->placed())
				{
					double least = DBL_MAX;
					for(int k = 0; k < 4; k++)
					{
						const Place& p = this->_places[static_cast<size_t>(this->_document.placeOf(face.corners[k]))];
						if(p.x + p.y >= least) continue;
						least = p.x + p.y;
						this->_first = k;
					}
				}
			}

			// The picture's rectangle onto the face, at the next frame's start.
			void pictureApply()
			{
				const int f = this->pictureFace();
				if(f < 0) return;
				this->later([this, f, material = std::string(this->materialName(this->_pictureMaterial)),
					rect = std::vector<double>(this->_rect, this->_rect + 4), first = this->_first, mirrored = this->_mirrored](std::string& error)
				{
					return facesPicture(this->_document, f, &material, rect.data(), first, mirrored, error);
				});
			}

			// The rectangle from a press to where the mouse is, in the picture's dots: the width to the nearest multiple the VDP1
			// takes, away from the side the press was on, and both held inside the picture.
			void pictureDragged(const ImVec2& from, const ImVec2& to, int w, int h)
			{
				const auto dot = [](float v, int most) { return std::clamp(static_cast<int>(std::lround(v)), 0, most); };
				const int ax = dot(from.x, w), ay = dot(from.y, h), bx = dot(to.x, w), by = dot(to.y, h);
				const int room = bx < ax ? ax : w - ax;
				const int most = std::min(room, MESH_CHAR_WIDTH_MAX) / MESH_CHAR_WIDTH_STEP * MESH_CHAR_WIDTH_STEP;
				const int wide = std::min((std::abs(bx - ax) + MESH_CHAR_WIDTH_STEP / 2) / MESH_CHAR_WIDTH_STEP * MESH_CHAR_WIDTH_STEP, most);
				const int high = std::min(std::abs(by - ay), MESH_CHAR_HEIGHT_MAX);
				if(wide < MESH_CHAR_WIDTH_STEP || high < 1) return;
				this->_rect[0] = bx < ax ? ax - wide : ax;
				this->_rect[1] = by < ay ? ay - high : ay;
				this->_rect[2] = wide;
				this->_rect[3] = high;
			}

			void pictureView(const ImVec2& cell)
			{
				this->pictureRead(this->pictureFace());
				const MeshDoc& doc = this->run().decided;
				const MeshDocMaterial& material = doc.materials[this->_pictureMaterial];
				const ModelRunPicture& picture = this->run().pictures[material.picture];
				if(this->_pictureLoaded != material.picture)
				{
					this->textureSet(this->_pictureTexture, picture.rgba, picture.w, picture.h, SDL_SCALEMODE_NEAREST);
					this->_pictureLoaded = material.picture;
				}
				const ImVec2 start = ImGui::GetCursorPos();
				const float title = ImGui::GetFrameHeight();
				const float fits = std::min(cell.x / picture.w, (cell.y - title) / picture.h);
				// Whole dots when there is room for two or more.
				const float scale = fits >= 2.0f ? std::floor(fits) : fits;
				const ImVec2 size(picture.w * scale, picture.h * scale);
				ImGui::SetCursorPos(ImVec2(start.x + (cell.x - size.x) / 2.0f, start.y));
				ImGui::BeginGroup();
				ImGui::PushFont(this->_fonts.uiBold, 0.0f);
				ImGui::Text("The picture of %s", material.name);
				ImGui::PopFont();
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Text, theme::DIM);
				ImGui::Text("%dx%d, drag the face's rectangle", picture.w, picture.h);
				ImGui::PopStyleColor();
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImDrawList* list = ImGui::GetWindowDrawList();
				const ImVec2 end(at.x + size.x, at.y + size.y);
				ImGui::InvisibleButton("picture", size);
				const ImVec2 mouse = ImGui::GetIO().MousePos;
				const auto dots = [&](const ImVec2& p) { return ImVec2((p.x - at.x) / scale, (p.y - at.y) / scale); };
				if(ImGui::IsItemActivated() && !this->_stale)
				{
					this->_pictureFrom = dots(mouse);
					this->_pictureDrag = false;
					std::copy(this->_rect, this->_rect + 4, this->_rectWas);
				}
				if(!this->_stale && (ImGui::IsItemActive() || ImGui::IsItemDeactivated()))
				{
					const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
					if(std::fabs(moved.x) + std::fabs(moved.y) >= CLICK * this->_scale) this->_pictureDrag = true;
					if(this->_pictureDrag) this->pictureDragged(this->_pictureFrom, dots(mouse), picture.w, picture.h);
				}
				if(ImGui::IsItemDeactivated() && this->_pictureDrag)
				{
					this->_pictureDrag = false;
					if(!std::equal(this->_rect, this->_rect + 4, this->_rectWas) || doc.faces[this->_pictureFace].material != this->_pictureMaterial)
						this->pictureApply();
				}
				list->AddRectFilled(at, end, theme::HEADER);
				if(this->_pictureTexture.texture) list->AddImage(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(this->_pictureTexture.texture)), at, end);
				list->AddRect(at, end, theme::LINE);
				const ImVec2 low(at.x + this->_rect[0] * scale, at.y + this->_rect[1] * scale);
				const ImVec2 high(low.x + this->_rect[2] * scale, low.y + this->_rect[3] * scale);
				list->AddRect(ImVec2(low.x - 1.0f, low.y - 1.0f), ImVec2(high.x + 1.0f, high.y + 1.0f), IM_COL32(0, 0, 0, 0xFF), 0.0f, 0, 3.0f * this->_scale);
				list->AddRect(low, high, MARK_PICKED, 0.0f, 0, 2.0f * this->_scale);
				// The face's corners on the rectangle, in the order the decision names them.
				const ImVec2 corners[4] = { low, ImVec2(low.x, high.y), high, ImVec2(high.x, low.y) };
				const ImVec2 mirrored[4] = { corners[3], corners[2], corners[1], corners[0] };
				ImGui::PushFont(this->_fonts.mono, 0.0f);
				for(int k = 0; k < 4; k++) this->cornerName(list, this->_mirrored ? mirrored[k] : corners[k], k);
				ImGui::PopFont();
				ImGui::EndGroup();
			}
			void cornerName(ImDrawList* list, const ImVec2& p, int k)
			{
				const char name[2] = { static_cast<char>('a' + k), '\0' };
				const ImVec2 text = ImGui::CalcTextSize(name);
				const float half = text.y * 0.55f;
				list->AddRectFilled(ImVec2(p.x - half, p.y - half), ImVec2(p.x + half, p.y + half), MARK_PICKED);
				list->AddText(ImVec2(p.x - text.x / 2.0f, p.y - text.y / 2.0f), IM_COL32(0xFF, 0xFF, 0xFF, 0xFF), name);
			}

			// The Edit tab's part of the picture: its material, the numbers, and how it is turned.
			void pictureTools()
			{
				this->pictureRead(this->pictureFace());
				const MeshDoc& doc = this->run().decided;
				ImGui::SetNextItemWidth(130.0f * this->_scale);
				if(ImGui::BeginCombo("##picturematerial", this->materialName(this->_pictureMaterial)))
				{
					for(int m = 0; m < this->run().read.material_count; m++)
					{
						if(doc.materials[m].picture < 0) continue;
						ImGui::PushID(m);
						if(ImGui::Selectable(this->materialName(m), m == this->_pictureMaterial) && m != this->_pictureMaterial)
						{
							this->_pictureMaterial = m;
							const int w = doc.materials[m].width, h = doc.materials[m].height;
							this->_rect[2] = std::min(this->_rect[2], w / MESH_CHAR_WIDTH_STEP * MESH_CHAR_WIDTH_STEP);
							this->_rect[3] = std::min(this->_rect[3], h);
							this->_rect[0] = std::min(this->_rect[0], w - this->_rect[2]);
							this->_rect[1] = std::min(this->_rect[1], h - this->_rect[3]);
							this->pictureApply();
						}
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				ImGui::SetItemTooltip("Whose picture the face is drawn with");
				ImGui::SameLine();
				this->words("x y w h");
				for(int k = 0; k < 4; k++)
				{
					ImGui::PushID(k);
					if(k > 0) ImGui::SameLine();
					ImGui::SetNextItemWidth(60.0f * this->_scale);
					ImGui::InputInt("##rect", &this->_rect[k], 0, 0);
					// What is typed is given as it is: the decision says what the VDP1 can't take.
					if(ImGui::IsItemDeactivatedAfterEdit()) this->pictureApply();
					ImGui::PopID();
				}
				if(this->action("Apply", true, "The face drawn with this rectangle", true)) this->pictureApply();
				if(this->action("Turn picture", true, "The picture a quarter turn round on the face"))
				{
					this->_first = (this->_first + 1) % 4;
					this->pictureApply();
				}
				if(this->action("Mirrored", true, "The picture's left and right traded"))
				{
					this->_mirrored = !this->_mirrored;
					this->pictureApply();
				}
			}

			void outline(ImDrawList* list, const ImVec2* p, int count, ImU32 colour, float thick)
			{
				list->AddPolyline(p, count, colour, ImDrawFlags_Closed, thick * this->_scale);
			}

			void view(const char* name, const Texture& texture, const Texture& marks, const ImVec2& size, float scale, bool original)
			{
				ImGui::BeginGroup();
				ImGui::PushFont(this->_fonts.uiBold, 0.0f);
				ImGui::TextUnformatted(name);
				ImGui::PopFont();
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Text, theme::DIM);
				if(original) ImGui::Text("%d faces, a depth buffer", this->_document.isOpen() ? this->leftDoc().face_count : 0);
				else ImGui::Text("%dx%d, by the VDP1 in the list's order, %.4gx", this->_view.width, this->_view.height, static_cast<double>(scale));
				ImGui::PopStyleColor();
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImDrawList* list = ImGui::GetWindowDrawList();
				const ImVec2 end(at.x + size.x, at.y + size.y);
				ImGui::InvisibleButton(name, size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
				const bool hovered = ImGui::IsItemHovered();
				list->PushClipRect(at, end, true);
				const bool shown = original ? this->_document.converted() : this->_drawn;
				if(shown && texture.texture)
				{
					list->AddImage(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture.texture)), at, end);
					if(marks.texture) list->AddImage(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(marks.texture)), at, end);
					this->lines(list, at, scale, original);
					if(this->_editing && this->_onPoints) this->points(list, at, scale);
				}
				else
				{
					list->AddRectFilled(at, end, theme::HEADER);
					const char* why = !this->_document.isOpen() ? (this->_document.path().empty() ? "Open a model, or drop one here" : "The model can't be read")
						: this->_document.converted() ? this->_drawError.c_str() : "The model can't be converted";
					const ImVec2 text = ImGui::CalcTextSize(why);
					list->AddText(ImVec2(at.x + (size.x - text.x) / 2.0f, at.y + (size.y - text.y) / 2.0f), theme::MUTED, why);
				}
				list->PopClipRect();
				list->AddRect(at, end, theme::LINE);
				if(shown) this->mouse(at, scale, original, hovered);
				ImGui::EndGroup();
			}

			void lines(ImDrawList* list, const ImVec2& at, float scale, bool original)
			{
				ImVec2 p[MESH_DOC_CORNERS];
				if(original)
				{
					const MeshDoc& doc = this->leftDoc();
					for(int f = 0; f < doc.face_count; f++)
					{
						const MeshDocFace& face = doc.faces[f];
						bool picked = false;
						for(int part : this->leftParts(f)) picked = picked || this->_picked.count(part) != 0;
						if(!this->_wire && !picked) continue;
						bool seen = true;
						for(int k = 0; k < face.count; k++)
						{
							const Place& place = this->_originalPlaces[static_cast<size_t>(face.corners[k])];
							seen = seen && place.seen;
							p[k] = ImVec2(at.x + static_cast<float>(place.x) * scale, at.y + static_cast<float>(place.y) * scale);
						}
						const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
						if(seen && area < 0.0f) this->outline(list, p, face.count, picked ? MARK_PICKED : MARK_WIRE, picked ? 1.5f : 1.0f);
					}
					return;
				}
				for(const Command& command : this->_vdp1.list().commands)
				{
					const bool picked = this->isPicked(command.face);
					const bool unseen = this->_unseen && this->_here[static_cast<size_t>(command.face)];
					if(!this->_wire && !picked && !unseen) continue;
					for(int k = 0; k < MESH_DOC_CORNERS; k++)
						p[k] = ImVec2(at.x + (static_cast<float>(command.x[k] + this->_view.width / 2) + 0.5f) * scale,
							at.y + (static_cast<float>(command.y[k] + this->_view.height / 2) + 0.5f) * scale);
					this->outline(list, p, MESH_DOC_CORNERS, picked ? MARK_PICKED : unseen ? MARK_UNSEEN : MARK_WIRE, picked || unseen ? 1.5f : 1.0f);
				}
			}

			void mouse(const ImVec2& at, float scale, bool original, bool hovered)
			{
				const ImGuiIO& io = ImGui::GetIO();
				if(hovered && io.MouseWheel != 0.0f)
				{
					this->_free = false;
					this->_distance = std::clamp(this->_distance * std::pow(0.9, static_cast<double>(io.MouseWheel)), 1.0, 16000.0);
					this->_dirty = true;
				}
				if(this->_stale) return;
				if(!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()) return;
				if(this->_editing && this->_onPoints && ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				{
					// A press on a point is of the point: it moves with the mouse, and the model doesn't turn.
					const int near = this->pointAt(at, scale);
					this->_held = near >= 0;
					if(near >= 0 && std::find(this->_points.begin(), this->_points.end(), near) == this->_points.end()) this->pickPoint(near);
					else this->_heldWas = near;
				}
				const bool left = ImGui::IsMouseDown(ImGuiMouseButton_Left), click = ImGui::IsItemDeactivated();
				const ImVec2 moved = ImGui::GetMouseDragDelta(left || (click && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
					? ImGuiMouseButton_Left : ImGui::IsMouseDown(ImGuiMouseButton_Right) ? ImGuiMouseButton_Right : ImGuiMouseButton_Middle, 0.0f);
				if(std::fabs(moved.x) + std::fabs(moved.y) >= CLICK * this->_scale) this->_dragging = true;
				if(this->_dragging && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) && ImGui::IsItemActive())
				{
					this->_free = false;
					if(this->_held)
					{
						this->_heldBy.x += io.MouseDelta.x;
						this->_heldBy.y += io.MouseDelta.y;
						return;
					}
					if(left)
					{
						// The picture's width is half a turn.
						this->_view.yaw = static_cast<int16_t>(this->_view.yaw + static_cast<int>(io.MouseDelta.x / scale * 93.0f));
						this->_view.pitch = std::clamp(this->_view.pitch + static_cast<int>(io.MouseDelta.y / scale * 93.0f), -0x4000, 0x4000);
					}
					else
					{
						double right[3], down[3];
						dragOf(this->_view, this->_distance, right, down);
						for(int k = 0; k < 3; k++)
							this->_target[k] -= right[k] * static_cast<double>(io.MouseDelta.x / scale) + down[k] * static_cast<double>(io.MouseDelta.y / scale);
					}
					this->_dirty = true;
				}
				if(click && this->_held)
				{
					if(this->_dragging) this->heldMove(scale);
					else if(this->_heldWas >= 0) this->pickPoint(this->_heldWas);
					this->_held = this->_dragging = false;
					this->_heldWas = -1;
					this->_heldBy = ImVec2(0.0f, 0.0f);
					return;
				}
				if(click)
				{
					if(!this->_dragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) this->pick(at, scale, original);
					this->_dragging = false;
				}
			}

			// Whether the points' places are of the model there is.
			bool placed() const { return this->_document.converted() && this->_places.size() == this->_shown.size(); }
			// The points the model shows, over the picture, and where the held ones go.
			void points(ImDrawList* list, const ImVec2& at, float scale)
			{
				if(!this->placed()) return;
				const auto place = [&](int v)
				{
					const Place& p = this->_places[static_cast<size_t>(v)];
					return ImVec2(at.x + static_cast<float>(p.x) * scale, at.y + static_cast<float>(p.y) * scale);
				};
				const auto held = [&](int v) { return std::find(this->_points.begin(), this->_points.end(), v) != this->_points.end(); };
				if(this->_held && this->_dragging)
				{
					const MeshDoc& doc = this->run().decided;
					for(int f = 0; f < doc.face_count; f++)
					{
						ImVec2 p[MESH_DOC_CORNERS];
						bool any = false, seen = true;
						for(int k = 0; k < doc.faces[f].count; k++)
						{
							const int v = this->_document.placeOf(doc.faces[f].corners[k]);
							p[k] = place(v);
							seen = seen && this->_places[static_cast<size_t>(v)].seen;
							if(!held(v)) continue;
							any = true;
							p[k] = ImVec2(p[k].x + this->_heldBy.x, p[k].y + this->_heldBy.y);
						}
						if(any && seen) this->outline(list, p, doc.faces[f].count, MARK_PICKED, 1.5f);
					}
				}
				const float half = 2.0f * this->_scale;
				for(size_t v = 0; v < this->_shown.size(); v++)
				{
					if(!this->_shown[v] || !this->_places[v].seen) continue;
					const ImVec2 p = place(static_cast<int>(v));
					list->AddRectFilled(ImVec2(p.x - half - 1.0f, p.y - half - 1.0f), ImVec2(p.x + half + 1.0f, p.y + half + 1.0f), IM_COL32(0, 0, 0, 0xB0));
					list->AddRectFilled(ImVec2(p.x - half, p.y - half), ImVec2(p.x + half, p.y + half), IM_COL32(0xFF, 0xFF, 0xFF, 0xFF));
				}
				// The selected with their order, which is a new face's.
				ImGui::PushFont(this->_fonts.mono, 0.0f);
				for(size_t i = 0; i < this->_points.size(); i++)
				{
					const int v = this->_points[i];
					if(!this->_places[static_cast<size_t>(v)].seen) continue;
					ImVec2 p = place(v);
					if(this->_held && this->_dragging) p = ImVec2(p.x + this->_heldBy.x, p.y + this->_heldBy.y);
					const float large = 5.0f * this->_scale;
					list->AddRectFilled(ImVec2(p.x - large, p.y - large), ImVec2(p.x + large, p.y + large), MARK_PICKED);
					list->AddRect(ImVec2(p.x - large, p.y - large), ImVec2(p.x + large, p.y + large), IM_COL32(0xFF, 0xFF, 0xFF, 0xFF));
					if(this->_points.size() < 2) continue;
					const std::string order = std::to_string(i + 1);
					const ImVec2 text = ImGui::CalcTextSize(order.c_str()), corner(p.x + large + 1.0f, p.y - large - text.y * 0.5f);
					list->AddRectFilled(corner, ImVec2(corner.x + text.x + 6.0f, corner.y + text.y), MARK_PICKED);
					list->AddText(ImVec2(corner.x + 3.0f, corner.y), IM_COL32(0xFF, 0xFF, 0xFF, 0xFF), order.c_str());
				}
				ImGui::PopFont();
			}
			// The point nearest to the mouse, the one in front of those as near; -1 when none is in reach.
			int pointAt(const ImVec2& at, float scale) const
			{
				if(!this->placed()) return -1;
				const ImVec2 mouse = ImGui::GetIO().MousePos;
				int best = -1;
				double least = REACH * this->_scale, away = 0.0;
				for(size_t v = 0; v < this->_shown.size(); v++)
				{
					const Place& p = this->_places[v];
					if(!this->_shown[v] || !p.seen) continue;
					const double d = std::hypot(at.x + p.x * scale - mouse.x, at.y + p.y * scale - mouse.y);
					if(d > least + 0.5 || (best >= 0 && d > least - 0.5 && p.away >= away)) continue;
					best = static_cast<int>(v);
					least = d;
					away = p.away;
				}
				return best;
			}
			void pickPoint(int v)
			{
				if(v < 0 || static_cast<size_t>(v) >= this->_shown.size()) v = -1;
				const auto was = std::find(this->_points.begin(), this->_points.end(), v);
				const bool had = was != this->_points.end(), more = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift;
				if(more && had) this->_points.erase(was);
				if(!more) this->_points.clear();
				if(v >= 0 && !(more && had)) this->_points.push_back(v);
			}
			void heldMove(float scale)
			{
				if(!this->placed() || this->_points.empty()) return;
				double right[3], down[3], by[3];
				dragOf(this->_view, this->_places[static_cast<size_t>(this->_points.back())].away, right, down);
				for(int k = 0; k < 3; k++) by[k] = right[k] * static_cast<double>(this->_heldBy.x / scale) + down[k] * static_cast<double>(this->_heldBy.y / scale);
				this->pointsLater(by);
			}
			void pointsLater(const double* by)
			{
				this->later([this, x = by[0], y = by[1], z = by[2]](std::string& error)
				{
					const double to[3] = { x, y, z };
					return pointsMove(this->_document, this->_points, to, error);
				});
			}

			// What changes the model or takes another waits for the next frame's start: the pictures, the list and the faces
			// this one is drawing are of the model as it is.
			void later(std::function<bool(std::string&)> action) { this->_later.push_back(std::move(action)); }
			void laterDo()
			{
				std::vector<std::function<bool(std::string&)>> actions;
				actions.swap(this->_later);
				for(const auto& action : actions)
				{
					std::string error;
					this->remember();
					const bool done = action(error);
					this->acted(done, error);
				}
			}
			// After an action: the model anew, or why it wasn't done. What was selected stays when it is still there.
			void acted(bool done, const std::string& error)
			{
				this->noteSet(done ? "" : error, !done);
				std::set<int> kept;
				const MeshDoc& doc = this->run().decided;
				for(int f = 0; done && f < (this->_document.converted() ? doc.face_count : 0); f++)
				{
					std::vector<int> places;
					for(int k = 0; k < doc.faces[f].count; k++) places.push_back(doc.faces[f].corners[k]);
					std::sort(places.begin(), places.end());
					if(this->_pickedCorners.count(places)) kept.insert(f);
				}
				if(done) this->_picked = kept;
				this->modelNew();
			}
			// Before one: the corners of the selected faces, by which they are found again.
			void remember()
			{
				this->_pickedCorners.clear();
				const MeshDoc& doc = this->run().decided;
				for(int f : this->_picked)
				{
					std::vector<int> places;
					for(int k = 0; k < doc.faces[f].count; k++) places.push_back(doc.faces[f].corners[k]);
					std::sort(places.begin(), places.end());
					this->_pickedCorners.insert(places);
				}
			}
			std::vector<int> selected() const { return std::vector<int>(this->_picked.begin(), this->_picked.end()); }

			void pick(const ImVec2& at, float scale, bool original)
			{
				if(this->_editing && this->_onPoints)
				{
					if(!ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift) this->_points.clear();
					return;
				}
				const Picture& picture = original ? this->_original : this->_saturn;
				const float dots = original ? static_cast<float>(this->_finer) : 1.0f;
				const ImVec2 mouse = ImGui::GetIO().MousePos;
				const int x = static_cast<int>((mouse.x - at.x) / scale * dots), y = static_cast<int>((mouse.y - at.y) / scale * dots);
				if(x < 0 || y < 0 || x >= picture.width || y >= picture.height) return;
				int face = picture.face[static_cast<size_t>(y) * static_cast<size_t>(picture.width) + static_cast<size_t>(x)];
				if(!original || face < 0) return this->pickFace(face);
				const std::vector<int> parts = this->leftParts(face);
				this->pickOf(parts, parts.empty() ? -1 : this->_convertedOf[static_cast<size_t>(parts[0])]);
			}
			// A converted face, with all it is made of; -1 none.
			void pickFace(int face)
			{
				std::vector<int> parts;
				for(int p = 0; face >= 0 && p < this->run().faces[face].part_count; p++) parts.push_back(this->run().parts[this->run().faces[face].first_part + p]);
				this->pickOf(parts, face);
			}
			void pickOf(const std::vector<int>& parts, int converted)
			{
				const bool more = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift;
				bool was = !parts.empty();
				for(int part : parts) was = was && this->_picked.count(part) != 0;
				if(!more) this->_picked.clear();
				for(int part : parts)
				{
					if(more && was) this->_picked.erase(part);
					else this->_picked.insert(part);
				}
				this->_scrollTo = converted;
				this->_dirty = true;
			}

			void heading(const char* text)
			{
				ImGui::Spacing();
				ImGui::PushFont(this->_fonts.uiBold, 0.0f);
				ImGui::TextUnformatted(text);
				ImGui::PopFont();
			}
			void fact(const char* name, const char* format, ...)
			{
				char value[128];
				va_list args;
				va_start(args, format);
				std::vsnprintf(value, sizeof(value), format, args);
				va_end(args);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::PushStyleColor(ImGuiCol_Text, theme::MUTED);
				ImGui::TextUnformatted(name);
				ImGui::PopStyleColor();
				ImGui::TableNextColumn();
				ImGui::PushFont(this->_fonts.mono, 0.0f);
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(value).x));
				ImGui::TextUnformatted(value);
				ImGui::PopFont();
			}

			void sidePanel()
			{
				if(this->_drawn && this->_smallTexture.texture)
				{
					const ImVec2 size(static_cast<float>(this->_view.width), static_cast<float>(this->_view.height));
					ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, std::floor((ImGui::GetContentRegionAvail().x - size.x) / 2.0f)));
					ImVec2 at = ImGui::GetCursorScreenPos();
					at = ImVec2(std::floor(at.x), std::floor(at.y));
					ImGui::Dummy(size);
					ImGui::SetItemTooltip("At the Saturn's size, a dot a pixel");
					ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(this->_smallTexture.texture)), at,
						ImVec2(at.x + size.x, at.y + size.y));
				}
				if(this->_document.converted())
				{
					this->costs();
					bool tools = false;
					if(ImGui::BeginTabBar("tabs"))
					{
						if(ImGui::BeginTabItem("Faces"))
						{
							this->faces();
							ImGui::EndTabItem();
						}
						if(ImGui::BeginTabItem("Edit", nullptr, this->_editingShown ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None))
						{
							tools = true;
							this->tools();
							ImGui::EndTabItem();
						}
						ImGui::EndTabBar();
					}
					this->_editingShown = false;
					if(tools != this->_editing) this->_dirty = true;
					this->_editing = tools;
				}
				this->optionsLine();
			}

			// A row of buttons, the next one below when it has no room.
			bool action(const char* label, bool can, const char* help, bool first = false)
			{
				const float width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
				if(!first)
				{
					ImGui::SameLine();
					if(ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
				}
				ImGui::BeginDisabled(!can);
				const bool pressed = ImGui::Button(label);
				ImGui::EndDisabled();
				ImGui::SetItemTooltip("%s", help);
				return pressed;
			}
			// A number's field with its button at the right.
			void field(const char* id, double* value, const char* format, float width)
			{
				ImGui::SetNextItemWidth(width * this->_scale);
				ImGui::InputDouble(id, value, 0.0, 0.0, format);
			}
			void words(const char* text)
			{
				ImGui::AlignTextToFramePadding();
				ImGui::PushStyleColor(ImGuiCol_Text, theme::MUTED);
				ImGui::TextUnformatted(text);
				ImGui::PopStyleColor();
			}
			void rgbOf(const float* colour, int* rgb) const { for(int k = 0; k < 3; k++) rgb[k] = static_cast<int>(std::lround(std::clamp(colour[k], 0.0f, 1.0f) * 255.0f)); }
			void colourField(const char* id, float* colour)
			{
				ImGui::ColorEdit3(id, colour, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
				ImGui::SetItemTooltip("The Saturn keeps five bits of each channel");
			}

			void undoStep(bool back)
			{
				this->later([this, back](std::string& error)
				{
					const bool done = back ? this->_document.undo() : this->_document.redo();
					if(!done) error = back ? "Nothing to undo" : "Nothing to redo";
					return done;
				});
			}
			void saveDecisions()
			{
				std::string error;
				const bool nothing = !this->_document.changed(), saved = this->_document.save(error);
				this->noteSet(!saved ? error : nothing ? "Nothing to save" : "Saved: " + this->_document.decisionsPath(), !saved);
			}

			void tools()
			{
				if(this->action(ICON_ARROW_ROTATE_LEFT "  Undo", this->_document.canUndo(), "Ctrl+Z", true)) this->undoStep(true);
				if(this->action("Redo", this->_document.canRedo(), "Ctrl+Y")) this->undoStep(false);
				if(this->action(ICON_FLOPPY_DISK "  Save", this->_document.changed(), "The decisions, into the file satasset reads beside the model (Ctrl+S)")) this->saveDecisions();
				this->words("Select");
				ImGui::SameLine();
				if(this->choice("Faces##on", !this->_onPoints)) this->_onPoints = false;
				ImGui::SetItemTooltip("Clicks select faces: on the left a face of the model, on the right all that go in one command (P changes)");
				ImGui::SameLine();
				if(this->choice("Points##on", this->_onPoints)) this->_onPoints = true;
				ImGui::SetItemTooltip("Clicks select points, and dragging one moves those selected (P changes)");
				if(!this->_document.converted()) return;
				ImGui::SameLine();
				if(this->_onPoints) this->pointTools();
				else this->faceTools();
				if(this->_document.converted()) this->modelTools();
				if(this->_document.converted()) this->decisionList();
			}

			void faceTools()
			{
				const MeshDoc& doc = this->run().decided;
				int triangles = 0, quads = 0;
				for(int f : this->_picked) (doc.faces[f].count == 3 ? triangles : quads)++;
				const auto some = [](int n, const char* what) { return n == 0 ? std::string() : std::to_string(n) + " " + what + (n > 1 ? "s" : ""); };
				const std::string both = some(triangles, "triangle") + (triangles && quads ? " and " : "") + some(quads, "quad");
				this->words(both.empty() ? "click one, Ctrl for more" : (both + " selected").c_str());
				const bool any = triangles + quads > 0, two = triangles == 2 && quads == 0;
				if(this->action("Join", two, "Two triangles with a side between them into a quad, one VDP1 command (J)", true)) this->later([this](std::string& error) { return facesJoin(this->_document, this->selected(), error); });
				else if(this->action("Turn diagonal", two, "The two triangles cut by the other diagonal")) this->later([this](std::string& error) { return facesFlip(this->_document, this->selected(), error); });
				else if(this->action("Split", any, "Quads into two triangles, and triangles the converter paired apart")) this->later([this](std::string& error) { return facesApart(this->_document, this->selected(), error); });
				else if(this->action("Keep", any, "As they are: not paired nor merged by the converter")) this->later([this](std::string& error) { return facesKeep(this->_document, this->selected(), error); });
				else if(this->action("Next corner", quads > 0 && triangles == 0, "Quads drawn from their next corner: other dots, in one that isn't flat")) this->later([this](std::string& error) { return facesTurn(this->_document, this->selected(), error); });
				else if(this->action("Delete", any, "Take them out (Del)")) this->later([this](std::string& error) { return facesDelete(this->_document, this->selected(), error); });
				int rgb[3];
				this->rgbOf(this->_colour, rgb);
				this->colourField("##facecolour", this->_colour);
				if(this->action("Colour", any, "The faces in this colour, without their picture")) return this->later([this, r = rgb[0], g = rgb[1], b = rgb[2]](std::string& error)
				{
					const int colour[3] = { r, g, b };
					return facesColor(this->_document, this->selected(), colour, error);
				});
				ImGui::SameLine(0.0f, 18.0f * this->_scale);
				const bool quad = quads == 1 && triangles == 0;
				ImGui::BeginDisabled(!quad || this->pictureCount() == 0);
				if(this->choice("Picture", this->_picture && quad)) this->_picture = !this->_picture;
				ImGui::EndDisabled();
				ImGui::SetItemTooltip("One quad's rectangle of a material's picture, chosen on the picture. A pair of triangles is joined first (J)");
				ImGui::SameLine(0.0f, 18.0f * this->_scale);
				this->words("Out by");
				ImGui::SameLine();
				this->field("##out", &this->_out, "%.4g", 60.0f);
				if(this->action("Extrude", any, "Moves the faces out, each joined by quads to where it was"))
				{
					this->later([this, out = this->_out](std::string& error)
					{
						// Several go the way they look together.
						double by[3] = { 0.0, 0.0, 0.0 }, one[3];
						for(int f : this->_picked)
						{
							outward(this->_document, f, 1.0, one);
							for(int k = 0; k < 3; k++) by[k] += one[k];
						}
						const double length = std::sqrt(by[0] * by[0] + by[1] * by[1] + by[2] * by[2]);
						for(double& v : by) v = length > 1e-6 ? v / length * out : 0.0;
						return facesExtrude(this->_document, this->selected(), by, error);
					});
				}
				if(this->picturing()) this->pictureTools();
			}

			const char* materialName(int m) const { return m >= 0 && m < this->run().read.material_count ? this->run().read.materials[m].name : "No material"; }
			void materialField(const char* id, int& material, bool none, float width)
			{
				material = std::min(material, this->run().read.material_count - 1);
				if(!none) material = std::max(material, 0);
				ImGui::SetNextItemWidth(width * this->_scale);
				if(!ImGui::BeginCombo(id, this->materialName(material))) return;
				for(int m = none ? -1 : 0; m < this->run().read.material_count; m++)
				{
					ImGui::PushID(m);
					if(ImGui::Selectable(this->materialName(m), m == material)) material = m;
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}

			void pointTools()
			{
				const size_t count = this->_points.size();
				this->words(count == 0 ? "click one, Ctrl for more" : (std::to_string(count) + (count > 1 ? " points" : " point") + " selected; drag to move").c_str());
				if(count > 0)
				{
					// The first one's place, to read or to type another: the rest move with it.
					const double* now = mesh_doc_v(&this->run().decided, this->_points[0], 0);
					if(!this->_typing) std::copy(now, now + 3, this->_at);
				}
				bool entered = false;
				this->_typing = false;
				for(int k = 0; k < 3; k++)
				{
					ImGui::PushID(k);
					if(k > 0) ImGui::SameLine();
					this->field("##at", &this->_at[k], "%.6g", 84.0f);
					this->_typing = this->_typing || ImGui::IsItemActive();
					entered = entered || (count > 0 && ImGui::IsItemDeactivatedAfterEdit());
					ImGui::PopID();
				}
				ImGui::SetItemTooltip("The first point's x, y and z in the first frame: a new one moves all that are selected");
				if(entered)
				{
					const double* now = mesh_doc_v(&this->run().decided, this->_points[0], 0);
					const double by[3] = { this->_at[0] - now[0], this->_at[1] - now[1], this->_at[2] - now[2] };
					return this->pointsLater(by);
				}
				if(this->action("Add", true, "A new point at these three numbers"))
				{
					this->later([this, x = this->_at[0], y = this->_at[1], z = this->_at[2]](std::string& error)
					{
						const double at[3] = { x, y, z };
						const bool done = pointAdd(this->_document, at, error);
						if(done) this->_points.assign(1, this->run().decisions.points[this->run().decisions.point_count - 1].vertex);
						return done;
					});
				}
				if(this->action("Weld", count >= 2, "All of them to where the first is", true))
					this->later([this](std::string& error) { return pointsWeld(this->_document, this->_points, error); });
				ImGui::SameLine(0.0f, 18.0f * this->_scale);
				this->materialField("##material", this->_material, true, 130.0f);
				if(this->action("Face", count == 3 || count == 4, "A new face of the three or four points, in the order of their numbers: it is seen from where they go counterclockwise"))
				{
					this->later([this, named = this->_material >= 0, name = std::string(this->materialName(this->_material))](std::string& error)
					{
						return pointsFace(this->_document, this->_points, named ? &name : nullptr, nullptr, error);
					});
				}
			}

			void modelTools()
			{
				if(!ImGui::CollapsingHeader("The whole model")) return;
				this->words("Points within");
				ImGui::SameLine();
				this->field("##near", &this->_near, "%.4g", 60.0f);
				if(this->action("Weld them", true, "Every point to the first that is within this distance in every frame")) this->later([this, near = this->_near](std::string& error) { return weldNear(this->_document, near, error); });
				this->words("Mirror at");
				ImGui::SameLine();
				static const char* const axes[] = { "x", "y", "z" };
				ImGui::SetNextItemWidth(50.0f * this->_scale);
				ImGui::Combo("##axis", &this->_axis, axes, 3);
				ImGui::SameLine();
				this->field("##plane", &this->_plane, "%.4g", 60.0f);
				if(this->action("Mirror", true, "Adds the model's other half across this plane")) this->later([this, axis = this->_axis, plane = this->_plane](std::string& error) { return mirror(this->_document, axis, plane, error); });
				this->words("Pictures may move");
				ImGui::SameLine();
				this->field("##warp", &this->_warp, "%.4g", 60.0f);
				if(this->action("All", true, "How many dots a picture may move by when its two triangles are paired, in all the model")) this->later([this, dots = this->_warp](std::string& error) { return warp(this->_document, dots, error); });
				bool triangles = !this->_picked.empty();
				for(int f : this->_picked) triangles = triangles && this->run().decided.faces[f].count == 3;
				if(this->action("Selected", triangles && !this->_onPoints, "The same for the selected triangles")) this->later([this, dots = this->_warp](std::string& error) { return facesWarp(this->_document, this->selected(), dots, error); });
				if(this->run().read.material_count == 0) return;
				this->materialField("##whole", this->_whole, false, 130.0f);
				ImGui::SameLine();
				this->colourField("##wholecolour", this->_wholeColour);
				if(this->action("Colour the material", this->run().read.materials[this->_whole].picture < 0, "All the faces of the material: one with no picture"))
				{
					int rgb[3];
					this->rgbOf(this->_wholeColour, rgb);
					this->later([this, name = std::string(this->materialName(this->_whole)), r = rgb[0], g = rgb[1], b = rgb[2]](std::string& error)
					{
						const int colour[3] = { r, g, b };
						return materialColor(this->_document, name, colour, error);
					});
				}
			}

			// What the file says, each line with whether the model has a place for it.
			void decisionList()
			{
				const MeshDecisions& decided = this->run().decisions;
				char text[96];
				std::snprintf(text, sizeof(text), decided.unfit > 0 ? "%d decisions, %d no longer fit the model" : "%d decisions", decided.count, decided.unfit);
				if(decided.unfit > 0) ImGui::PushStyleColor(ImGuiCol_Text, theme::BAD);
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(text);
				if(decided.unfit > 0) ImGui::PopStyleColor();
				if(decided.unfit > 0 && this->action("Forget those", true, "Take the lines the model has no place for out of the file")) this->later([this](std::string& error) { return forgetUnfit(this->_document, error); });
				const float height = std::max(ImGui::GetTextLineHeightWithSpacing() * 3.0f, ImGui::GetContentRegionAvail().y - this->undersideHeight());
				int forget = -1;
				if(ImGui::BeginChild("decisions", ImVec2(0.0f, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
				{
					ImGui::PushFont(this->_fonts.mono, 0.0f);
					ImGuiListClipper clipper;
					clipper.Begin(decided.count);
					while(clipper.Step())
						for(int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
						{
							const MeshDecision& item = decided.items[i];
							ImGui::PushID(i);
							ImGui::PushStyleColor(ImGuiCol_Text, item.fits ? theme::TEXT : theme::BAD);
							ImGui::Selectable(item.text);
							ImGui::PopStyleColor();
							if(!item.fits) ImGui::SetItemTooltip("%s", item.why);
							if(ImGui::BeginPopupContextItem("line"))
							{
								if(ImGui::Selectable("Forget this line")) forget = item.line;
								ImGui::EndPopup();
							}
							ImGui::PopID();
						}
					ImGui::PopFont();
					// What was decided last is what is looked at.
					if(this->_decided != decided.count) ImGui::SetScrollHereY(1.0f);
					this->_decided = decided.count;
				}
				ImGui::EndChild();
				if(forget >= 0)
					this->later([this, forget](std::string& error) { return this->_document.forget({ forget }, error); });
			}

			void costs()
			{
				const ModelRun& r = this->run();
				const List& list = this->_vdp1.list();
				this->heading("What it takes");
				if(ImGui::BeginTable("costs", 2, ImGuiTableFlags_SizingStretchProp))
				{
					this->fact("VDP1 commands: all, this frame", "%d, %d", r.face_count, this->_drawn ? static_cast<int>(list.commands.size()) : 0);
					this->fact("Points", "%d", r.point_count);
					// The tools need the room, and change these the most.
					if(!this->_editing)
					{
						this->fact("Dots the VDP1 writes in this frame", "%ld", this->_drawn ? this->_vdp1.dots() : 0L);
						this->fact("Characters in VDP1 VRAM", "%d bytes", r.character_words * 2);
						if(r.palette_count) this->fact("Colours in colour RAM", "%d", r.palette_count);
						if(r.gouraud_count) this->fact("Gouraud tables", "%d", r.gouraud_count);
					}
					if(this->_document.cost()) this->estimates(*this->_document.cost());
					ImGui::EndTable();
				}
				if(this->_drawn && !list.cut.empty())
				{
					ImGui::PushStyleColor(ImGuiCol_Text, theme::BAD);
					ImGui::TextWrapped("%d faces reach past the near plane: libmic3d cuts them, and they aren't drawn here.", static_cast<int>(list.cut.size()));
					ImGui::PopStyleColor();
				}
			}

			// satasset's estimate (#1050): a figure nobody measured says so.
			void estimates(const MeshCost& cost)
			{
				const MeshCostWay* way = cost.viewed && this->_frame < cost.frame_count ? mesh_cost_way(&cost, this->_frame) : nullptr;
				if(way) this->fact("Estimated: VDP1, master SH-2", "%.2f, %.2f ms", way->vdp1_ms, way->master_ms);
				else this->fact("Estimated: VDP1, master SH-2", "not known");
				ImGui::SetItemTooltip("This frame's, from the place of --view's file where it takes the VDP1 longest, the master SH-2 working alone.\n"
					"With no --view in the options below there is no place to say it from");
				if(this->_editing) return;
				if(way && way->split_ms != MESH_COST_UNKNOWN) this->fact("Estimated: with both SH-2", "%.2f ms", way->split_ms);
				else this->fact("Estimated: with both SH-2", "not known");
				if(way && cost.frame_count > 1)
				{
					this->fact("The longest frame of each", "%d, %d", cost.worst_vdp1, cost.worst_master);
					ImGui::SetItemTooltip("Frame %d: %.2f ms of the VDP1. Frame %d: %.2f ms of the master SH-2", cost.worst_vdp1,
						mesh_cost_way(&cost, cost.worst_vdp1)->vdp1_ms, cost.worst_master, mesh_cost_way(&cost, cost.worst_master)->master_ms);
				}
				this->fact("Estimated: work RAM", "%ld bytes", cost.data_bytes + cost.vectors_bytes);
			}

			bool passes(int f) const
			{
				const FaceKind& kind = this->_document.kinds()[static_cast<size_t>(f)];
				switch(this->_filter)
				{
				case Filter::Alone: return kind.alone;
				case Filter::Quads: return kind.concave || kind.twisted;
				case Filter::Unseen: return !this->_everywhere.empty() && this->_everywhere[static_cast<size_t>(f)];
				case Filter::Problems: return kind.problem;
				case Filter::Picked: return this->isPicked(f);
				default: return true;
				}
			}

			void faces()
			{
				this->heading("Faces");
				static const char* const names[] = { "All", "Triangles alone", "Concave or twisted", "Never seen, any frame or side", "Can't be drawn", "Selected" };
				int filter = static_cast<int>(this->_filter);
				ImGui::SetNextItemWidth(-FLT_MIN);
				if(ImGui::Combo("##filter", &filter, names, IM_ARRAYSIZE(names))) this->_filter = static_cast<Filter>(filter);
				if(this->_filter == Filter::Unseen && this->_everywhere.empty())
				{
					this->_everywhere = this->_document.unseen(this->_vdp1, this->_view, true);
					this->_dirty = true;
				}
				std::vector<int> rows;
				for(int f = 0; f < this->run().face_count; f++)
					if(this->passes(f)) rows.push_back(f);
				const float under = this->undersideHeight();
				const float height = std::max(ImGui::GetTextLineHeightWithSpacing() * 4.0f, ImGui::GetContentRegionAvail().y - under);
				if(!ImGui::BeginTable("faces", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersOuter, ImVec2(0.0f, height))) return;
				ImGui::TableSetupScrollFreeze(0, 1);
				ImGui::TableSetupColumn("Face", ImGuiTableColumnFlags_WidthFixed, 40.0f * this->_scale);
				ImGui::TableSetupColumn("Of", ImGuiTableColumnFlags_WidthFixed, 26.0f * this->_scale);
				ImGui::TableSetupColumn("Material", ImGuiTableColumnFlags_WidthStretch, 1.0f);
				ImGui::TableSetupColumn("Marks", ImGuiTableColumnFlags_WidthStretch, 1.6f);
				ImGui::TableHeadersRow();
				ImGuiListClipper clipper;
				clipper.Begin(static_cast<int>(rows.size()));
				if(this->_scrollTo >= 0)
				{
					const auto row = std::find(rows.begin(), rows.end(), this->_scrollTo);
					if(row != rows.end()) clipper.IncludeItemByIndex(static_cast<int>(row - rows.begin()));
				}
				while(clipper.Step())
					for(int r = clipper.DisplayStart; r < clipper.DisplayEnd; r++) this->faceRow(rows[static_cast<size_t>(r)]);
				this->_scrollTo = -1;
				ImGui::EndTable();
				ImGui::PushStyleColor(ImGuiCol_Text, theme::DIM);
				ImGui::Text("%d of %d faces", static_cast<int>(rows.size()), this->run().face_count);
				ImGui::PopStyleColor();
			}

			void faceRow(int f)
			{
				const ModelRunFace& face = this->run().faces[f];
				const FaceKind& kind = this->_document.kinds()[static_cast<size_t>(f)];
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::PushID(f);
				ImGui::PushFont(this->_fonts.mono, 0.0f);
				char label[16];
				std::snprintf(label, sizeof(label), "%d", f);
				if(ImGui::Selectable(label, this->isPicked(f), ImGuiSelectableFlags_SpanAllColumns))
				{
					this->pickFace(f);
					this->_scrollTo = -1;
				}
				else if(this->_scrollTo == f) ImGui::SetScrollHereY();
				ImGui::TableNextColumn();
				ImGui::Text("%d", face.part_count);
				ImGui::PopFont();
				ImGui::TableNextColumn();
				if(face.material >= 0) ImGui::TextUnformatted(this->run().decided.materials[face.material].name);
				ImGui::TableNextColumn();
				std::string marks;
				const auto mark = [&marks](const char* text) { marks += (marks.empty() ? "" : ", ") + std::string(text); };
				if(kind.problem) mark("can't be drawn");
				if(kind.alone) mark("triangle");
				if(kind.concave) mark("concave");
				if(kind.twisted) mark("twisted");
				if(!this->_everywhere.empty() && this->_everywhere[static_cast<size_t>(f)]) mark("never seen");
				else if(static_cast<size_t>(f) < this->_here.size() && this->_here[static_cast<size_t>(f)]) mark("not here");
				ImGui::TextUnformatted(marks.c_str());
				ImGui::PopID();
			}

			// satasset's options, as they are written on its command line.
			float undersideHeight() const { return ImGui::GetTextLineHeightWithSpacing() * 2.6f + ImGui::GetFrameHeightWithSpacing(); }
			void optionsLine()
			{
				if(this->_document.path().empty()) return;
				this->heading("satasset mesh's options");
				char text[4096];
				std::snprintf(text, sizeof(text), "%s", this->_optionsText.c_str());
				ImGui::SetNextItemWidth(-FLT_MIN);
				const bool entered = ImGui::InputTextWithHint("##options", "--colors 16 --lamps lamps.txt", text, sizeof(text), ImGuiInputTextFlags_EnterReturnsTrue);
				ImGui::SetItemTooltip("Enter converts the model again with them");
				this->_optionsText = text;
				if(entered)
				{
					this->later([this, options = split(this->_optionsText)](std::string&)
					{
						this->_document.optionsSet(options);
						return true;
					});
				}
			}

			void bottomBar()
			{
				if(this->frames() > 1)
				{
					if(ImGui::Button(this->_playing ? ICON_PAUSE : ICON_PLAY, ImVec2(34.0f * this->_scale, 0.0f)))
					{
						this->_playing = !this->_playing;
						this->_clock = 0.0;
					}
					ImGui::SetItemTooltip("The animation (Space)");
					ImGui::SameLine();
					// The text of both is over the grab.
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, faint(theme::ACCENT, 0x50));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, faint(theme::ACCENT, 0x70));
					ImGui::SetNextItemWidth(150.0f * this->_scale);
					ImGui::SliderInt("##ticks", &this->_ticks, 1, 30, "%d fields a frame");
					ImGui::SameLine();
					ImGui::SetNextItemWidth(-FLT_MIN);
					int frame = this->_frame;
					char format[32];
					std::snprintf(format, sizeof(format), "frame %%d, of 0 to %d", this->frames() - 1);
					if(ImGui::SliderInt("##frame", &frame, 0, this->frames() - 1, format)) this->frameSet(frame);
					ImGui::PopStyleColor(2);
				}
				if(!this->_note.empty())
				{
					ImGui::AlignTextToFramePadding();
					if(this->_noteBad) ImGui::PushStyleColor(ImGuiCol_Text, theme::BAD);
					ImGui::Text("%s%s", this->_noteBad ? ICON_TRIANGLE_EXCLAMATION "  " : "", this->_note.c_str());
					if(this->_noteBad) ImGui::PopStyleColor();
					return;
				}
				// The first line of what satasset said, and the rest on a click.
				std::string said = this->_document.messages();
				const size_t end = said.find('\n');
				const bool more = end != std::string::npos && end + 1 < said.size();
				said = said.substr(0, end);
				if(said.empty()) return;
				const bool bad = this->_document.isOpen() ? !this->_document.converted() || this->problems() > 0 : true;
				if(bad) ImGui::PushStyleColor(ImGuiCol_Text, theme::BAD);
				ImGui::AlignTextToFramePadding();
				ImGui::Text("%s%s", bad ? ICON_TRIANGLE_EXCLAMATION "  " : "", said.c_str());
				if(bad) ImGui::PopStyleColor();
				if(more)
				{
					ImGui::SameLine();
					if(ImGui::Button("All of it")) this->_messagesOpen = true;
				}
			}
			int problems() const
			{
				int n = 0;
				for(const FaceKind& kind : this->_document.kinds()) n += kind.problem;
				return n;
			}
			void messagesPopup()
			{
				if(this->_messagesOpen) ImGui::OpenPopup("What satasset said");
				this->_messagesOpen = false;
				ImGui::SetNextWindowSize(ImVec2(900.0f * this->_scale, 420.0f * this->_scale), ImGuiCond_Appearing);
				if(!ImGui::BeginPopupModal("What satasset said")) return;
				ImGui::BeginChild("text", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextUnformatted(this->_document.messages().c_str());
				ImGui::PopTextWrapPos();
				ImGui::EndChild();
				if(ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}

			// What isn't saved, before another model or the end takes its place.
			void savePopup()
			{
				if(this->_after != After::Nothing) ImGui::OpenPopup("Save the decisions?");
				if(!ImGui::BeginPopupModal("Save the decisions?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
				ImGui::Text("The model has changes that aren't in %s.", this->_document.decisionsPath().c_str());
				const After after = this->_after;
				if(ImGui::Button("Save"))
				{
					std::string error;
					if(this->_document.save(error)) this->left(after);
					else
					{
						this->noteSet(error, true);
						this->_after = After::Nothing;
					}
				}
				ImGui::SameLine();
				if(ImGui::Button("Don't save")) this->left(after);
				ImGui::SameLine();
				if(ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) this->_after = After::Nothing;
				if(this->_after == After::Nothing) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}

			void editKeys()
			{
				if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z) && this->_document.canUndo()) this->undoStep(true);
				if((ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
					&& this->_document.canRedo()) this->undoStep(false);
				if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) this->saveDecisions();
				const ImGuiIO& io = ImGui::GetIO();
				if(!this->_editing || io.KeyCtrl || io.KeyAlt || io.KeySuper || !this->_document.converted()) return;
				if(ImGui::IsKeyPressed(ImGuiKey_P, false)) this->_onPoints = !this->_onPoints;
				if(this->_onPoints || this->_picked.empty()) return;
				if(ImGui::IsKeyPressed(ImGuiKey_J, false)) this->later([this](std::string& error) { return facesJoin(this->_document, this->selected(), error); });
				else if(ImGui::IsKeyPressed(ImGuiKey_Delete, false)) this->later([this](std::string& error) { return facesDelete(this->_document, this->selected(), error); });
			}

			void keys()
			{
				const ImGuiIO& io = ImGui::GetIO();
				if(io.WantTextInput || this->_after != After::Nothing) return;
				this->editKeys();
				if(ImGui::IsKeyPressed(ImGuiKey_E, false) && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper) this->_editingShown = true;
				if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_O)) this->dialogOpen();
				if(ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_E) && this->_document.converted()) this->dialogExport();
				if(io.KeyCtrl || io.KeyAlt || io.KeySuper) return;
				const auto flip = [this](ImGuiKey key, bool& on) { if(ImGui::IsKeyPressed(key, false)) { on = !on; this->_dirty = true; } };
				flip(ImGuiKey_W, this->_wire);
				flip(ImGuiKey_T, this->_alone);
				flip(ImGuiKey_Q, this->_quads);
				flip(ImGuiKey_U, this->_unseen);
				if(ImGui::IsKeyPressed(ImGuiKey_Space, false)) this->_playing = !this->_playing;
				if(ImGui::IsKeyPressed(ImGuiKey_Home)) this->viewReset();
				if(ImGui::IsKeyPressed(ImGuiKey_Escape))
				{
					this->pickFace(-1);
					this->_points.clear();
				}
			}

			// The system's dialogs answer from a thread of their own on some of them: what was chosen waits for the next frame.
			struct Chosen
			{
				std::mutex mutex;
				std::string open, exported;
			};
			static Chosen& chosen()
			{
				static Chosen c;
				return c;
			}
			void dialogOpen()
			{
				static const SDL_DialogFileFilter filters[] = { { "Models", "obj;gltf;glb;dae" }, { "Every file", "*" } };
				SDL_ShowOpenFileDialog([](void*, const char* const* files, int)
				{
					if(!files || !files[0]) return;
					const std::lock_guard<std::mutex> lock(chosen().mutex);
					chosen().open = files[0];
				}, nullptr, this->sdl, filters, 2, nullptr, false);
			}
			void dialogExport()
			{
				static const SDL_DialogFileFilter filters[] = { { "C source", "c" } };
				const std::string name = this->_document.symbol() + ".c";
				SDL_ShowSaveFileDialog([](void*, const char* const* files, int)
				{
					if(!files || !files[0]) return;
					const std::lock_guard<std::mutex> lock(chosen().mutex);
					chosen().exported = files[0];
				}, nullptr, this->sdl, filters, 1, name.c_str());
			}
			void dialogsRead()
			{
				std::string open, exported;
				{
					const std::lock_guard<std::mutex> lock(chosen().mutex);
					open.swap(chosen().open);
					exported.swap(chosen().exported);
				}
				if(!open.empty()) this->open(open);
				if(!exported.empty())
				{
					const size_t dot = exported.find_last_of('.');
					const std::string stem = dot != std::string::npos && dot > exported.find_last_of("/\\") + 1 ? exported.substr(0, dot) : exported;
					std::string messages;
					if(this->_document.exportTo(stem + ".c", stem + ".h", this->_document.symbol(), messages))
						this->noteSet("Written: " + stem + ".c and .h, " + this->_document.symbol(), false);
					else this->noteSet(messages.substr(0, messages.find('\n')), true);
				}
			}

			const Arguments& _arguments;
			Document& _document;
			SDL_Renderer* _renderer;
			float _scale;
			saturn::app::Fonts _fonts;
			Vdp1 _vdp1;

			View _view;
			double _target[3] = { 0.0, 0.0, 0.0 }, _distance = 100.0;
			bool _free = false;                  // the view is the command line's, not one that looks at _target
			bool _viewKept = false;
			int _frame = 0;
			bool _playing = false;
			double _clock = 0.0;
			int _ticks = 7;                      // fields of the television a frame stays

			Picture _saturn, _original;
			Texture _saturnTexture, _originalTexture, _smallTexture, _saturnMarks, _originalMarks;
			// The picture the selected quad's rectangle is chosen on: whether it is asked for, the face the fields are of, its
			// material, the rectangle, the face's corner at its upper left, and a drag under way.
			Texture _pictureTexture;
			bool _picture = false, _pictureDrag = false, _mirrored = false;
			int _pictureFace = -1, _pictureMaterial = 0, _pictureLoaded = -1, _first = 0;
			int _rect[4] = { 0, 0, 8, 8 }, _rectWas[4] = { 0, 0, 0, 0 };
			ImVec2 _pictureFrom = ImVec2(0.0f, 0.0f);
			std::vector<Place> _places, _originalPlaces;
			std::vector<std::vector<int>> _partsOf;    // the decided model's faces each of the file's is in
			std::vector<int> _convertedOf;       // the converted face each of the decided model's went into
			std::vector<bool> _shown;            // its points that are of a face, or that a decision names
			std::vector<bool> _here, _everywhere;   // the faces with no dot in this picture, and in none
			bool _dirty = true, _drawn = false, _dragging = false;
			int _finer = 0;
			std::string _drawError;

			Layout _layout = Layout::Both;
			bool _wire = false, _alone = false, _quads = false, _unseen = false;
			Filter _filter = Filter::All;
			std::set<int> _picked;               // of the decided model's faces
			std::set<std::vector<int>> _pickedCorners;
			std::vector<int> _points;            // its points, in the order they were selected
			bool _editing = false, _editingShown = false, _onPoints = false;
			std::vector<std::function<bool(std::string&)>> _later;   // for the next frame's start
			bool _stale = false;                 // a press goes on that began on the model before
			bool _held = false;                  // the mouse has the selected points
			int _heldWas = -1;
			ImVec2 _heldBy = ImVec2(0.0f, 0.0f);
			bool _typing = false;
			double _at[3] = { 0.0, 0.0, 0.0 }, _out = 1.0, _near = 0.01, _plane = 0.0, _warp = 1.0;
			int _axis = 0, _material = -1, _whole = 0, _decided = 0;
			float _colour[3] = { 0.8f, 0.8f, 0.8f }, _wholeColour[3] = { 0.8f, 0.8f, 0.8f };
			After _after = After::Nothing;
			std::string _next;
			int _scrollTo = -1;
			std::string _optionsText, _note;
			bool _messagesOpen = false, _noteBad = false;
		};
	}

	int windowRun(const Arguments& arguments, Document& document)
	{
		SDL_SetMainReady();
		SDL_SetAppMetadata("satmodel", nullptr, "satmodel");
		if(!SDL_Init(SDL_INIT_VIDEO))
		{
			std::fprintf(stderr, "satmodel: no window: %s\n", SDL_GetError());
			return 1;
		}
		const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
		SDL_Window* window = SDL_CreateWindow("satmodel", static_cast<int>(WINDOW_WIDTH * scale), static_cast<int>(WINDOW_HEIGHT * scale),
			SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
		SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
		if(!renderer)
		{
			std::fprintf(stderr, "satmodel: no window: %s\n", SDL_GetError());
			SDL_Quit();
			return 1;
		}
		SDL_SetRenderVSync(renderer, 1);
		{
			Window ui(arguments, document, renderer, scale);
			ui.sdl = window;
			ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
			while(!ui.quit)
			{
				// With nothing moving, the program sleeps until there is something to answer; a dialog's file comes with no event.
				SDL_Event event;
				bool any = ui.playing() || ui.waiting() ? SDL_PollEvent(&event) : SDL_WaitEventTimeout(&event, 100);
				for(; any; any = SDL_PollEvent(&event))
				{
					ImGui_ImplSDL3_ProcessEvent(&event);
					if(event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) ui.close();
					if(event.type == SDL_EVENT_DROP_FILE && event.drop.data) ui.open(event.drop.data);
				}
				ImGui_ImplSDLRenderer3_NewFrame();
				ImGui_ImplSDL3_NewFrame();
				ImGui::NewFrame();
				ui.draw();
				ImGui::Render();
				SDL_SetRenderDrawColor(renderer, 0xD9, 0xD7, 0xD2, 0xFF);
				SDL_RenderClear(renderer);
				ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
				SDL_RenderPresent(renderer);
			}
			ImGui_ImplSDL3_Shutdown();
		}
		SDL_DestroyRenderer(renderer);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 0;
	}

	namespace
	{
		// One of --input's, as events of ImGui, each followed by a frame. False when it isn't one.
		bool inputDo(Window& ui, const std::string& input, const std::function<void()>& pass)
		{
			ImGuiIO& io = ImGui::GetIO();
			std::string what = input;
			const bool ctrl = what.compare(0, 5, "ctrl+") == 0 || what.compare(0, 5, "Ctrl+") == 0;
			if(ctrl) what = what.substr(5);
			// ImGui trades Ctrl and Cmd as they come in on macOS, where Cmd is the shortcuts' key: with Ctrl sent there nothing is saved, and
			// a click with it is the right button's.
			const ImGuiKey modifier = io.ConfigMacOSXBehaviors ? ImGuiMod_Super : ImGuiMod_Ctrl;
			if(what.compare(0, 5, "open ") == 0)
			{
				ui.open(what.substr(5));
				pass();
				pass();
				return true;
			}
			float x = 0.0f, y = 0.0f, x2 = 0.0f, y2 = 0.0f;
			const bool click = std::sscanf(what.c_str(), "click %f %f", &x, &y) == 2;
			const bool drag = !click && std::sscanf(what.c_str(), "drag %f %f %f %f", &x, &y, &x2, &y2) == 4;
			const bool press = std::sscanf(what.c_str(), "press %f %f", &x, &y) == 2, move = !press && std::sscanf(what.c_str(), "move %f %f", &x, &y) == 2;
			if(press || move || what == "release")
			{
				if(what != "release") io.AddMousePosEvent(x, y);
				pass();
				if(!move) io.AddMouseButtonEvent(ImGuiMouseButton_Left, press);
				pass();
				pass();
				return true;
			}
			ImGuiKey key = ImGuiKey_None;
			if(what.size() == 1 && what[0] >= 'A' && what[0] <= 'Z') key = static_cast<ImGuiKey>(ImGuiKey_A + (what[0] - 'A'));
			if(what == "Delete") key = ImGuiKey_Delete;
			if(!click && !drag && key == ImGuiKey_None) return false;
			io.AddKeyEvent(modifier, ctrl);
			if(key != ImGuiKey_None)
			{
				io.AddKeyEvent(key, true);
				pass();
				io.AddKeyEvent(key, false);
			}
			else
			{
				io.AddMousePosEvent(x, y);
				pass();
				io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
				pass();
				// In two steps, as a hand moves it.
				if(drag) io.AddMousePosEvent((x + x2) / 2.0f, (y + y2) / 2.0f);
				pass();
				if(drag) io.AddMousePosEvent(x2, y2);
				pass();
				io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
			}
			pass();
			io.AddKeyEvent(modifier, false);
			pass();
			return true;
		}
	}

	int windowShot(const Arguments& arguments, Document& document)
	{
		SDL_SetMainReady();
		SDL_Surface* surface = SDL_CreateSurface(WINDOW_WIDTH, WINDOW_HEIGHT, SDL_PIXELFORMAT_RGBA32);
		SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
		int code = 0;
		if(!renderer)
		{
			std::fprintf(stderr, "satmodel: no picture of the window: %s\n", SDL_GetError());
			SDL_DestroySurface(surface);
			return 1;
		}
		{
			Window ui(arguments, document, renderer, 1.0f);
			const std::vector<int> frames = arguments.frames.empty() ? std::vector<int>{ 0 } : arguments.frames;
			const auto pass = [&]
			{
				ImGuiIO& io = ImGui::GetIO();
				io.DisplaySize = ImVec2(static_cast<float>(WINDOW_WIDTH), static_cast<float>(WINDOW_HEIGHT));
				io.DeltaTime = 1.0f / TICKS_A_SECOND;
				ImGui_ImplSDLRenderer3_NewFrame();
				ImGui::NewFrame();
				ui.draw();
				ImGui::Render();
				SDL_SetRenderDrawColor(renderer, 0xD9, 0xD7, 0xD2, 0xFF);
				SDL_RenderClear(renderer);
				ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
			};
			// The first pass gives the tables and the groups their sizes, and the second draws with them.
			constexpr int SETTLED = 3;
			ui.frameSet(frames[0]);
			for(int i = 0; i < SETTLED; i++) pass();
			for(const std::string& input : arguments.inputs)
				if(!inputDo(ui, input, pass))
				{
					std::fprintf(stderr, "satmodel: --input %s: not something the mouse or a key does\n", input.c_str());
					code = 1;
				}
			for(int frame : frames)
			{
				ui.frameSet(frame);
				for(int i = 0; i < SETTLED; i++) pass();
				SDL_RenderPresent(renderer);
				Picture picture;
				picture.width = surface->w;
				picture.height = surface->h;
				for(int y = 0; y < surface->h; y++)
				{
					const uint8_t* row = static_cast<const uint8_t*>(surface->pixels) + static_cast<ptrdiff_t>(y) * surface->pitch;
					picture.rgba.insert(picture.rgba.end(), row, row + static_cast<ptrdiff_t>(surface->w) * 4);
				}
				const std::string path = framePath(arguments, arguments.shot, frame);
				if(!writePicture(path, picture))
				{
					std::fprintf(stderr, "satmodel: cannot write %s\n", path.c_str());
					code = 1;
				}
			}
		}
		SDL_DestroyRenderer(renderer);
		SDL_DestroySurface(surface);
		return code;
	}
}

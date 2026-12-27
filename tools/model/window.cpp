/**
 *    Name:         window.cpp
 *    Description:  The model editor's window (#1049): the file's model and the Saturn's side by side, the views over them, the
 *                  faces' list and the animation's time.
 *    Version:      0.1.0
 *    Created:      26-12-2026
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
#include <mutex>
#include <set>

#include "app/icons.h"
#include "app/ui_theme.h"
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
		constexpr int TICKS_A_SECOND = 60;

		// The marks over the pictures, apart from any colour of the interface's.
		constexpr ImU32 MARK_ALONE = IM_COL32(0xF2, 0xA9, 0x00, 0xFF), MARK_QUAD = IM_COL32(0xE0, 0x2F, 0x8A, 0xFF),
			MARK_UNSEEN = IM_COL32(0x00, 0xA8, 0xB8, 0xFF), MARK_WIRE = IM_COL32(0xFF, 0xFF, 0xFF, 0x90),
			MARK_PICKED = IM_COL32(0x4D, 0x7C, 0xFF, 0xFF), MARK_PROBLEM = IM_COL32(0xE5, 0x2D, 0x20, 0xFF);
		constexpr int MARK_ALPHA = 0x78;

		ImU32 faint(ImU32 colour, int alpha) { return (colour & ~IM_COL32_A_MASK) | static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT; }

		enum class Layout { Both, Original, Saturn };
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
				this->_picked.insert(arguments.picked.begin(), arguments.picked.end());
				this->modelNew();
			}
			~Window()
			{
				for(Texture* t : { &this->_saturnTexture, &this->_originalTexture, &this->_smallTexture, &this->_saturnMarks, &this->_originalMarks })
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
			void open(const std::string& path)
			{
				this->_document.open(path, this->_document.options());
				this->_frame = 0;
				this->_picked.clear();
				this->_viewKept = false;
				this->modelNew();
			}
			bool playing() const { return this->_playing; }

			// The interface, between ImGui's NewFrame and Render.
			void draw()
			{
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
			}

		private:
			static std::string quoted(const std::string& word) { return word.find(' ') == std::string::npos ? word : "\"" + word + "\""; }
			static std::vector<std::string> words(const std::string& line)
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
				this->_convertedOf.assign(this->_document.isOpen() ? static_cast<size_t>(this->run().read.face_count) : 0, -1);
				if(this->_document.converted())
					for(int f = 0; f < this->run().face_count; f++)
						for(int p = 0; p < this->run().faces[f].part_count; p++)
						{
							const int origin = this->run().decided.faces[this->run().parts[this->run().faces[f].first_part + p]].origin;
							if(origin >= 0) this->_convertedOf[static_cast<size_t>(origin)] = f;
						}
				for(auto i = this->_picked.begin(); i != this->_picked.end();)
					i = *i < 0 || *i >= this->run().face_count ? this->_picked.erase(i) : std::next(i);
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

			// The mark a converted face has, 0 for none: the first that stands for something worse.
			ImU32 markOf(int face) const
			{
				if(face < 0 || face >= this->run().face_count) return 0;
				const FaceKind& kind = this->_document.kinds()[static_cast<size_t>(face)];
				if(this->_picked.count(face)) return MARK_PICKED;
				if(kind.problem) return MARK_PROBLEM;
				if(this->_quads && (kind.concave || kind.twisted)) return MARK_QUAD;
				if(this->_alone && kind.alone) return MARK_ALONE;
				return 0;
			}
			void marks(Texture& t, const Picture& picture, bool original)
			{
				std::vector<uint32_t> dots(picture.face.size(), 0u);
				for(size_t i = 0; i < dots.size(); i++)
				{
					int face = picture.face[i];
					if(face < 0) continue;
					if(original) face = this->_convertedOf[static_cast<size_t>(face)];
					const ImU32 mark = this->markOf(face);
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
					this->_places = placesOf(this->run().decided, this->_frame, this->_view);
					this->_here.assign(static_cast<size_t>(this->run().face_count), true);
					for(int face : this->_saturn.face)
						if(face >= 0) this->_here[static_cast<size_t>(face)] = false;
				}
				if(this->_document.converted())
				{
					drawOriginal(this->run(), this->run().read, this->_frame, this->_view, this->_arguments.back, finer, this->_original);
					this->textureSet(this->_originalTexture, this->_original.rgba.data(), this->_original.width, this->_original.height, SDL_SCALEMODE_LINEAR);
					this->marks(this->_originalMarks, this->_original, true);
					this->_originalPlaces = placesOf(this->run().read, this->_frame, this->_view);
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
				const bool both = this->_layout == Layout::Both, side = beside >= over;
				float scale = both ? std::max(beside, over) : alone;
				// Whole dots when there is room for two or more.
				if(scale >= 2.0f) scale = std::floor(scale);
				this->pictures(std::max(1, static_cast<int>(std::ceil(scale))));
				const ImVec2 size(width * scale, height * scale);
				const ImVec2 start = ImGui::GetCursorPos();
				const ImVec2 cell(both && side ? (room.x - gap) / 2.0f : room.x, both && !side ? (room.y - gap) / 2.0f : room.y);
				if(this->_layout != Layout::Saturn)
				{
					ImGui::SetCursorPos(ImVec2(start.x + (cell.x - size.x) / 2.0f, start.y));
					this->view("The file's", this->_originalTexture, this->_originalMarks, size, scale, true);
				}
				if(this->_layout != Layout::Original)
				{
					const ImVec2 at(start.x + (both && side ? cell.x + gap : 0.0f), start.y + (both && !side ? cell.y + gap : 0.0f));
					ImGui::SetCursorPos(ImVec2(at.x + (cell.x - size.x) / 2.0f, at.y));
					this->view("The Saturn's", this->_saturnTexture, this->_saturnMarks, size, scale, false);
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
				if(original) ImGui::Text("%d faces, a depth buffer", this->run().read.face_count);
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
					const MeshDoc& doc = this->run().read;
					for(int f = 0; f < doc.face_count; f++)
					{
						const MeshDocFace& face = doc.faces[f];
						const int converted = this->_convertedOf[static_cast<size_t>(f)];
						const bool picked = converted >= 0 && this->_picked.count(converted) != 0;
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
					const bool picked = this->_picked.count(command.face) != 0;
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
				if(!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()) return;
				const bool left = ImGui::IsMouseDown(ImGuiMouseButton_Left), click = ImGui::IsItemDeactivated();
				const ImVec2 moved = ImGui::GetMouseDragDelta(left || (click && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
					? ImGuiMouseButton_Left : ImGui::IsMouseDown(ImGuiMouseButton_Right) ? ImGuiMouseButton_Right : ImGuiMouseButton_Middle, 0.0f);
				if(std::fabs(moved.x) + std::fabs(moved.y) >= CLICK * this->_scale) this->_dragging = true;
				if(this->_dragging && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) && ImGui::IsItemActive())
				{
					this->_free = false;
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
				if(click)
				{
					if(!this->_dragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) this->pick(at, scale, original);
					this->_dragging = false;
				}
			}

			void pick(const ImVec2& at, float scale, bool original)
			{
				const Picture& picture = original ? this->_original : this->_saturn;
				const float dots = original ? static_cast<float>(this->_finer) : 1.0f;
				const ImVec2 mouse = ImGui::GetIO().MousePos;
				const int x = static_cast<int>((mouse.x - at.x) / scale * dots), y = static_cast<int>((mouse.y - at.y) / scale * dots);
				if(x < 0 || y < 0 || x >= picture.width || y >= picture.height) return;
				int face = picture.face[static_cast<size_t>(y) * static_cast<size_t>(picture.width) + static_cast<size_t>(x)];
				if(original && face >= 0) face = this->_convertedOf[static_cast<size_t>(face)];
				this->pickFace(face);
			}
			void pickFace(int face)
			{
				const bool more = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift;
				const bool was = this->_picked.count(face) != 0;
				if(!more) this->_picked.clear();
				if(face >= 0 && more && was) this->_picked.erase(face);
				else if(face >= 0) this->_picked.insert(face);
				this->_scrollTo = face;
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
					this->faces();
				}
				this->optionsLine();
			}

			void costs()
			{
				const ModelRun& r = this->run();
				const List& list = this->_vdp1.list();
				this->heading("What it takes");
				if(ImGui::BeginTable("costs", 2, ImGuiTableFlags_SizingStretchProp))
				{
					this->fact("VDP1 commands, all its faces", "%d", r.face_count);
					this->fact("in this frame", "%d", static_cast<int>(list.commands.size()));
					this->fact("Points", "%d", r.point_count);
					this->fact("Dots the VDP1 writes in this frame", "%ld", this->_vdp1.dots());
					this->fact("Characters in VDP1 VRAM", "%d bytes", r.character_words * 2);
					if(r.palette_count) this->fact("Colours in colour RAM", "%d", r.palette_count);
					if(r.gouraud_count) this->fact("Gouraud tables", "%d", r.gouraud_count);
					ImGui::EndTable();
				}
				if(!list.cut.empty())
				{
					ImGui::PushStyleColor(ImGuiCol_Text, theme::BAD);
					ImGui::TextWrapped("%d faces reach past the near plane: libmic3d cuts them, and they aren't drawn here.", static_cast<int>(list.cut.size()));
					ImGui::PopStyleColor();
				}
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
				case Filter::Picked: return this->_picked.count(f) != 0;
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
				const float height = std::max(ImGui::GetTextLineHeightWithSpacing() * 6.0f, ImGui::GetContentRegionAvail().y - under);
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
				if(ImGui::Selectable(label, this->_picked.count(f) != 0, ImGuiSelectableFlags_SpanAllColumns))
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
					this->_document.open(this->_document.path(), words(this->_optionsText));
					this->modelNew();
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
					ImGui::TextUnformatted(this->_note.c_str());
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

			void keys()
			{
				const ImGuiIO& io = ImGui::GetIO();
				if(io.WantTextInput) return;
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
				if(ImGui::IsKeyPressed(ImGuiKey_Escape)) this->pickFace(-1);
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
						this->_note = "Written: " + stem + ".c and .h, " + this->_document.symbol();
					else this->_note = messages.substr(0, messages.find('\n'));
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
			std::vector<Place> _places, _originalPlaces;
			std::vector<int> _convertedOf;       // the converted face each of the file's went into
			std::vector<bool> _here, _everywhere;   // the faces with no dot in this picture, and in none
			bool _dirty = true, _drawn = false, _dragging = false;
			int _finer = 0;
			std::string _drawError;

			Layout _layout = Layout::Both;
			bool _wire = false, _alone = false, _quads = false, _unseen = false;
			Filter _filter = Filter::All;
			std::set<int> _picked;
			int _scrollTo = -1;
			std::string _optionsText, _note;
			bool _messagesOpen = false;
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
				bool any = ui.playing() ? SDL_PollEvent(&event) : SDL_WaitEventTimeout(&event, 100);
				for(; any; any = SDL_PollEvent(&event))
				{
					ImGui_ImplSDL3_ProcessEvent(&event);
					if(event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) ui.quit = true;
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
			for(int frame : frames)
			{
				ui.frameSet(frame);
				// The first pass gives the tables and the groups their sizes, and the second draws with them.
				for(int pass = 0; pass < 3; pass++)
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
				}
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

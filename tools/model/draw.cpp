/**
 *    Name:         draw.cpp
 *    Description:  The converted model through chevoz's VDP1, and the original through a depth buffer (#1049).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "draw.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "machine/png.h"
#include "system_bus/system_bus.h"
#include "vdp1/vdp1.h"

namespace satmodel
{
	namespace
	{
		constexpr uint32_t VRAM_BYTES = 0x80000;
		constexpr uint32_t TABLE_BYTES = 0x20;
		constexpr uint32_t CHARACTERS_AT = 0x10000;
		constexpr uint32_t CHARACTER_ALIGN = 0x20;
		constexpr int BANK_WIDTH = 512;
		constexpr int CORNERS = 4;

		// CMDCTRL of the commands before the faces (ST-013-R3, Table 6.1 p. 71) and of the end.
		constexpr uint16_t CTRL_SYSTEM_CLIP = 0x0009, CTRL_LOCAL = 0x000A, CTRL_END = 0x8000;
		// A face's link, jump assign, isn't written: the faces follow one another here, so the jump mode is next.
		constexpr uint16_t CTRL_JUMP = 0x7000;
		constexpr uint32_t REG_TVMR = 0x00, REG_FBCR = 0x02;
		constexpr uint16_t RGB_MSB = 0x8000;

		void colourOf(uint16_t word, uint8_t* rgba)
		{
			for(int k = 0; k < 3; k++) rgba[k] = static_cast<uint8_t>((word >> (5 * k) & 31) << 3);
			rgba[3] = 255;
		}
		uint16_t wordOf(const Back& back) { return static_cast<uint16_t>(back.r | back.g << 5 | back.b << 10 | RGB_MSB); }

		void blank(Picture& picture, int width, int height, const Back& back)
		{
			picture.width = width;
			picture.height = height;
			const size_t dots = static_cast<size_t>(width) * static_cast<size_t>(height);
			picture.rgba.resize(dots * 4);
			picture.face.assign(dots, -1);
			for(size_t i = 0; i < dots; i++) colourOf(wordOf(back), &picture.rgba[i * 4]);
		}
	}

	struct Vdp1::Chip
	{
		std::unique_ptr<saturn::SystemBus> bus = std::make_unique<saturn::SystemBus>();
		std::unique_ptr<saturn::Vdp1> vdp1 = std::make_unique<saturn::Vdp1>(bus.get());
		saturn::Vdp1::DotRecord record;

		Chip()
		{
			// One bank of 512 by 256 dots of 16 bits, latched by a switch as a program's first change does.
			for(uint32_t at : { REG_TVMR, REG_FBCR })
				bus->vdp1Regs[at] = bus->vdp1Regs[at + 1] = 0;
			vdp1->_swapBanks();
			vdp1->dotRecord = &record;
		}
		void word(uint32_t at, uint16_t value)
		{
			bus->vdp1Vram[at] = static_cast<uint8_t>(value >> 8);
			bus->vdp1Vram[at + 1] = static_cast<uint8_t>(value);
		}
	};

	Vdp1::Vdp1() : _chip(std::make_unique<Chip>()) {}
	Vdp1::~Vdp1() = default;

	bool Vdp1::draw(const ModelRun& run, int frame, const View& view, const Back& back, Picture& picture, std::string& error)
	{
		Chip& chip = *this->_chip;
		// Two commands before the faces and the end after them.
		const uint32_t tables = static_cast<uint32_t>(run.face_count + 3) * TABLE_BYTES;
		const uint32_t characters = std::max(CHARACTERS_AT, (tables + CHARACTER_ALIGN - 1) / CHARACTER_ALIGN * CHARACTER_ALIGN);
		const uint32_t gourauds = characters + static_cast<uint32_t>(run.character_words) * 2;
		this->_list = listOf(run, frame, view, characters, gourauds);
		const uint32_t end = gourauds + static_cast<uint32_t>(run.gouraud_count) * CORNERS * 2
			+ static_cast<uint32_t>(this->_list.gourauds.size()) * 2;
		blank(picture, view.width, view.height, back);
		if(end > VRAM_BYTES)
		{
			error = "the list, the characters and the Gouraud tables take " + std::to_string(end) + " bytes, and VDP1 VRAM has "
				+ std::to_string(VRAM_BYTES);
			return false;
		}

		uint32_t at = 0;
		const auto table = [&chip, &at](uint16_t ctrl, uint16_t pmod, uint16_t colr, uint16_t srca, uint16_t size, const int* x,
			const int* y, uint16_t grda)
		{
			const uint16_t words[] = { ctrl, 0, pmod, colr, srca, size };
			for(uint32_t k = 0; k < 6; k++) chip.word(at + k * 2, words[k]);
			for(uint32_t k = 0; k < CORNERS; k++)
			{
				chip.word(at + 12 + k * 4, static_cast<uint16_t>(x[k]));
				chip.word(at + 14 + k * 4, static_cast<uint16_t>(y[k]));
			}
			chip.word(at + 28, grda);
			at += TABLE_BYTES;
		};
		// The screen, and its centre as the origin (libmic3d's local coordinates).
		const int clipX[CORNERS] = { 0, 0, view.width - 1, 0 }, clipY[CORNERS] = { 0, 0, view.height - 1, 0 };
		const int localX[CORNERS] = { view.width / 2, 0, 0, 0 }, localY[CORNERS] = { view.height / 2, 0, 0, 0 };
		table(CTRL_SYSTEM_CLIP, 0, 0, 0, 0, clipX, clipY, 0);
		table(CTRL_LOCAL, 0, 0, 0, 0, localX, localY, 0);
		for(const Command& cmd : this->_list.commands)
			table(static_cast<uint16_t>(cmd.ctrl & ~CTRL_JUMP), cmd.pmod, cmd.colr, cmd.srca, cmd.size, cmd.x, cmd.y, cmd.grda);
		chip.word(at, CTRL_END);
		for(int k = 0; k < run.character_words; k++) chip.word(characters + static_cast<uint32_t>(k) * 2, run.characters[k]);
		at = gourauds;
		for(int g = 0; g < run.gouraud_count; g++)
			for(int k = 0; k < CORNERS; k++, at += 2) chip.word(at, run.gourauds[g][k]);
		for(uint16_t w : this->_list.gourauds)
		{
			chip.word(at, w);
			at += 2;
		}

		std::fill(chip.bus->vdp1Fb.begin(), chip.bus->vdp1Fb.end(), uint8_t{ 0 });
		chip.record.tables.clear();
		chip.record.ends.clear();
		chip.record.costs.clear();
		chip.record.dots.clear();
		chip.vdp1->_drawCommands();
		this->_dots = static_cast<long>(chip.record.dots.size());

		size_t dot = 0;
		for(size_t t = 0; t < chip.record.tables.size(); t++)
		{
			const int command = static_cast<int>(chip.record.tables[t] / TABLE_BYTES) - 2;
			for(; dot < chip.record.ends[t]; dot++)
			{
				const int x = static_cast<int>(chip.record.dots[dot] % BANK_WIDTH), y = static_cast<int>(chip.record.dots[dot] / BANK_WIDTH);
				if(command >= 0 && x < view.width && y < view.height)
					picture.face[static_cast<size_t>(y * view.width + x)] = this->_list.commands[static_cast<size_t>(command)].face;
			}
		}
		for(int y = 0; y < view.height; y++)
			for(int x = 0; x < view.width; x++)
			{
				const size_t in = static_cast<size_t>(y * BANK_WIDTH + x) * 2;
				const uint16_t word = static_cast<uint16_t>(chip.bus->vdp1Fb[in] << 8 | chip.bus->vdp1Fb[in + 1]);
				// The VDP2 shows a word with its MSB set as RGB and any other as an entry of colour RAM, 0 as nothing.
				if(word & RGB_MSB) colourOf(word, &picture.rgba[static_cast<size_t>(y * view.width + x) * 4]);
				else if(word != 0) colourOf(run.palette[word & 0xFF], &picture.rgba[static_cast<size_t>(y * view.width + x) * 4]);
			}
		return true;
	}

	namespace
	{
		struct Eye
		{
			double x, y, z;                      // the screen's axes, z the distance in front of the eye
			double u, v;
			double light[3];
		};

		// The view's camera in floating point: what view.cpp rounds.
		struct Camera
		{
			double m[3][3], move[3], distance, near_;

			explicit Camera(const View& view)
			{
				constexpr double TURN = 2.0 * 3.14159265358979323846 / ANGLE_TURN;
				const double sx = std::sin(view.pitch * TURN), cx = std::cos(view.pitch * TURN);
				const double sy = std::sin(view.yaw * TURN), cy = std::cos(view.yaw * TURN);
				const double scale = std::ldexp(1.0, view.scale);
				// Rx Ry: a vertex turns about Y first.
				const double r[3][3] = { { cy, 0.0, sy }, { sx * sy, cx, -sx * cy }, { -cx * sy, sx, cx * cy } };
				for(int i = 0; i < 3; i++)
					for(int k = 0; k < 3; k++) this->m[i][k] = r[i][k] * scale;
				for(int k = 0; k < 3; k++) this->move[k] = static_cast<double>(view.camera[k]) / FIX16_ONE;
				const Planes planes = planesOf(view);
				this->distance = static_cast<double>(planes.distance) / FIX16_ONE;
				this->near_ = static_cast<double>(planes.near_) / FIX16_ONE;
			}
			Eye see(const double* p) const
			{
				double at[3];
				for(int i = 0; i < 3; i++) at[i] = this->m[i][0] * p[0] + this->m[i][1] * p[1] + this->m[i][2] * p[2] - this->move[i];
				return { at[0], -at[1], -at[2], 0.0, 0.0, { 1.0, 1.0, 1.0 } };
			}
		};

		Eye between(const Eye& a, const Eye& b, double t)
		{
			Eye e{};
			e.x = a.x + (b.x - a.x) * t;
			e.y = a.y + (b.y - a.y) * t;
			e.z = a.z + (b.z - a.z) * t;
			e.u = a.u + (b.u - a.u) * t;
			e.v = a.v + (b.v - a.v) * t;
			for(int k = 0; k < 3; k++) e.light[k] = a.light[k] + (b.light[k] - a.light[k]) * t;
			return e;
		}
	}

	void drawOriginal(const ModelRun& run, const MeshDoc& doc, int frame, const View& view, const Back& back, int finer,
		Picture& picture)
	{
		blank(picture, view.width * finer, view.height * finer, back);
		const Camera camera(view);
		std::vector<double> depths(picture.face.size(), std::numeric_limits<double>::infinity());
		const double scale = camera.distance * finer;
		const double middleX = picture.width / 2.0, middleY = picture.height / 2.0;
		for(int f = 0; f < doc.face_count; f++)
		{
			const MeshDocFace& face = doc.faces[f];
			const MeshDocMaterial* material = face.material >= 0 ? &doc.materials[face.material] : nullptr;
			const ModelRunPicture* texture = material && material->picture >= 0 && material->picture < run.picture_count
				&& run.pictures[material->picture].rgba ? &run.pictures[material->picture] : nullptr;
			// The near plane cuts it, as a console's program would see it cut.
			std::vector<Eye> corners;
			Eye all[CORNERS];
			for(int k = 0; k < face.count; k++)
			{
				all[k] = camera.see(mesh_doc_v(&doc, face.corners[k], frame));
				all[k].u = face.uv[k][0];
				all[k].v = face.uv[k][1];
				for(int c = 0; c < 3; c++) all[k].light[c] = (face.light[k] >> (8 * c) & 0xFF) / 255.0;
			}
			for(int k = 0; k < face.count; k++)
			{
				const Eye& a = all[k];
				const Eye& b = all[(k + 1) % face.count];
				if(a.z >= camera.near_) corners.push_back(a);
				if((a.z >= camera.near_) != (b.z >= camera.near_)) corners.push_back(between(a, b, (camera.near_ - a.z) / (b.z - a.z)));
			}
			for(size_t t = 2; t < corners.size(); t++)
			{
				const Eye* e[3] = { &corners[0], &corners[t - 1], &corners[t] };
				double x[3], y[3];
				for(int k = 0; k < 3; k++)
				{
					x[k] = e[k]->x / e[k]->z * scale + middleX;
					y[k] = e[k]->y / e[k]->z * scale + middleY;
				}
				// Counterclockwise on a screen whose rows go down is a negative area: the side libmic3d draws.
				const double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
				if(!(area < 0.0)) continue;
				const int left = std::max(0, static_cast<int>(std::floor(std::min({ x[0], x[1], x[2] }) - 0.5)));
				const int right = std::min(picture.width - 1, static_cast<int>(std::ceil(std::max({ x[0], x[1], x[2] }))));
				const int top = std::max(0, static_cast<int>(std::floor(std::min({ y[0], y[1], y[2] }) - 0.5)));
				const int bottom = std::min(picture.height - 1, static_cast<int>(std::ceil(std::max({ y[0], y[1], y[2] }))));
				for(int py = top; py <= bottom; py++)
					for(int px = left; px <= right; px++)
					{
						double w[3], over = 0.0;
						bool in = true;
						for(int k = 0; k < 3; k++)
						{
							const int i = (k + 1) % 3, j = (k + 2) % 3;
							w[k] = ((x[j] - x[i]) * (py + 0.5 - y[i]) - (px + 0.5 - x[i]) * (y[j] - y[i])) / area;
							in = in && w[k] >= 0.0;
							w[k] /= e[k]->z;
							over += w[k];
						}
						if(!in) continue;
						const size_t at = static_cast<size_t>(py) * static_cast<size_t>(picture.width) + static_cast<size_t>(px);
						const double z = 1.0 / over;
						if(!(z < depths[at])) continue;
						double rgb[3] = { 1.0, 1.0, 1.0 };
						if(texture)
						{
							double u = 0.0, v = 0.0;
							for(int k = 0; k < 3; k++)
							{
								u += w[k] * e[k]->u * z;
								v += w[k] * e[k]->v * z;
							}
							const int tx = std::clamp(static_cast<int>(std::floor(u * texture->w)), 0, texture->w - 1);
							const int ty = std::clamp(static_cast<int>(std::floor((1.0 - v) * texture->h)), 0, texture->h - 1);
							const unsigned char* texel = texture->rgba + (static_cast<size_t>(ty) * static_cast<size_t>(texture->w) + static_cast<size_t>(tx)) * 4;
							if(texel[3] < 128) continue;
							for(int c = 0; c < 3; c++) rgb[c] = texel[c] / 255.0;
						}
						else if(material)
						{
							for(int c = 0; c < 3; c++) rgb[c] = material->rgb[c];
						}
						depths[at] = z;
						picture.face[at] = f;
						for(int c = 0; c < 3; c++)
						{
							double light = 0.0;
							for(int k = 0; k < 3; k++) light += w[k] * e[k]->light[c] * z;
							picture.rgba[at * 4 + static_cast<size_t>(c)] = static_cast<uint8_t>(std::clamp(rgb[c] * light, 0.0, 1.0) * 255.0 + 0.5);
						}
					}
			}
		}
	}

	std::vector<Place> placesOf(const MeshDoc& doc, int frame, const View& view)
	{
		const Camera camera(view);
		std::vector<Place> places(static_cast<size_t>(doc.v_count));
		for(int i = 0; i < doc.v_count; i++)
		{
			const Eye eye = camera.see(mesh_doc_v(&doc, i, frame));
			Place& place = places[static_cast<size_t>(i)];
			place.away = eye.z;
			place.seen = eye.z >= camera.near_;
			if(!place.seen) continue;
			place.x = eye.x / eye.z * camera.distance + view.width / 2.0;
			place.y = eye.y / eye.z * camera.distance + view.height / 2.0;
		}
		return places;
	}

	void dragOf(const View& view, double away, double* right, double* down)
	{
		const Camera camera(view);
		// m is a turn times the scale, whose inverse is its transpose over the scale's square.
		const double scale = std::ldexp(1.0, view.scale);
		const double step = away / camera.distance / (scale * scale);
		for(int k = 0; k < 3; k++)
		{
			right[k] = camera.m[0][k] * step;
			down[k] = -camera.m[1][k] * step;
		}
	}

	Picture enlarged(const Picture& picture, int times)
	{
		Picture out;
		out.width = picture.width * times;
		out.height = picture.height * times;
		const size_t dots = static_cast<size_t>(out.width) * static_cast<size_t>(out.height);
		out.rgba.resize(dots * 4);
		out.face.resize(dots);
		for(int y = 0; y < out.height; y++)
			for(int x = 0; x < out.width; x++)
			{
				const size_t from = static_cast<size_t>(y / times * picture.width + x / times);
				const size_t to = static_cast<size_t>(y) * static_cast<size_t>(out.width) + static_cast<size_t>(x);
				std::copy_n(&picture.rgba[from * 4], 4, &out.rgba[to * 4]);
				out.face[to] = picture.face[from];
			}
		return out;
	}

	bool writePicture(const std::string& path, const Picture& picture)
	{
		return saturn::machine::writePng(path, picture.width, picture.height, picture.rgba);
	}
}

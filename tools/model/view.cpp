/**
 *    Name:         view.cpp
 *    Description:  libmic3d's way from a mesh to its command list, for the PC (#1049).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each step names the function it is (sdk/janus/libmic3d/render.c unless it says another file), and does it with the same
 *    operations on the same widths, so the rounding is the same: tools/tests/satmodel_test.py holds it against a program on
 *    the emulator dot by dot. What is left out is what the mesh alone doesn't have: the light while it runs, the cut of a
 *    face across the near plane or the VDP1's coordinates, which are counted, and the pieces of a subdivided face.
 */

#include "view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "sine.h"

namespace satmodel
{
	namespace
	{
		constexpr int CORNERS = 4;
		constexpr int AXES = 3;

		// CMDCTRL's flips, and CMDPMOD's pre-clipping disable and Gouraud bits (ST-013-R3, pp. 71, 82 and 92).
		constexpr uint16_t CTRL_FLIP_H = 0x0010;
		constexpr uint16_t CTRL_FLIP_V = 0x0020;
		constexpr uint16_t PMOD_PRE_CLIPPING_DISABLE = 0x0800;
		constexpr uint16_t PMOD_GOURAUD = 0x0004;
		// CMDSRCA, CMDGRDA and a lookup table's CMDCOLR count 8 bytes.
		constexpr uint32_t ADDRESS_UNIT = 8;
		constexpr uint32_t GOURAUD_BYTES = 8;
		constexpr uint16_t PMOD_MODE = 0x0038;
		constexpr uint16_t PMOD_LOOKUP = 0x0008;
		// The VDP1 takes a vertex from -1024 to 1023 (#142).
		constexpr int VERTEX_BIAS = 1024;
		constexpr uint32_t VERTEX_MASK = 0x7FF;

		// What a point is past, as render.c's outcodes.
		enum Past : unsigned
		{
			PAST_LEFT = 1, PAST_RIGHT = 2, PAST_TOP = 4, PAST_BOTTOM = 8,
			PAST_SIDES = 15,
			PAST_FAR = 16, PAST_CUT = 32, PAST_NEAR = 64,
			PAST_OFF_SHIFT = 8, PAST_OFF = PAST_SIDES << PAST_OFF_SHIFT
		};
		// How far off a side a point has to be for a face to be left out whole (OFF_MARGIN).
		constexpr int OFF_MARGIN = 3;

		// clamp's ends of render.c's levels and math3d.c's field of view, 20 to 120 degrees.
		constexpr int NEAR_LEVEL_MIN = 1, NEAR_LEVEL_MAX = 8, FAR_LEVEL_MAX = 3;
		constexpr int FOV_MIN = ANGLE_TURN * 20 / 360, FOV_MAX = ANGLE_TURN * 120 / 360;

		// fix16_mul and fix16_high_mul: the product's middle 32 bits and its high ones, both rounded down.
		int32_t mul(int32_t a, int32_t b) { return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 16); }
		int32_t highMul(int32_t a, int32_t b) { return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 32); }

		// The DIVU's 64 by 32 (SH7604): towards zero, and on overflow or by zero the end of the range the signs give.
		int32_t divide(int32_t dividend, int32_t divisor)
		{
			const int64_t wide = static_cast<int64_t>(dividend) * FIX16_ONE;
			const bool negative = (dividend < 0) != (divisor < 0);
			const int64_t quotient = divisor != 0 ? wide / divisor : negative ? INT64_MIN : INT64_MAX;
			if(quotient > INT32_MAX) return INT32_MAX;
			if(quotient < INT32_MIN) return INT32_MIN;
			return static_cast<int32_t>(quotient);
		}

		// fix16_sincos: the table's entry below the angle, 64 angle_t each, and the cosine a quarter of a turn on.
		// math3d_view_distance_calc (gamemath/math3d.c) is linear between the entries for half a field of view, whose
		// low 7 bits are the weight.
		int32_t sine(int angle) { return satmodel_sine(static_cast<unsigned>(angle) >> 6); }
		int32_t cosine(int angle) { return satmodel_sine((static_cast<unsigned>(angle) >> 6) + 256); }

		struct Matrix
		{
			int32_t row[AXES][AXES];
			int32_t move[AXES];
		};

		// A row by a column or a point, added up whole and then rounded down once, as mac.l and xtrct do.
		int32_t rowMul(const int32_t* row, const int32_t* by, int step = 1)
		{
			int64_t sum = 0;
			for(int k = 0; k < AXES; k++) sum += static_cast<int64_t>(row[k]) * by[k * step];
			return static_cast<int32_t>(sum >> 16);
		}

		// The viewer sample's matrices: the identity at the model's scale, fix16_mat33_x_rotate by the pitch and y_rotate
		// by the yaw; and the camera's, which looks down -Z.
		Matrix matrixOf(const View& view)
		{
			const int32_t one = view.scale >= 0 ? FIX16_ONE << view.scale : FIX16_ONE >> -view.scale;
			int32_t m[AXES][AXES] = { { one, 0, 0 }, { 0, one, 0 }, { 0, 0, one } };
			const int32_t sx = sine(view.pitch), cx = cosine(view.pitch);
			for(auto& r : m)
			{
				const int32_t y = r[1], z = r[2];
				r[1] = mul(y, cx) + mul(z, sx);
				r[2] = -mul(y, sx) + mul(z, cx);
			}
			const int32_t sy = sine(view.yaw), cy = cosine(view.yaw);
			for(auto& r : m)
			{
				const int32_t x = r[0], z = r[2];
				r[0] = mul(x, cy) - mul(z, sy);
				r[2] = mul(x, sy) + mul(z, cy);
			}
			// camera_lookat with the up vector 0, -1, 0 gives exactly these, and fix16_mat43_mul with them only signs.
			static const int32_t looks[AXES] = { -FIX16_ONE, -FIX16_ONE, FIX16_ONE };
			Matrix out;
			for(int i = 0; i < AXES; i++)
			{
				int32_t look[AXES] = { 0, 0, 0 };
				look[i] = looks[i];
				for(int k = 0; k < AXES; k++) out.row[i][k] = rowMul(look, &m[0][k], AXES);
				out.move[i] = -rowMul(look, view.camera);
			}
			return out;
		}

		// _outcode_sides.
		unsigned sidesOf(int x, int y, int clipX, int clipY)
		{
			unsigned sides = x < -clipX ? PAST_LEFT : x > clipX ? PAST_RIGHT : 0u;
			return sides | (y < -clipY ? PAST_TOP : y > clipY ? PAST_BOTTOM : 0u);
		}

		// _off_reach_calculate.
		int32_t reachOf(int32_t slope, int32_t w)
		{
			const int64_t product = static_cast<int64_t>(slope) * w;
			const int32_t whole = static_cast<int32_t>(product >> 32);
			if(whole != static_cast<int16_t>(whole)) return whole < 0 ? -INT32_MAX : INT32_MAX;
			return static_cast<int32_t>(product >> 16);
		}

		int clamped(int32_t v) { return std::clamp<int32_t>(v, INT16_MIN, INT16_MAX); }

		struct Point
		{
			int x, y;
			int list;
			unsigned past;
			// depth_value_t's raw word.
			uint32_t depth() const { return static_cast<uint32_t>(static_cast<uint16_t>(this->list)) << 16 | this->past; }
		};
	}

	Planes planesOf(const View& view)
	{
		// math3d_view_distance_calc (gamemath/math3d.c), _near_update and _far_update.
		const int fov = std::clamp(view.fov, FOV_MIN, FOV_MAX);
		const int below = (fov >> 7) << 6, above = below + 64, weight = fov & 127;
		const auto between = [weight](int32_t a, int32_t b) { return (a * 128 + (b - a) * weight + 64) >> 7; };
		const int32_t width = (view.width * FIX16_ONE) >> 1;
		Planes planes;
		planes.distance = divide(mul(width, between(cosine(below), cosine(above))),
			between(sine(below), sine(above)));
		planes.near_ = planes.distance >> std::clamp(view.nearLevel + 1, NEAR_LEVEL_MIN, NEAR_LEVEL_MAX);
		planes.far_ = planes.distance << std::clamp(view.farLevel, 0, FAR_LEVEL_MAX);
		return planes;
	}

	List listOf(const ModelRun& run, int frame, const View& view, uint32_t characters, uint32_t gourauds)
	{
		List list;
		const Planes planes = planesOf(view);
		const Matrix m = matrixOf(view);
		const int clipX = view.width / 2, clipY = view.height / 2;
		const int last = view.lists - 1;
		// _sort_depth_update.
		const int32_t sortScale = last * FIX16_ONE;
		const int32_t depthScale = divide(-FIX16_ONE, planes.far_ - planes.near_);
		const int32_t depthOffset = mul(depthScale, planes.near_);
		// _perspective_update.
		const int32_t slopeX = divide((clipX + OFF_MARGIN) * FIX16_ONE, planes.distance);
		const int32_t slopeY = divide((clipY + OFF_MARGIN) * FIX16_ONE, planes.distance);

		// _points_project and _point_past.
		const int32_t* from = run.points + static_cast<size_t>(frame) * static_cast<size_t>(run.point_count) * AXES;
		std::vector<Point> points(static_cast<size_t>(run.point_count));
		list.points.reserve(points.size());
		for(size_t i = 0; i < points.size(); i++, from += AXES)
		{
			int32_t p[AXES];
			for(int k = 0; k < AXES; k++) p[k] = rowMul(m.row[k], from) + m.move[k];
			const int32_t scale = divide(planes.distance, p[2]);
			Point& point = points[i];
			point.x = clamped(highMul(scale, p[0]));
			point.y = clamped(highMul(static_cast<int32_t>(0u - static_cast<uint32_t>(scale)), p[1]));
			point.list = static_cast<int16_t>(highMul(sortScale, mul(depthScale, p[2]) + depthOffset));
			point.past = 0;
			if(point.list < 0)
			{
				const int32_t w = -p[2];
				const int32_t reachX = reachOf(slopeX, w), reachY = reachOf(slopeY, w);
				unsigned off = p[0] > reachX ? PAST_LEFT : 0u;
				off |= p[0] < -reachX ? PAST_RIGHT : 0u;
				off |= p[1] < -reachY ? PAST_TOP : 0u;
				off |= p[1] > reachY ? PAST_BOTTOM : 0u;
				point.past = PAST_CUT | (w - planes.near_ < 0 ? PAST_NEAR : 0u) | off << PAST_OFF_SHIFT;
			}
			else
			{
				const unsigned sides = sidesOf(point.x, point.y, clipX, clipY);
				point.past = (point.list > last ? PAST_FAR : 0u) | sides;
				if(sides) point.past |= sidesOf(point.x, point.y, clipX + OFF_MARGIN, clipY + OFF_MARGIN) << PAST_OFF_SHIFT;
				const uint32_t bx = static_cast<uint32_t>(point.x + VERTEX_BIAS), by = static_cast<uint32_t>(point.y + VERTEX_BIAS);
				if(sides && (bx | by) > VERTEX_MASK) point.past |= PAST_CUT;
			}
			list.points.push_back({ point.x, point.y, point.list, (point.past & PAST_CUT) != 0 });
		}

		// _face_run, and the lists of sort.c: a face goes in at its list's head.
		std::vector<Command> commands;
		std::vector<int> heads(static_cast<size_t>(view.lists), -1), nexts;
		for(int f = 0; f < run.face_count; f++)
		{
			const ModelRunFace& face = run.faces[f];
			const Point* corner[CORNERS];
			unsigned any = 0, all = ~0u;
			for(int k = 0; k < CORNERS; k++)
			{
				corner[k] = &points[face.corners[k]];
				any |= corner[k]->past;
				all &= corner[k]->past;
			}
			if(any & PAST_CUT)
			{
				if(all & (PAST_NEAR | PAST_OFF)) list.off++;
				else list.cut.push_back(f);
				continue;
			}
			if(all & PAST_SIDES)
			{
				list.off++;
				continue;
			}
			if(any & PAST_FAR)
			{
				list.far_++;
				continue;
			}
			// _face_backface_cull_test.
			const int acX = static_cast<int16_t>(corner[2]->x - corner[0]->x), acY = static_cast<int16_t>(corner[2]->y - corner[0]->y);
			const int bdX = static_cast<int16_t>(corner[3]->x - corner[1]->x), bdY = static_cast<int16_t>(corner[3]->y - corner[1]->y);
			if(acX * bdY >= acY * bdX)
			{
				list.back++;
				continue;
			}
			// _face_depth_calculate, by sort_type_t's values: BFR 0 and CENTER 3 are the centre of A and C.
			const uint32_t d[CORNERS] = { corner[0]->depth(), corner[1]->depth(), corner[2]->depth(), corner[3]->depth() };
			const uint32_t depth = face.sort == 1 ? std::min(std::min(d[0], d[1]), std::min(d[2], d[3])) >> 16
				: face.sort == 2 ? std::max(std::max(d[0], d[1]), std::max(d[2], d[3])) >> 16 : (d[0] + d[2]) >> 17;

			Command cmd{};
			cmd.face = f;
			cmd.ctrl = face.ctrl;
			cmd.pmod = face.pmod;
			cmd.colr = face.colr;
			if(face.slot >= 0)
			{
				cmd.srca = static_cast<uint16_t>(characters / ADDRESS_UNIT + run.textures[face.slot].index);
				cmd.size = run.textures[face.slot].size;
				if((face.pmod & PMOD_MODE) == PMOD_LOOKUP) cmd.colr = static_cast<uint16_t>(cmd.colr + characters / ADDRESS_UNIT);
			}
			uint32_t grda = gourauds / ADDRESS_UNIT + static_cast<uint32_t>(face.gouraud >= 0 ? face.gouraud : 0);
			unsigned turn = 0;
			if((any & PAST_SIDES) == 0)
			{
				cmd.pmod |= PMOD_PRE_CLIPPING_DISABLE;
			}
			else
			{
				// _face_turn and _face_turn_flips: corner A goes to the side of the screen that is drawn first.
				const unsigned past = corner[0]->past;
				if(past & (PAST_LEFT | PAST_RIGHT))
				{
					turn = 1;
					cmd.ctrl ^= CTRL_FLIP_H;
				}
				if(past & (PAST_TOP | PAST_BOTTOM))
				{
					turn ^= 3;
					cmd.ctrl ^= CTRL_FLIP_V;
				}
				if(turn != 0) list.turned++;
				if(turn != 0 && (face.pmod & PMOD_GOURAUD) && face.gouraud >= 0)
				{
					grda = (gourauds + static_cast<uint32_t>(run.gouraud_count) * GOURAUD_BYTES) / ADDRESS_UNIT
						+ static_cast<uint32_t>(list.gourauds.size() / CORNERS);
					for(unsigned k = 0; k < CORNERS; k++) list.gourauds.push_back(run.gourauds[face.gouraud][k ^ turn]);
				}
			}
			cmd.grda = static_cast<uint16_t>(grda);
			for(unsigned k = 0; k < CORNERS; k++)
			{
				cmd.x[k ^ turn] = corner[k]->x;
				cmd.y[k ^ turn] = corner[k]->y;
			}
			nexts.push_back(heads[depth]);
			heads[depth] = static_cast<int>(commands.size());
			commands.push_back(cmd);
		}
		// __sort_iterate: the farthest list first.
		list.commands.reserve(commands.size());
		for(int l = last; l >= 0; l--)
			for(int i = heads[static_cast<size_t>(l)]; i >= 0; i = nexts[static_cast<size_t>(i)])
				list.commands.push_back(commands[static_cast<size_t>(i)]);
		return list;
	}

	void aim(View& view, const double* point, double distance)
	{
		constexpr double TURN = 2.0 * 3.14159265358979323846 / ANGLE_TURN;
		const double scale = std::ldexp(1.0, view.scale);
		const double sx = std::sin(view.pitch * TURN), cx = std::cos(view.pitch * TURN);
		const double sy = std::sin(view.yaw * TURN), cy = std::cos(view.yaw * TURN);
		const double x = (point[0] * cy + point[2] * sy) * scale, z = (point[2] * cy - point[0] * sy) * scale, y = point[1] * scale;
		const double at[AXES] = { x, y * cx - z * sx, y * sx + z * cx + distance };
		constexpr double MOST = 32767.0;
		for(int k = 0; k < AXES; k++) view.camera[k] = static_cast<int32_t>(std::floor(std::clamp(at[k], -MOST, MOST) * FIX16_ONE + 0.5));
	}

	View viewOf(const ModelRun& run, double* target, double* distance)
	{
		View view;
		// The middle of its height, which the camera looks at, and the farthest a point is from there: the model turns about
		// the upright axis, so it is inside that ball at any turn.
		const size_t count = static_cast<size_t>(run.frames) * static_cast<size_t>(run.point_count);
		double low = 0.0, high = 0.0, ball = 1.0;
		for(size_t i = 0; i < count; i++)
		{
			const double y = run.points[i * AXES + 1];
			low = i == 0 ? y : std::min(low, y);
			high = i == 0 ? y : std::max(high, y);
		}
		const double middle = (low + high) / 2.0;
		for(size_t i = 0; i < count; i++)
		{
			const int32_t* p = run.points + i * AXES;
			const double x = p[0], y = p[1] - middle, z = p[2];
			ball = std::max(ball, std::sqrt(x * x + y * y + z * z));
		}
		// The ball between 32 and 64 units, which leaves it far from the near plane and from fix16's end.
		constexpr double BALL_MIN = 32.0 * FIX16_ONE;
		while(ball < BALL_MIN && view.scale < 14)
		{
			ball *= 2.0;
			view.scale++;
		}
		while(ball >= 2.0 * BALL_MIN && view.scale > -15)
		{
			ball /= 2.0;
			view.scale--;
		}
		view.yaw = -0x1400;
		view.pitch = 0x0C00;
		const double point[AXES] = { 0.0, middle / FIX16_ONE, 0.0 };
		// At FOV 90 a ball at twice its radius is 101 dots from the middle to its edge, of the 112 there are.
		const double away = ball * 2.0 / FIX16_ONE;
		aim(view, point, away);
		if(target) std::copy_n(point, AXES, target);
		if(distance) *distance = away;
		return view;
	}
}

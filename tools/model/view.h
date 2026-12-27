/**
 *    Name:         view.h
 *    Description:  The command list libmic3d makes of a converted model from a place (#1049): where each point falls, which
 *                  faces are drawn and in what order, and the words of their command tables, to the last bit.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    It is libmic3d's perspective camera written again for the PC in whole numbers (view.cpp says from where), because
 *    Janus's headers need GCC for the SH-2 and the editor builds with each system's own compiler, Visual C++ among them.
 */
#pragma once

#include <cstdint>
#include <vector>

#include "asset/model_run.h"

namespace satmodel
{
	// fix16_t's one, and a whole turn of angle_t's steps.
	constexpr int32_t FIX16_ONE = 0x10000;
	constexpr int ANGLE_TURN = 0x10000;

	// The camera looks down -Z with the model's +Y up the screen, and the model turns about X and then Y, as the viewer
	// sample has them (sdk/samples/viewer/view.h): the same numbers here and there give the same picture.
	struct View
	{
		int yaw = 0, pitch = 0;                  // angle_t
		int32_t camera[3] = { 0, 0, 208 * FIX16_ONE };   // fix16
		// The model's size, as a power of two: a game's own scale in the world matrix. libmic3d's planes are fixed by the
		// field of view, so a model of one unit or of ten thousand has to be brought to them.
		int scale = 0;
		int fov = 0x4000;                        // angle_t; 90 degrees
		int nearLevel = 7, farLevel = 1;         // render_near_level_set's and render_far_level_set's, libmic3d's defaults
		int lists = 256;                         // render_sort_depth_set's: a power of two
		int width = 352, height = 224;
	};

	// Where the planes come out, in fix16 units.
	struct Planes
	{
		int32_t distance, near_, far_;
	};
	Planes planesOf(const View& view);

	// Puts the camera distance units in front of a point of the model (in its own units), as the view's turn and scale leave it.
	void aim(View& view, const double* point, double distance);

	// The view that shows the whole of a model of every frame from the front, a little turned. target and distance, when
	// given, are aim's.
	View viewOf(const ModelRun& run, double* target = nullptr, double* distance = nullptr);

	// A point on the screen, from its centre.
	struct Dot
	{
		int x, y;
		int list;                                // its depth, as a sort list
		bool cut;                                // before the near plane, or past the VDP1's coordinates
		bool drawable() const { return !this->cut; }
	};

	// A command table: a face's.
	struct Command
	{
		int face;
		uint16_t ctrl, pmod, colr, srca, size, grda;
		int x[4], y[4];
	};

	struct List
	{
		std::vector<Dot> points;
		std::vector<Command> commands;           // in the order the VDP1 draws them
		std::vector<uint16_t> gourauds;          // the tables libmic3d makes for the faces it turns, four words each
		std::vector<int> cut;                    // the faces across the near plane, which libmic3d cuts and this leaves out
		int back = 0, off = 0, far_ = 0;         // the ones not drawn: turned away, off the screen, past the far plane
		int turned = 0;                          // drawn from another corner, since one is past the screen's sides
	};

	// The list of a frame. characters is where the program put the model's characters in VDP1 VRAM, and gourauds its Gouraud
	// tables; the list's own tables follow the model's.
	List listOf(const ModelRun& run, int frame, const View& view, uint32_t characters, uint32_t gourauds);
}

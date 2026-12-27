/**
 *    Name:         draw.h
 *    Description:  The pictures the editor shows (#1049): the converted model as the VDP1 draws it, with the face each dot is
 *                  of, and the model as its file has it, at the Saturn's resolution or finer.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "view.h"

namespace satmodel
{
	struct Picture
	{
		int width = 0, height = 0;
		std::vector<uint8_t> rgba;               // rows from the top
		std::vector<int> face;                   // the one a dot is of, -1 the back
	};

	// The back's colour, a channel in 5 bits as the VDP2's back screen has it.
	struct Back
	{
		int r = 5, g = 7, b = 11;
	};

	// The VDP1 of chevoz, the emulator that judges the SDK, drawing a command list as a frame's: the walk of the table, the
	// lines of each quad, its dots drawn twice, the characters, the lookup tables and the Gouraud shading are its own.
	class Vdp1
	{
	public:
		Vdp1();
		~Vdp1();
		// Draws a frame of the mesh. The characters go to 10000H of VDP1 VRAM, Janus's default texture partition, or after the
		// list when it is longer. error says why when it can't: more than VDP1 VRAM holds.
		bool draw(const ModelRun& run, int frame, const View& view, const Back& back, Picture& picture, std::string& error);

		// Of the last frame drawn.
		const List& list() const { return this->_list; }
		long dots() const { return this->_dots; }        // the dots written, the ones drawn over included

	private:
		struct Chip;
		std::unique_ptr<Chip> _chip;
		List _list;
		long _dots = 0;
	};

	// The model as its file has it, each frame's triangles in the same view with a depth buffer and the pictures in their own
	// colours, finer times as many dots each way. face is of the file's.
	void drawOriginal(const ModelRun& run, const MeshDoc& doc, int frame, const View& view, const Back& back, int finer,
		Picture& picture);

	// Where a frame's vertices are in the view: dots from the picture's corner, and away in the camera's units. One before the
	// near plane isn't seen.
	struct Place
	{
		double x = 0.0, y = 0.0, away = 0.0;
		bool seen = false;
	};
	std::vector<Place> placesOf(const MeshDoc& doc, int frame, const View& view);
	// The model's directions a dot of the picture is, at a distance: what a vertex there moves by when it is dragged a dot
	// to the right, and one down.
	void dragOf(const View& view, double away, double* right, double* down);

	// picture, each dot a square of times by times.
	Picture enlarged(const Picture& picture, int times);

	bool writePicture(const std::string& path, const Picture& picture);
}

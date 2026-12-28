/**
 *    Name:         edit.h
 *    Description:  What the model editor changes (#1049): each action is a function that decides something of the document, as
 *                  the lines its file gets, and the same action in words for the command line. The window only calls them.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: a face's rectangle of a picture, #1083)
 *    Author:       Sebastian Toyos
 *
 *    Faces and points are numbers of the decided model (ModelRun::decided), as satmodel --parts lists them. Each function
 *    gives false with the reason when it can't be done, and then nothing has changed; one that is done is one step to undo.
 */
#pragma once

#include <string>
#include <vector>

#include "document.h"

namespace satmodel
{
	using Numbers = std::vector<int>;

	bool facesJoin(Document& document, const Numbers& two, std::string& error);
	bool facesFlip(Document& document, const Numbers& two, std::string& error);
	// A quad into two triangles, and a triangle no longer paired by the converter.
	bool facesApart(Document& document, const Numbers& faces, std::string& error);
	bool facesKeep(Document& document, const Numbers& faces, std::string& error);
	bool facesTurn(Document& document, const Numbers& faces, std::string& error);
	bool facesDelete(Document& document, const Numbers& faces, std::string& error);
	bool facesColor(Document& document, const Numbers& faces, const int* rgb, std::string& error);
	// Each face by its own: neighbours come apart.
	bool facesExtrude(Document& document, const Numbers& faces, const double* by, std::string& error);
	bool facesWarp(Document& document, const Numbers& faces, double dots, std::string& error);
	// The quad drawn with a rectangle of a material's picture: x, y, width and height in dots, from the face's corner first
	// at its upper left, or upper right when mirrored. material, its name, or nullptr for the face's own.
	bool facesPicture(Document& document, int face, const std::string* material, const double* rectangle, int first, bool mirrored,
		std::string& error);

	bool pointsMove(Document& document, const Numbers& points, const double* by, std::string& error);
	bool pointsWeld(Document& document, const Numbers& points, std::string& error);
	bool pointAdd(Document& document, const double* at, std::string& error);
	// A face of three or four points, in their order: of a material, by its name, or a colour, or neither.
	bool pointsFace(Document& document, const Numbers& points, const std::string* material, const int* rgb, std::string& error);

	bool materialColor(Document& document, const std::string& name, const int* rgb, std::string& error);
	bool materialAs(Document& document, const std::string& name, const std::string& other, std::string& error);

	bool weldNear(Document& document, double distance, std::string& error);
	bool mirror(Document& document, int axis, double at, std::string& error);
	bool warp(Document& document, double dots, std::string& error);

	// The decisions the model has no place for any more, out of the file.
	bool forgetUnfit(Document& document, std::string& error);

	// How far a face goes out along its normal, in the first frame: what facesExtrude's by is for a distance.
	void outward(const Document& document, int face, double distance, double* by);

	// An action in words, as satmodel --do takes them (EDIT_WORDS), with "undo", "redo" and "save".
	bool editDo(Document& document, const std::string& words, std::string& error);
	extern const char* const EDIT_WORDS;
}

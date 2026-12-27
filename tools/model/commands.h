/**
 *    Name:         commands.h
 *    Description:  satmodel's command line (#1049): what it does with a model without a window.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "document.h"

namespace satmodel
{
	struct Arguments
	{
		std::string model;
		std::vector<std::string> options;        // satasset mesh's, after the model
		std::string draw, original, shot;        // pictures to write
		std::vector<int> frames;                 // of which frames; the first alone when none is named
		int times = 1;                           // --enlarge
		bool list = false, parts = false;
		std::vector<std::string> inputs;         // --input's, for --shot
		std::vector<std::string> actions;        // --do's, in their order
		std::vector<std::string> exported;       // --export's three
		std::string costs;
		bool viewed = false;                     // the view was given: in place of the one that shows the whole model
		View view;
		Back back;
		std::vector<std::string> shown;          // --show's marks and --select's faces, of the window
		std::vector<int> picked, points;         // --points: of the decided model
		bool shows(const std::string& mark) const { return std::find(this->shown.begin(), this->shown.end(), mark) != this->shown.end(); }
		// Whether the window is what was asked for: nothing else was.
		bool window() const
		{
			return this->draw.empty() && this->original.empty() && this->shot.empty() && !this->list && !this->parts && this->exported.empty() && this->costs.empty()
				&& this->actions.empty();
		}
	};

	// Reads them; false with the reason in error.
	bool argumentsRead(int argc, char** argv, Arguments& out, std::string& error);
	extern const char* const USAGE;

	// --do's actions on the document, before what is drawn or written of it. False with the reason at the first that can't be.
	bool actionsRun(const Arguments& arguments, Document& document, std::string& error);

	// Does all that needs no window. The program's exit code.
	int commandsRun(const Arguments& arguments, Document& document);

	// path with the frame's number before its extension when more than one is asked for.
	std::string framePath(const Arguments& arguments, const std::string& path, int frame);
}

/**
 *    Name:         window.h
 *    Description:  The model editor's window (#1049): a thin layer over the document, which does the work.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include "commands.h"

namespace satmodel
{
	// Opens the window with the document, or with none, until it is closed. The program's exit code.
	int windowRun(const Arguments& arguments, Document& document);
	// Draws the window to --shot's file, once a frame asked for, with no display.
	int windowShot(const Arguments& arguments, Document& document);
}

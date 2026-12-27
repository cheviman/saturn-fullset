/**
 *    Name:         main.cpp
 *    Description:  satmodel, the model editor (#1049): a model beside what the Saturn draws of it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cstdio>

#include "commands.h"
#include "edit.h"
#include "window.h"

int main(int argc, char** argv)
{
	satmodel::Arguments arguments;
	std::string error;
	if(!satmodel::argumentsRead(argc, argv, arguments, error))
	{
		std::fprintf(stderr, "satmodel: %s\n%s%s", error.c_str(), satmodel::USAGE, satmodel::EDIT_WORDS);
		return 2;
	}
	satmodel::Document document;
	const bool window = arguments.window();
	if(!arguments.model.empty())
	{
		const bool open = document.open(arguments.model, arguments.options);
		if(!open && !window)
		{
			std::fputs(document.messages().c_str(), stderr);
			return 1;
		}
		const bool done = satmodel::actionsRun(arguments, document, error);
		std::fputs(document.messages().c_str(), document.converted() ? stdout : stderr);
		if(!done)
		{
			std::fflush(stdout);
			std::fprintf(stderr, "satmodel: %s\n", error.c_str());
			return 1;
		}
	}
	if(window) return satmodel::windowRun(arguments, document);
	const int code = satmodel::commandsRun(arguments, document);
	return code == 0 && !arguments.shot.empty() ? satmodel::windowShot(arguments, document) : code;
}

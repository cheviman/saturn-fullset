/**
 *    Name:         main.cpp
 *    Description:  satmodel, the model editor (#1049): a model beside what the Saturn draws of it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cstdio>

#include "commands.h"
#include "window.h"

int main(int argc, char** argv)
{
	satmodel::Arguments arguments;
	std::string error;
	if(!satmodel::argumentsRead(argc, argv, arguments, error))
	{
		std::fprintf(stderr, "satmodel: %s\n%s", error.c_str(), satmodel::USAGE);
		return 2;
	}
	satmodel::Document document;
	const bool window = arguments.window();
	if(!arguments.model.empty())
	{
		const bool open = document.open(arguments.model, arguments.options);
		std::fputs(document.messages().c_str(), document.converted() ? stdout : stderr);
		if(!open && !window) return 1;
	}
	if(window) return satmodel::windowRun(arguments, document);
	const int code = satmodel::commandsRun(arguments, document);
	return code == 0 && !arguments.shot.empty() ? satmodel::windowShot(arguments, document) : code;
}

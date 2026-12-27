/**
 *    Name:         capture.h
 *    Description:  What satasset's conversion prints while it runs, taken as text (#1049): its messages say why a model can't
 *                  be converted and what was made of it, and a window has nowhere else to get them from.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <cstdio>
#include <string>

namespace satmodel
{
	// From its construction to text(), the program's standard output and error go to a temporary file.
	class Capture
	{
	public:
		Capture();
		~Capture();
		Capture(const Capture&) = delete;
		Capture& operator=(const Capture&) = delete;
		std::string text();

	private:
		void restore();
		std::FILE* _file = nullptr;
		int _out = -1, _err = -1;
	};
}

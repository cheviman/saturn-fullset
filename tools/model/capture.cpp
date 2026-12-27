/**
 *    Name:         capture.cpp
 *    Description:  The standard output and error into a string (#1049).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "capture.h"

#ifdef _WIN32
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define close _close
#define fileno _fileno
#else
#include <unistd.h>
#endif

namespace satmodel
{
	Capture::Capture() : _file(std::tmpfile()), _errorFile(std::tmpfile())
	{
		std::fflush(stdout);
		std::fflush(stderr);
		// With no temporary file, or no output to put back, the messages go where they went.
		if(!this->_file || !this->_errorFile) return;
		this->_out = dup(fileno(stdout));
		this->_err = dup(fileno(stderr));
		if(this->_out >= 0) dup2(fileno(this->_file), fileno(stdout));
		if(this->_err >= 0) dup2(fileno(this->_errorFile), fileno(stderr));
	}

	Capture::~Capture()
	{
		this->restore();
		if(this->_file) std::fclose(this->_file);
		if(this->_errorFile) std::fclose(this->_errorFile);
	}

	void Capture::restore()
	{
		std::fflush(stdout);
		std::fflush(stderr);
		if(this->_out >= 0)
		{
			dup2(this->_out, fileno(stdout));
			close(this->_out);
		}
		if(this->_err >= 0)
		{
			dup2(this->_err, fileno(stderr));
			close(this->_err);
		}
		this->_out = this->_err = -1;
	}

	std::string Capture::text()
	{
		this->restore();
		const auto all = [](std::FILE* file)
		{
			std::string text;
			if(!file) return text;
			std::rewind(file);
			char part[4096];
			for(size_t n; (n = std::fread(part, 1, sizeof(part), file)) > 0;) text.append(part, n);
			return text;
		};
		this->_errors = all(this->_errorFile);
		return this->_errors + all(this->_file);
	}
}

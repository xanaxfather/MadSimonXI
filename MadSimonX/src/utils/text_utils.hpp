#pragma once

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace U::Text
{
	// Longer ones are cut off.
	inline std::string FormatList(const char *format, va_list args)
	{
		char text[1024] = "";
		vsnprintf(text, sizeof(text), format, args);
		return text;
	}

	inline std::string Format(const char *format, ...)
	{
		va_list args;
		va_start(args, format);
		auto text = FormatList(format, args);
		va_end(args);
		return text;
	}

	inline std::string Lower(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
		return text;
	}
}

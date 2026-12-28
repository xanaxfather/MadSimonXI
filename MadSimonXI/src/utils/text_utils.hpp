#pragma once

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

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

	// The words of a line, those in quotes can have spaces in them.
	inline std::vector<std::string> Split(const std::string &line)
	{
		std::vector<std::string> words;

		for (size_t i = 0; i < line.size();)
		{
			if (isspace(static_cast<unsigned char>(line[i])))
			{
				i++;
				continue;
			}

			if (!line.compare(i, 2, "//"))
				break;

			const bool is_quoted = line[i] == '"';
			const size_t start = i + is_quoted;
			const size_t end = (std::min)(is_quoted ? line.find('"', start) : line.find_first_of(" \t\r", start), line.size());

			words.push_back(line.substr(start, end - start));
			i = end + is_quoted;
		}

		return words;
	}
}

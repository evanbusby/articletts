#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace narrate::text {

// ASCII-only character classes (locale independent, safe on UTF-8 bytes).
bool isSpace(char c);
bool isDigit(char c);
bool isUpper(char c);
bool isLower(char c);
bool isAlpha(char c);
bool isAlnum(char c);
char toLowerChar(char c);

std::string trim(std::string_view s);
std::string collapseWhitespace(std::string_view s);
std::string toLower(std::string_view s);
bool startsWithAt(std::string_view s, std::size_t pos, std::string_view prefix);
std::string replaceAll(std::string s, std::string_view from, std::string_view to);
bool hasAlnum(std::string_view s);

// Largest index <= pos that does not fall inside a UTF-8 continuation sequence.
std::size_t utf8Boundary(std::string_view s, std::size_t pos);

// "mm:ss" or "h:mm:ss".
std::string formatDuration(double seconds);

}  // namespace narrate::text

#pragma once

#include <string>
#include <string_view>

namespace narrate {

// 1234 -> "one thousand two hundred thirty-four". Values >= 10^15 are read digit by digit.
std::string cardinalWords(unsigned long long n);

// 21 -> "twenty-first".
std::string ordinalWords(unsigned long long n);

// "305" -> "three zero five".
std::string digitWords(std::string_view digits);

// Reads a calendar year: 1984 -> "nineteen eighty-four", 2005 -> "two thousand five",
// 2024 -> "twenty twenty-four", 1905 -> "nineteen oh five", 1900 -> "nineteen hundred".
std::string yearWords(int year);

// 1990 -> "nineteen nineties".
std::string decadeWords(int year);

}  // namespace narrate

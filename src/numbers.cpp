#include "numbers.hpp"

#include <array>
#include <utility>

namespace narrate {
namespace {

constexpr std::array<const char*, 20> kUnits{
    "zero",     "one",     "two",     "three",     "four",     "five",    "six",
    "seven",    "eight",   "nine",    "ten",       "eleven",   "twelve",  "thirteen",
    "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};

constexpr std::array<const char*, 10> kTens{"",      "",      "twenty",  "thirty", "forty",
                                            "fifty", "sixty", "seventy", "eighty", "ninety"};

struct Scale {
  unsigned long long value;
  const char* name;
};

constexpr std::array<Scale, 4> kScales{{{1000000000000ULL, "trillion"},
                                        {1000000000ULL, "billion"},
                                        {1000000ULL, "million"},
                                        {1000ULL, "thousand"}}};

constexpr unsigned long long kMaxSpoken = 1000000000000000ULL;  // 10^15

std::string twoDigits(unsigned n) {
  if (n < 20) return kUnits[n];
  std::string out = kTens[n / 10];
  if (n % 10 != 0) {
    out += '-';
    out += kUnits[n % 10];
  }
  return out;
}

// 1..999
std::string belowThousand(unsigned n) {
  std::string out;
  if (n >= 100) {
    out = kUnits[n / 100];
    out += " hundred";
    n %= 100;
    if (n != 0) out += ' ';
  }
  if (n != 0) out += twoDigits(n);
  return out;
}

}  // namespace

std::string cardinalWords(unsigned long long n) {
  if (n == 0) return "zero";
  if (n >= kMaxSpoken) return digitWords(std::to_string(n));
  std::string out;
  for (const Scale& scale : kScales) {
    if (n < scale.value) continue;
    const auto quotient = static_cast<unsigned>(n / scale.value);
    n %= scale.value;
    if (!out.empty()) out += ' ';
    out += belowThousand(quotient);
    out += ' ';
    out += scale.name;
  }
  if (n != 0) {
    if (!out.empty()) out += ' ';
    out += belowThousand(static_cast<unsigned>(n));
  }
  return out;
}

std::string ordinalWords(unsigned long long n) {
  const std::string words = cardinalWords(n);
  const std::size_t split = words.find_last_of(" -");
  const std::string head = split == std::string::npos ? "" : words.substr(0, split + 1);
  std::string last = split == std::string::npos ? words : words.substr(split + 1);

  static const std::array<std::pair<const char*, const char*>, 7> kIrregular{
      {{"one", "first"},
       {"two", "second"},
       {"three", "third"},
       {"five", "fifth"},
       {"eight", "eighth"},
       {"nine", "ninth"},
       {"twelve", "twelfth"}}};
  for (const auto& entry : kIrregular) {
    if (last == entry.first) return head + entry.second;
  }
  if (!last.empty() && last.back() == 'y') {
    last.pop_back();
    return head + last + "ieth";
  }
  return head + last + "th";
}

std::string digitWords(std::string_view digits) {
  std::string out;
  for (const char c : digits) {
    if (c < '0' || c > '9') continue;
    if (!out.empty()) out += ' ';
    out += kUnits[static_cast<unsigned>(c - '0')];
  }
  return out;
}

std::string yearWords(int year) {
  if (year < 1100 || year > 2099) return cardinalWords(year < 0 ? 0 : static_cast<unsigned>(year));
  if (year == 2000) return "two thousand";
  if (year > 2000 && year < 2010) return std::string("two thousand ") + kUnits[year - 2000];
  const unsigned high = static_cast<unsigned>(year) / 100;
  const unsigned low = static_cast<unsigned>(year) % 100;
  if (low == 0) return twoDigits(high) + " hundred";
  if (low < 10) return twoDigits(high) + " oh " + kUnits[low];
  return twoDigits(high) + " " + twoDigits(low);
}

std::string decadeWords(int year) {
  std::string words = yearWords(year);
  if (!words.empty() && words.back() == 'y') {
    words.pop_back();
    words += "ies";
  } else {
    words += 's';
  }
  return words;
}

}  // namespace narrate

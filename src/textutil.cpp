#include "textutil.hpp"

#include <cmath>
#include <cstdio>

namespace narrate::text {

bool isSpace(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}
bool isDigit(char c) {
  return c >= '0' && c <= '9';
}
bool isUpper(char c) {
  return c >= 'A' && c <= 'Z';
}
bool isLower(char c) {
  return c >= 'a' && c <= 'z';
}
bool isAlpha(char c) {
  return isUpper(c) || isLower(c);
}
bool isAlnum(char c) {
  return isAlpha(c) || isDigit(c);
}
char toLowerChar(char c) {
  return isUpper(c) ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string trim(std::string_view s) {
  std::size_t begin = 0;
  std::size_t end = s.size();
  while (begin < end && isSpace(s[begin])) ++begin;
  while (end > begin && isSpace(s[end - 1])) --end;
  return std::string(s.substr(begin, end - begin));
}

std::string collapseWhitespace(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  bool pendingSpace = false;
  for (const char c : s) {
    if (isSpace(c)) {
      pendingSpace = !out.empty();
    } else {
      if (pendingSpace) {
        out.push_back(' ');
        pendingSpace = false;
      }
      out.push_back(c);
    }
  }
  return out;
}

std::string toLower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = toLowerChar(c);
  return out;
}

bool startsWithAt(std::string_view s, std::size_t pos, std::string_view prefix) {
  return pos <= s.size() && s.size() - pos >= prefix.size() &&
         s.compare(pos, prefix.size(), prefix) == 0;
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
  if (from.empty()) return s;
  std::size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

bool hasAlnum(std::string_view s) {
  for (const char c : s) {
    if (isAlnum(c) || (static_cast<unsigned char>(c) >= 0x80)) return true;
  }
  return false;
}

std::size_t utf8Boundary(std::string_view s, std::size_t pos) {
  if (pos >= s.size()) return s.size();
  while (pos > 0 && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80) --pos;
  return pos;
}

std::string formatDuration(double seconds) {
  const long total = std::lround(seconds < 0 ? 0 : seconds);
  const long h = total / 3600;
  const long m = (total % 3600) / 60;
  const long s = total % 60;
  char buf[32];
  if (h > 0) {
    std::snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", h, m, s);
  } else {
    std::snprintf(buf, sizeof buf, "%02ld:%02ld", m, s);
  }
  return buf;
}

}  // namespace narrate::text

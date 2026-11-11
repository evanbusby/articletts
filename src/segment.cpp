#include "segment.hpp"

#include <algorithm>
#include <array>
#include <unordered_set>

#include "textutil.hpp"

namespace narrate {
namespace {

using text::isAlnum;
using text::isDigit;
using text::isLower;
using text::isSpace;
using text::isUpper;
using text::toLower;
using text::trim;

constexpr std::size_t kMinChunkLimit = 8;

bool isTerminator(char c) {
  return c == '.' || c == '!' || c == '?';
}

// Length of a closing quote/bracket at `i` (0 if none).
std::size_t closerLength(std::string_view s, std::size_t i) {
  const char c = s[i];
  if (c == '"' || c == '\'' || c == ')' || c == ']') return 1;
  if (text::startsWithAt(s, i, "\xE2\x80\x9D") || text::startsWithAt(s, i, "\xE2\x80\x99"))
    return 3;
  return 0;
}

// Abbreviations after which a period never ends a sentence.
bool isNonTerminalAbbreviation(const std::string& word) {
  static const std::unordered_set<std::string> kWords{
      "dr",  "mr",  "mrs", "ms",  "prof", "sr",     "jr",   "st",  "vs", "v",
      "cf",  "ca",  "al",  "viz", "gen",  "col",    "capt", "sgt", "lt", "gov",
      "sen", "rep", "rev", "hon", "mt",   "approx", "e.g",  "i.e"};
  return kWords.count(word) > 0;
}

// Abbreviations that only continue the sentence when a number follows ("No. 5", "Jan. 3").
bool isDigitLeadAbbreviation(const std::string& word) {
  static const std::unordered_set<std::string> kWords{"no",  "nos", "fig",  "vol", "pp",  "p",
                                                      "jan", "feb", "mar",  "apr", "jun", "jul",
                                                      "aug", "sep", "sept", "oct", "nov", "dec"};
  return kWords.count(word) > 0;
}

// The alphabetic/dotted token that ends just before position `dot`.
std::string wordBefore(std::string_view s, std::size_t dot) {
  std::size_t start = dot;
  while (start > 0 && (isAlnum(s[start - 1]) || s[start - 1] == '.')) --start;
  return std::string(s.substr(start, dot - start));
}

bool isBoundary(std::string_view s, std::size_t terminatorStart, std::size_t runEnd,
                std::size_t nextStart) {
  const char next = s[nextStart];
  if (isLower(next)) return false;

  const bool singleDot = s[terminatorStart] == '.' && runEnd - terminatorStart == 1;
  if (!singleDot) return true;

  const std::string word = wordBefore(s, terminatorStart);
  if (word.empty()) return true;
  if (word.size() == 1 && isUpper(word[0])) return false;  // initials: "J. K. Rowling"

  const std::string lower = toLower(word);
  if (lower.find('.') != std::string::npos) {  // dotted acronyms: "U.S.", "e.g.", "a.m."
    return lower == "a.m" || lower == "p.m";
  }
  if (isNonTerminalAbbreviation(lower)) return false;
  if (isDigitLeadAbbreviation(lower) && isDigit(next)) return false;
  return true;
}

std::vector<std::string> splitClauses(const std::string& s) {
  std::vector<std::string> clauses;
  std::size_t start = 0;
  for (std::size_t i = 0; i + 1 < s.size(); ++i) {
    if ((s[i] == ',' || s[i] == ';' || s[i] == ':') && s[i + 1] == ' ') {
      clauses.push_back(trim(s.substr(start, i + 1 - start)));
      start = i + 2;
    }
  }
  clauses.push_back(trim(s.substr(start)));
  clauses.erase(std::remove_if(clauses.begin(), clauses.end(),
                               [](const std::string& c) { return c.empty(); }),
                clauses.end());
  return clauses;
}

// Splits `s` into pieces of at most `maxChars` bytes: words are kept whole where possible; a word
// longer than the limit is cut at UTF-8 boundaries.
std::vector<std::string> breakByWords(const std::string& s, std::size_t maxChars) {
  std::vector<std::string> pieces;
  std::string current;
  const auto flush = [&]() {
    if (!current.empty()) pieces.push_back(std::move(current));
    current.clear();
  };

  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && isSpace(s[i])) ++i;
    const std::size_t wordStart = i;
    while (i < s.size() && !isSpace(s[i])) ++i;
    const std::string word = s.substr(wordStart, i - wordStart);
    if (word.empty()) break;

    if (word.size() > maxChars) {
      flush();
      std::size_t pos = 0;
      while (pos < word.size()) {
        std::size_t cut = text::utf8Boundary(word, std::min(pos + maxChars, word.size()));
        if (cut <= pos) {
          cut = std::min(pos + maxChars, word.size());
          while (cut < word.size() && (static_cast<unsigned char>(word[cut]) & 0xC0) == 0x80) ++cut;
        }
        pieces.push_back(word.substr(pos, cut - pos));
        pos = cut;
      }
      continue;
    }
    if (current.empty()) {
      current = word;
    } else if (current.size() + 1 + word.size() <= maxChars) {
      current += ' ';
      current += word;
    } else {
      flush();
      current = word;
    }
  }
  flush();
  return pieces;
}

std::vector<std::string> packUnits(const std::vector<std::string>& units, std::size_t maxChars) {
  std::vector<std::string> out;
  std::string current;
  for (const std::string& unit : units) {
    if (current.empty()) {
      current = unit;
    } else if (current.size() + 1 + unit.size() <= maxChars) {
      current += ' ';
      current += unit;
    } else {
      out.push_back(std::move(current));
      current = unit;
    }
  }
  if (!current.empty()) out.push_back(std::move(current));
  return out;
}

}  // namespace

std::vector<std::string> splitSentences(std::string_view s) {
  std::vector<std::string> sentences;
  const std::size_t n = s.size();
  std::size_t start = 0;

  for (std::size_t i = 0; i < n; ++i) {
    if (!isTerminator(s[i])) continue;
    std::size_t j = i + 1;
    while (j < n && isTerminator(s[j])) ++j;
    const std::size_t runEnd = j;
    while (j < n && closerLength(s, j) > 0) j += closerLength(s, j);

    if (j >= n) break;
    if (!isSpace(s[j])) {
      i = j - 1;
      continue;
    }
    std::size_t next = j;
    while (next < n && isSpace(s[next])) ++next;
    if (next >= n) break;

    if (isBoundary(s, i, runEnd, next)) {
      std::string sentence = trim(s.substr(start, j - start));
      if (!sentence.empty()) sentences.push_back(std::move(sentence));
      start = next;
    }
    i = j - 1;
  }

  std::string tail = trim(s.substr(start));
  if (!tail.empty()) sentences.push_back(std::move(tail));
  return sentences;
}

std::vector<std::string> splitLongSentence(const std::string& sentence, std::size_t maxChars) {
  maxChars = std::max(maxChars, kMinChunkLimit);
  std::vector<std::string> units;
  for (std::string& clause : splitClauses(sentence)) {
    if (clause.size() <= maxChars) {
      units.push_back(std::move(clause));
    } else {
      for (std::string& piece : breakByWords(clause, maxChars)) units.push_back(std::move(piece));
    }
  }
  return packUnits(units, maxChars);
}

std::vector<std::string> packSentences(const std::vector<std::string>& sentences,
                                       std::size_t maxChars) {
  maxChars = std::max(maxChars, kMinChunkLimit);
  std::vector<std::string> chunks;
  std::string current;
  const auto flush = [&]() {
    if (!current.empty()) chunks.push_back(std::move(current));
    current.clear();
  };

  for (const std::string& sentence : sentences) {
    if (sentence.empty()) continue;
    if (sentence.size() > maxChars) {
      flush();
      for (std::string& piece : splitLongSentence(sentence, maxChars)) {
        chunks.push_back(std::move(piece));
      }
      continue;
    }
    if (current.empty()) {
      current = sentence;
    } else if (current.size() + 1 + sentence.size() <= maxChars) {
      current += ' ';
      current += sentence;
    } else {
      flush();
      current = sentence;
    }
  }
  flush();
  return chunks;
}

}  // namespace narrate

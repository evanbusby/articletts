#include "normalize.hpp"

#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "numbers.hpp"
#include "textutil.hpp"

namespace narrate {
namespace {

using text::collapseWhitespace;
using text::isAlnum;
using text::isAlpha;
using text::isDigit;
using text::isSpace;
using text::isUpper;
using text::replaceAll;
using text::startsWithAt;
using text::toLower;
using text::trim;

// Note on literals: UTF-8 bytes are written as \x escapes. A hex escape swallows every following
// hex digit, so literals are split ("\xB0" "C") wherever a hex-looking character follows.

struct Replacement {
  std::string_view from;
  std::string_view to;
};

// ---- Tables ---------------------------------------------------------------------------------

constexpr std::array<Replacement, 20> kUnicodeRules{{
    {"\xE2\x80\x9C", "\""},   // left double quote
    {"\xE2\x80\x9D", "\""},   // right double quote
    {"\xE2\x80\x9E", "\""},   // low double quote
    {"\xC2\xAB", "\""},       // «
    {"\xC2\xBB", "\""},       // »
    {"\xE2\x80\x98", "'"},    // left single quote
    {"\xE2\x80\x99", "'"},    // right single quote / apostrophe
    {"\xE2\x80\x9A", "'"},    // low single quote
    {"\xE2\x80\xA6", "..."},  // ellipsis
    {"\xC2\xA0", " "},        // no-break space
    {"\xE2\x80\x82", " "},    // en space
    {"\xE2\x80\x83", " "},    // em space
    {"\xE2\x80\x89", " "},    // thin space
    {"\xE2\x80\x8B", ""},     // zero-width space
    {"\xE2\x80\x8C", ""},     // zero-width non-joiner
    {"\xE2\x80\x8D", ""},     // zero-width joiner
    {"\xEF\xBB\xBF", ""},     // byte-order mark
    {"\xC2\xAD", ""},         // soft hyphen
    {"\xE2\x80\xA2", ""},     // bullet
    {"\xE2\x88\x92", "-"},    // minus sign
}};

constexpr std::array<Replacement, 13> kSymbolRules{{
    {" & ", " and "},
    {"\xC2\xB0"
     "C",
     " degrees Celsius"},
    {"\xC2\xB0"
     "F",
     " degrees Fahrenheit"},
    {"\xC2\xB0", " degrees"},
    {"\xC3\x97", " times "},         // ×
    {"\xE2\x89\x88", " about "},     // ≈
    {"\xE2\x89\xA4", " at most "},   // ≤
    {"\xE2\x89\xA5", " at least "},  // ≥
    {"\xC2\xA7", "section "},        // §
    {"\xC2\xA9", ""},                // ©
    {"\xE2\x84\xA2", ""},            // ™
    {"\xC2\xAE", ""},                // ®
    {"\xE2\x86\x92", " to "},        // →
}};

enum class AbbrevContext {
  Always,              // never ends a sentence ("Dr.", "e.g.")
  KeepSentencePeriod,  // may end a sentence ("etc.", "Inc."): keep "." before a new sentence
  BeforeDigit,         // only an abbreviation when a number follows ("No. 5", "Fig. 2")
};

struct Abbreviation {
  std::string_view pattern;
  std::string_view spoken;
  AbbrevContext context;
};

// Longer patterns must precede their prefixes ("p.m." before "p.").
constexpr std::array<Abbreviation, 50> kAbbreviations{{
    {"Dr.", "Doctor", AbbrevContext::Always},
    {"Mr.", "Mister", AbbrevContext::Always},
    {"Mrs.", "Missus", AbbrevContext::Always},
    {"Ms.", "Miz", AbbrevContext::Always},
    {"Prof.", "Professor", AbbrevContext::Always},
    {"Sr.", "Senior", AbbrevContext::Always},
    {"Jr.", "Junior", AbbrevContext::Always},
    {"Gen.", "General", AbbrevContext::Always},
    {"Col.", "Colonel", AbbrevContext::Always},
    {"Capt.", "Captain", AbbrevContext::Always},
    {"Sgt.", "Sergeant", AbbrevContext::Always},
    {"Lt.", "Lieutenant", AbbrevContext::Always},
    {"Gov.", "Governor", AbbrevContext::Always},
    {"Sen.", "Senator", AbbrevContext::Always},
    {"Rep.", "Representative", AbbrevContext::Always},
    {"Rev.", "Reverend", AbbrevContext::Always},
    {"Hon.", "Honorable", AbbrevContext::Always},
    {"Mt.", "Mount", AbbrevContext::Always},
    {"vs.", "versus", AbbrevContext::Always},
    {"e.g.", "for example", AbbrevContext::Always},
    {"i.e.", "that is", AbbrevContext::Always},
    {"cf.", "compare", AbbrevContext::Always},
    {"viz.", "namely", AbbrevContext::Always},
    {"approx.", "approximately", AbbrevContext::Always},
    {"ca.", "circa", AbbrevContext::Always},
    {"et al.", "and others", AbbrevContext::KeepSentencePeriod},
    {"etc.", "et cetera", AbbrevContext::KeepSentencePeriod},
    {"Inc.", "Incorporated", AbbrevContext::KeepSentencePeriod},
    {"Ltd.", "Limited", AbbrevContext::KeepSentencePeriod},
    {"Corp.", "Corporation", AbbrevContext::KeepSentencePeriod},
    {"Co.", "Company", AbbrevContext::KeepSentencePeriod},
    {"a.m.", "A M", AbbrevContext::KeepSentencePeriod},
    {"p.m.", "P M", AbbrevContext::KeepSentencePeriod},
    {"No.", "number", AbbrevContext::BeforeDigit},
    {"Nos.", "numbers", AbbrevContext::BeforeDigit},
    {"Fig.", "Figure", AbbrevContext::BeforeDigit},
    {"fig.", "figure", AbbrevContext::BeforeDigit},
    {"Vol.", "Volume", AbbrevContext::BeforeDigit},
    {"pp.", "pages", AbbrevContext::BeforeDigit},
    {"p.", "page", AbbrevContext::BeforeDigit},
    {"Jan.", "January", AbbrevContext::BeforeDigit},
    {"Feb.", "February", AbbrevContext::BeforeDigit},
    {"Mar.", "March", AbbrevContext::BeforeDigit},
    {"Apr.", "April", AbbrevContext::BeforeDigit},
    {"Aug.", "August", AbbrevContext::BeforeDigit},
    {"Sept.", "September", AbbrevContext::BeforeDigit},
    {"Sep.", "September", AbbrevContext::BeforeDigit},
    {"Oct.", "October", AbbrevContext::BeforeDigit},
    {"Nov.", "November", AbbrevContext::BeforeDigit},
    {"Dec.", "December", AbbrevContext::BeforeDigit},
}};

struct Currency {
  std::string_view symbol;
  std::string_view major1;
  std::string_view majorN;
  std::string_view minor1;
  std::string_view minorN;
};

constexpr std::array<Currency, 3> kCurrencies{{
    {"$", "dollar", "dollars", "cent", "cents"},
    {"\xE2\x82\xAC", "euro", "euros", "cent", "cents"},
    {"\xC2\xA3", "pound", "pounds", "penny", "pence"},
}};

constexpr std::array<std::string_view, 4> kMagnitudes{"thousand", "million", "billion", "trillion"};

// ---- Helpers --------------------------------------------------------------------------------

std::size_t skipSpaces(std::string_view s, std::size_t i) {
  while (i < s.size() && s[i] == ' ') ++i;
  return i;
}

bool isUtf8Dash(std::string_view s, std::size_t i, std::size_t& length) {
  if (s[i] == '-') {
    length = 1;
    return true;
  }
  if (startsWithAt(s, i, "\xE2\x80\x93")) {  // en dash
    length = 3;
    return true;
  }
  return false;
}

// ---- Number scanning ------------------------------------------------------------------------

struct NumberToken {
  std::size_t end = 0;
  std::string integer;  // digits, thousands separators removed
  std::string fraction;
  std::vector<std::string> extraParts;  // "1.2.3": further dotted groups
  bool hasComma = false;
};

NumberToken scanNumber(std::string_view s, std::size_t pos) {
  const std::size_t n = s.size();
  NumberToken tok;
  std::size_t j = pos;
  while (j < n && isDigit(s[j])) ++j;
  tok.integer = std::string(s.substr(pos, j - pos));

  if (tok.integer.size() <= 3) {
    while (j + 3 < n && s[j] == ',' && isDigit(s[j + 1]) && isDigit(s[j + 2]) &&
           isDigit(s[j + 3]) && (j + 4 >= n || !isDigit(s[j + 4]))) {
      tok.integer.append(s.substr(j + 1, 3));
      tok.hasComma = true;
      j += 4;
    }
  }

  if (j + 1 < n && s[j] == '.' && isDigit(s[j + 1])) {
    std::size_t k = j + 1;
    while (k < n && isDigit(s[k])) ++k;
    tok.fraction = std::string(s.substr(j + 1, k - j - 1));
    j = k;
    while (j + 1 < n && s[j] == '.' && isDigit(s[j + 1])) {
      k = j + 1;
      while (k < n && isDigit(s[k])) ++k;
      tok.extraParts.emplace_back(s.substr(j + 1, k - j - 1));
      j = k;
    }
  }
  tok.end = j;
  return tok;
}

std::string integerWords(const std::string& digits) {
  if (digits.size() > 15) return digitWords(digits);
  return cardinalWords(std::strtoull(digits.c_str(), nullptr, 10));
}

std::string numberWords(const NumberToken& tok) {
  std::string out = integerWords(tok.integer);
  if (!tok.fraction.empty()) {
    out += " point ";
    out += digitWords(tok.fraction);
  }
  for (const std::string& part : tok.extraParts) {
    out += " point ";
    out += digitWords(part);
  }
  return out;
}

const Currency* matchCurrency(std::string_view s, std::size_t i) {
  for (const Currency& c : kCurrencies) {
    if (startsWithAt(s, i, c.symbol)) return &c;
  }
  return nullptr;
}

std::string speakCurrency(const Currency& cur, const NumberToken& tok, std::string_view s,
                          std::size_t& end) {
  end = tok.end;
  // "$3.5 million" -> "three point five million dollars"
  const std::size_t wordStart = skipSpaces(s, tok.end);
  std::size_t wordEnd = wordStart;
  while (wordEnd < s.size() && isAlpha(s[wordEnd])) ++wordEnd;
  if (wordEnd > wordStart) {
    const std::string word = toLower(s.substr(wordStart, wordEnd - wordStart));
    for (const std::string_view magnitude : kMagnitudes) {
      if (word == magnitude) {
        end = wordEnd;
        return numberWords(tok) + " " + word + " " + std::string(cur.majorN);
      }
    }
  }

  const bool bigInteger = tok.integer.size() > 15;
  const unsigned long long dollars =
      bigInteger ? 0 : std::strtoull(tok.integer.c_str(), nullptr, 10);
  if (tok.fraction.empty() || bigInteger) {
    if (bigInteger) return digitWords(tok.integer) + " " + std::string(cur.majorN);
    return cardinalWords(dollars) + " " + std::string(dollars == 1 ? cur.major1 : cur.majorN);
  }
  if (tok.fraction.size() <= 2 && tok.extraParts.empty()) {
    std::string cents = tok.fraction;
    if (cents.size() == 1) cents.push_back('0');
    const unsigned long long centValue = std::strtoull(cents.c_str(), nullptr, 10);
    const std::string majorPart =
        cardinalWords(dollars) + " " + std::string(dollars == 1 ? cur.major1 : cur.majorN);
    if (centValue == 0) return majorPart;
    const std::string minorPart =
        cardinalWords(centValue) + " " + std::string(centValue == 1 ? cur.minor1 : cur.minorN);
    return dollars == 0 ? minorPart : majorPart + " and " + minorPart;
  }
  return numberWords(tok) + " " + std::string(cur.majorN);
}

bool matchesIgnoreCase(std::string_view s, std::size_t i, std::string_view word) {
  if (i + word.size() > s.size()) return false;
  for (std::size_t k = 0; k < word.size(); ++k) {
    if (text::toLowerChar(s[i + k]) != word[k]) return false;
  }
  return true;
}

bool wordEndsAt(std::string_view s, std::size_t i) {
  return i >= s.size() || !isAlnum(s[i]);
}

// Attempts "3:30", "12:05", "3:00" (+ optional am/pm). Returns spoken text and new end.
std::optional<std::string> speakTime(std::string_view s, const NumberToken& tok, std::size_t& end) {
  const std::size_t e = tok.end;
  if (tok.integer.size() > 2 || tok.hasComma || !tok.fraction.empty()) return std::nullopt;
  if (e + 2 >= s.size() || s[e] != ':' || !isDigit(s[e + 1]) || !isDigit(s[e + 2])) {
    return std::nullopt;
  }
  if (e + 3 < s.size() && (isDigit(s[e + 3]) || s[e + 3] == ':')) return std::nullopt;
  const unsigned hour = static_cast<unsigned>(std::strtoul(tok.integer.c_str(), nullptr, 10));
  const unsigned minute = static_cast<unsigned>((s[e + 1] - '0') * 10 + (s[e + 2] - '0'));
  if (hour > 24 || minute > 59) return std::nullopt;

  end = e + 3;
  std::string meridiem;
  if ((matchesIgnoreCase(s, end, "am") || matchesIgnoreCase(s, end, "pm")) &&
      wordEndsAt(s, end + 2)) {
    meridiem = matchesIgnoreCase(s, end, "am") ? " A M" : " P M";
    end += 2;
  }
  std::string out = cardinalWords(hour);
  if (minute == 0) {
    if (meridiem.empty()) out += " o'clock";
  } else if (minute < 10) {
    out += " oh " + cardinalWords(minute);
  } else {
    out += " " + cardinalWords(minute);
  }
  return out + meridiem;
}

}  // namespace

// ---- Passes ---------------------------------------------------------------------------------

std::string simplifyUnicode(std::string_view input) {
  std::string out(input);
  for (const Replacement& rule : kUnicodeRules)
    out = replaceAll(std::move(out), rule.from, rule.to);
  return out;
}

std::string rewriteRangeDashes(std::string_view s) {
  std::string out;
  const std::size_t n = s.size();
  for (std::size_t i = 0; i < n;) {
    std::size_t dashLen = 0;
    if (i > 0 && i + 1 < n && isDigit(s[i - 1]) && isUtf8Dash(s, i, dashLen) && i + dashLen < n &&
        isDigit(s[i + dashLen])) {
      std::size_t leftStart = i;
      while (leftStart > 0 && isDigit(s[leftStart - 1])) --leftStart;
      const std::size_t leftLen = i - leftStart;
      std::size_t rightEnd = i + dashLen;
      while (rightEnd < n && isDigit(s[rightEnd])) ++rightEnd;
      const std::size_t rightLen = rightEnd - (i + dashLen);

      const bool chainBefore =
          leftStart >= 2 && s[leftStart - 1] == '-' && isDigit(s[leftStart - 2]);
      std::size_t afterLen = 0;
      const bool chainAfter = rightEnd + 1 < n && isUtf8Dash(s, rightEnd, afterLen) &&
                              rightEnd + afterLen < n && isDigit(s[rightEnd + afterLen]);
      const bool alphaBefore = leftStart > 0 && isAlpha(s[leftStart - 1]);
      const bool phoneLike = leftLen == 3 && (rightLen == 4 || rightLen == 3);
      const bool isoDate = leftLen == 4 && rightLen == 2;
      if (leftLen <= 4 && rightLen <= 4 && !chainBefore && !chainAfter && !alphaBefore &&
          !phoneLike && !isoDate) {
        out += " to ";
        i += dashLen;
        continue;
      }
    }
    out.push_back(s[i]);
    ++i;
  }
  return out;
}

std::string simplifyDashes(std::string_view s) {
  std::string out(s);
  out = replaceAll(std::move(out), " \xE2\x80\x94 ", ", ");  // spaced em dash
  out = replaceAll(std::move(out), "\xE2\x80\x94", ", ");    // em dash
  out = replaceAll(std::move(out), " \xE2\x80\x93 ", ", ");  // spaced en dash
  out = replaceAll(std::move(out), "\xE2\x80\x93", "-");     // remaining en dashes
  out = replaceAll(std::move(out), " -- ", ", ");
  out = replaceAll(std::move(out), "--", ", ");
  return out;
}

namespace {

bool isFootnoteBody(const std::string& body) {
  if (body.empty()) return false;
  bool digitsOnly = true;
  bool anyDigit = false;
  for (const char c : body) {
    if (isDigit(c)) {
      anyDigit = true;
    } else if (c != ',' && c != '-' && c != ' ') {
      digitsOnly = false;
    }
  }
  if (digitsOnly && anyDigit) return true;
  const std::string lower = toLower(trim(body));
  if (lower == "citation needed" || lower == "edit" || lower == "clarification needed" ||
      lower == "dubious") {
    return true;
  }
  if (lower.rfind("note ", 0) == 0) {
    const std::string rest = lower.substr(5);
    return !rest.empty() && rest.find_first_not_of("0123456789") == std::string::npos;
  }
  return false;
}

}  // namespace

std::string stripFootnoteMarkers(std::string_view s) {
  std::string out;
  const std::size_t n = s.size();
  for (std::size_t i = 0; i < n;) {
    if (s[i] == '[') {
      const std::size_t close = s.find(']', i + 1);
      if (close != std::string_view::npos && close - i <= 24 &&
          isFootnoteBody(std::string(s.substr(i + 1, close - i - 1)))) {
        i = close + 1;
        continue;
      }
    }
    out.push_back(s[i]);
    ++i;
  }
  return out;
}

std::string stripUrls(std::string_view s) {
  std::string out;
  const std::size_t n = s.size();
  for (std::size_t i = 0; i < n;) {
    const bool wordStart = i == 0 || isSpace(s[i - 1]) || s[i - 1] == '(' || s[i - 1] == '[' ||
                           s[i - 1] == '<' || s[i - 1] == '"' || s[i - 1] == '\'';
    if (wordStart && (matchesIgnoreCase(s, i, "http://") || matchesIgnoreCase(s, i, "https://") ||
                      matchesIgnoreCase(s, i, "www."))) {
      std::size_t end = i;
      while (end < n && !isSpace(s[end])) ++end;
      while (end > i &&
             std::string_view(".,;:!?)]}\"'>").find(s[end - 1]) != std::string_view::npos) {
        --end;
      }
      i = end;
      continue;
    }
    out.push_back(s[i]);
    ++i;
  }
  return out;
}

std::string expandAbbreviations(std::string_view s) {
  std::string out;
  const std::size_t n = s.size();
  for (std::size_t i = 0; i < n;) {
    bool matched = false;
    const bool wordStart = i == 0 || (!isAlnum(s[i - 1]) && s[i - 1] != '.');
    if (wordStart && isAlpha(s[i])) {
      for (const Abbreviation& abbr : kAbbreviations) {
        if (!startsWithAt(s, i, abbr.pattern)) continue;
        const std::size_t end = i + abbr.pattern.size();
        if (end < n && isAlpha(s[end])) continue;
        const std::size_t next = skipSpaces(s, end);
        if (abbr.context == AbbrevContext::BeforeDigit && !(next < n && isDigit(s[next]))) {
          continue;
        }
        out += abbr.spoken;
        if (abbr.context == AbbrevContext::KeepSentencePeriod && (next >= n || isUpper(s[next]))) {
          out.push_back('.');
        }
        i = end;
        matched = true;
        break;
      }
    }
    if (!matched) {
      out.push_back(s[i]);
      ++i;
    }
  }
  return out;
}

std::string expandSymbols(std::string_view s) {
  std::string out(s);
  for (const Replacement& rule : kSymbolRules) out = replaceAll(std::move(out), rule.from, rule.to);
  return out;
}

std::string speakNumbers(std::string_view s) {
  std::string out;
  const std::size_t n = s.size();
  std::size_t i = 0;
  while (i < n) {
    const char c = s[i];

    if (const Currency* currency = matchCurrency(s, i)) {
      const std::size_t numStart = i + currency->symbol.size();
      if (numStart < n && isDigit(s[numStart])) {
        const NumberToken tok = scanNumber(s, numStart);
        std::size_t end = tok.end;
        out += speakCurrency(*currency, tok, s, end);
        i = end;
        continue;
      }
    }

    if (c == '-' && i + 1 < n && isDigit(s[i + 1]) &&
        (i == 0 || isSpace(s[i - 1]) || s[i - 1] == '(')) {
      out += "minus ";
      ++i;
      continue;
    }

    if (!isDigit(c)) {
      out.push_back(c);
      ++i;
      continue;
    }

    if (i > 0 && isAlpha(s[i - 1])) {  // identifiers such as "H2O" or "mp3" are left alone
      while (i < n && isAlnum(s[i])) out.push_back(s[i++]);
      continue;
    }

    const NumberToken tok = scanNumber(s, i);
    std::size_t end = tok.end;
    std::string spoken;
    const bool plainInteger = tok.fraction.empty() && !tok.hasComma;
    const bool fourDigits = plainInteger && tok.integer.size() == 4;
    const int value = fourDigits ? std::atoi(tok.integer.c_str()) : 0;
    const bool yearLike = fourDigits && value >= 1100 && value <= 2099;

    if (const std::optional<std::string> time = speakTime(s, tok, end)) {
      spoken = *time;
    } else if (end < n && s[end] == '%') {
      spoken = numberWords(tok) + " percent";
      ++end;
    } else if (tok.fraction.empty() && tok.integer.size() <= 15 && end + 1 < n &&
               (matchesIgnoreCase(s, end, "st") || matchesIgnoreCase(s, end, "nd") ||
                matchesIgnoreCase(s, end, "rd") || matchesIgnoreCase(s, end, "th")) &&
               wordEndsAt(s, end + 2)) {
      spoken = ordinalWords(std::strtoull(tok.integer.c_str(), nullptr, 10));
      end += 2;
    } else if (yearLike && end < n && s[end] == 's' && wordEndsAt(s, end + 1)) {
      spoken = decadeWords(value);
      ++end;
    } else if (yearLike) {
      spoken = yearWords(value);
    } else if (tok.fraction.empty() && tok.integer.size() > 1 && tok.integer[0] == '0') {
      spoken = digitWords(tok.integer);
    } else {
      spoken = numberWords(tok);
    }

    out += spoken;
    if (end < n && isAlpha(s[end])) out.push_back(' ');
    i = end;
  }
  return out;
}

std::string tidySpacing(std::string_view s) {
  std::string out = collapseWhitespace(s);
  static const std::array<std::string_view, 6> kPunct{",", ".", ";", ":", "?", "!"};
  bool changed = true;
  while (changed) {
    const std::string before = out;
    for (const std::string_view p : kPunct) {
      out = replaceAll(std::move(out), std::string(" ") + std::string(p), p);
    }
    out = replaceAll(std::move(out), ", ,", ",");
    out = replaceAll(std::move(out), ",,", ",");
    out = replaceAll(std::move(out), "( )", "");
    out = replaceAll(std::move(out), "()", "");
    changed = out != before;
  }
  out = collapseWhitespace(out);
  while (!out.empty() && (out.front() == ',' || out.front() == ' ')) out.erase(out.begin());
  return out;
}

std::string normalizeForSpeech(std::string_view input) {
  std::string s = simplifyUnicode(input);
  s = rewriteRangeDashes(s);
  s = simplifyDashes(s);
  s = stripFootnoteMarkers(s);
  s = stripUrls(s);
  s = expandAbbreviations(s);
  s = expandSymbols(s);
  s = speakNumbers(s);
  return tidySpacing(s);
}

}  // namespace narrate

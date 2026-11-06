#pragma once

#include <string>
#include <string_view>

namespace narrate {

// Rewrites article text so a TTS engine can read it: smart quotes and dashes are simplified,
// URLs and footnote markers dropped, abbreviations expanded, and numbers, years, percentages,
// times and currency turned into words. Output has single spaces and no leading/trailing space.
std::string normalizeForSpeech(std::string_view text);

// The individual passes, exposed for testing.
std::string simplifyUnicode(std::string_view text);
std::string rewriteRangeDashes(std::string_view text);
std::string simplifyDashes(std::string_view text);
std::string stripFootnoteMarkers(std::string_view text);
std::string stripUrls(std::string_view text);
std::string expandAbbreviations(std::string_view text);
std::string expandSymbols(std::string_view text);
std::string speakNumbers(std::string_view text);
std::string tidySpacing(std::string_view text);

}  // namespace narrate

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace narrate {

// Splits text into sentences. Handles abbreviations ("Dr. Smith", "e.g. this"), initials
// ("J. K. Rowling"), decimals ("3.14"), ellipses and closing quotes ("He left." She stayed.).
std::vector<std::string> splitSentences(std::string_view text);

// Greedily packs sentences, in order, into chunks of at most `maxChars` bytes. A sentence is never
// split unless it alone exceeds the limit; then it is broken at clauses (, ; :), then words, and
// finally (for a single over-long token) at UTF-8 character boundaries.
std::vector<std::string> packSentences(const std::vector<std::string>& sentences,
                                       std::size_t maxChars);

// The splitting step used by packSentences for an over-long sentence.
std::vector<std::string> splitLongSentence(const std::string& sentence, std::size_t maxChars);

}  // namespace narrate

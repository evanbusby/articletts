#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "segment.hpp"

using namespace narrate;
using Strings = std::vector<std::string>;

namespace {

std::string joinWithSpaces(const Strings& parts) {
  std::string out;
  for (const std::string& p : parts) {
    if (!out.empty()) out += ' ';
    out += p;
  }
  return out;
}

}  // namespace

TEST_CASE("splitSentences: basic terminators") {
  CHECK(splitSentences("Hello world. This is a test! Is it working? Yes.") ==
        Strings{"Hello world.", "This is a test!", "Is it working?", "Yes."});
  CHECK(splitSentences("no punctuation here") == Strings{"no punctuation here"});
  CHECK(splitSentences("").empty());
  CHECK(splitSentences("   ").empty());
}

TEST_CASE("splitSentences: abbreviations, initials and decimals do not split") {
  CHECK(splitSentences("Dr. Smith went to Washington. He arrived at 3.14 p.m. yesterday.") ==
        Strings{"Dr. Smith went to Washington.", "He arrived at 3.14 p.m. yesterday."});
  CHECK(splitSentences("J. K. Rowling wrote it. Many agree.") ==
        Strings{"J. K. Rowling wrote it.", "Many agree."});
  CHECK(splitSentences("The value is 3.5 percent. Next.") ==
        Strings{"The value is 3.5 percent.", "Next."});
  CHECK(splitSentences("See e.g. the notes. Then go.") ==
        Strings{"See e.g. the notes.", "Then go."});
  CHECK(splitSentences("It is No. 5 on the list. Fine.") ==
        Strings{"It is No. 5 on the list.", "Fine."});
}

TEST_CASE("splitSentences: quotes and ellipses") {
  CHECK(splitSentences("He said \"Stop.\" Then he left.") ==
        Strings{"He said \"Stop.\"", "Then he left."});
  CHECK(splitSentences("\"Wait!\" he cried. Nobody heard.") ==
        Strings{"\"Wait!\" he cried.", "Nobody heard."});
  CHECK(splitSentences("Well... maybe. Yes.") == Strings{"Well... maybe.", "Yes."});
  CHECK(splitSentences("It ended. \xE2\x80\x9C"
                       "Why?\xE2\x80\x9D asked Sam.") == Strings{"It ended.",
                                                                 "\xE2\x80\x9C"
                                                                 "Why?\xE2\x80\x9D asked Sam."});
}

TEST_CASE("packSentences packs greedily without splitting sentences") {
  const Strings sentences{"Aaa aaa.", "Bbb bbb.", "Ccc ccc."};
  CHECK(packSentences(sentences, 20) == Strings{"Aaa aaa. Bbb bbb.", "Ccc ccc."});
  CHECK(packSentences(sentences, 100) == Strings{"Aaa aaa. Bbb bbb. Ccc ccc."});
  CHECK(packSentences({}, 50).empty());
}

TEST_CASE("packSentences never exceeds the limit and keeps short sentences whole") {
  Strings sentences;
  for (int i = 0; i < 60; ++i) {
    std::string s = "Sentence number " + std::to_string(i);
    for (int w = 0; w < i % 9; ++w) s += " with extra words";
    s += ".";
    sentences.push_back(s);
  }
  for (const std::size_t limit : {std::size_t{60}, std::size_t{120}, std::size_t{400}}) {
    const Strings chunks = packSentences(sentences, limit);
    for (const std::string& chunk : chunks) CHECK(chunk.size() <= limit);
    for (const std::string& sentence : sentences) {
      if (sentence.size() > limit) continue;
      const bool whole = std::any_of(chunks.begin(), chunks.end(), [&](const std::string& c) {
        return c.find(sentence) != std::string::npos;
      });
      CHECK(whole);
    }
    if (limit >= 400) {
      // Nothing here exceeds the limit, so the text must be reproduced exactly.
      CHECK(joinWithSpaces(chunks) == joinWithSpaces(sentences));
    }
  }
}

TEST_CASE("an over-long sentence is split on clauses first") {
  const std::string sentence =
      "First we gather the apples, then we wash them carefully; after that we slice them thinly: "
      "finally we bake the pie, and everybody eats it happily ever after.";
  const Strings chunks = packSentences({sentence}, 50);
  REQUIRE(chunks.size() > 1);
  for (const std::string& chunk : chunks) CHECK(chunk.size() <= 50);
  CHECK(joinWithSpaces(chunks) == sentence);
  // Splits fall on clause boundaries, so every piece but the last ends in punctuation.
  for (std::size_t i = 0; i + 1 < chunks.size(); ++i) {
    const char last = chunks[i].back();
    CHECK((last == ',' || last == ';' || last == ':'));
  }
}

TEST_CASE("a clause longer than the limit falls back to words, then characters") {
  std::string words;
  for (int i = 0; i < 40; ++i) words += "word" + std::to_string(i) + " ";
  words.pop_back();
  const Strings byWords = packSentences({words}, 40);
  for (const std::string& chunk : byWords) CHECK(chunk.size() <= 40);
  CHECK(joinWithSpaces(byWords) == words);

  const std::string token(200, 'x');
  const Strings byChars = packSentences({token}, 50);
  REQUIRE(byChars.size() == 4);
  for (const std::string& chunk : byChars) CHECK(chunk.size() == 50);
}

TEST_CASE("character-level splitting never cuts a UTF-8 sequence") {
  std::string token;
  for (int i = 0; i < 100; ++i) token += "\xC3\xA9";  // 'e' with acute accent, two bytes
  const Strings chunks = packSentences({token}, 51);
  std::string rebuilt;
  for (const std::string& chunk : chunks) {
    CHECK(chunk.size() <= 51);
    CHECK(chunk.size() % 2 == 0);
    rebuilt += chunk;
  }
  CHECK(rebuilt == token);
}

#include <doctest/doctest.h>

#include <string>

#include "normalize.hpp"
#include "numbers.hpp"

using namespace narrate;

TEST_CASE("number words") {
  CHECK(cardinalWords(0) == "zero");
  CHECK(cardinalWords(13) == "thirteen");
  CHECK(cardinalWords(21) == "twenty-one");
  CHECK(cardinalWords(100) == "one hundred");
  CHECK(cardinalWords(101) == "one hundred one");
  CHECK(cardinalWords(1234) == "one thousand two hundred thirty-four");
  CHECK(cardinalWords(1000000) == "one million");
  CHECK(cardinalWords(2500000) == "two million five hundred thousand");
  CHECK(cardinalWords(1000000000000000ULL).rfind("one zero zero", 0) == 0);
}

TEST_CASE("ordinal words") {
  CHECK(ordinalWords(1) == "first");
  CHECK(ordinalWords(2) == "second");
  CHECK(ordinalWords(3) == "third");
  CHECK(ordinalWords(5) == "fifth");
  CHECK(ordinalWords(8) == "eighth");
  CHECK(ordinalWords(9) == "ninth");
  CHECK(ordinalWords(12) == "twelfth");
  CHECK(ordinalWords(20) == "twentieth");
  CHECK(ordinalWords(21) == "twenty-first");
  CHECK(ordinalWords(40) == "fortieth");
  CHECK(ordinalWords(100) == "one hundredth");
}

TEST_CASE("year words") {
  CHECK(yearWords(1984) == "nineteen eighty-four");
  CHECK(yearWords(1905) == "nineteen oh five");
  CHECK(yearWords(1900) == "nineteen hundred");
  CHECK(yearWords(2000) == "two thousand");
  CHECK(yearWords(2005) == "two thousand five");
  CHECK(yearWords(2010) == "twenty ten");
  CHECK(yearWords(2024) == "twenty twenty-four");
  CHECK(yearWords(1066) == "one thousand sixty-six");
  CHECK(decadeWords(1990) == "nineteen nineties");
  CHECK(decadeWords(1900) == "nineteen hundreds");
}

TEST_CASE("abbreviations are expanded") {
  CHECK(normalizeForSpeech("Dr. Smith met Mr. Jones.") == "Doctor Smith met Mister Jones.");
  CHECK(normalizeForSpeech("Use fruit, e.g. apples, vs. pears, etc. Then stop.") ==
        "Use fruit, for example apples, versus pears, et cetera. Then stop.");
  CHECK(normalizeForSpeech("See No. 5 and Fig. 2.") == "See number five and Figure two.");
  CHECK(normalizeForSpeech("He said no. Then left.") == "He said no. Then left.");
}

TEST_CASE("currency, percentages, ordinals, decades and years") {
  CHECK(normalizeForSpeech("It cost $1,234.56 in 2019.") ==
        "It cost one thousand two hundred thirty-four dollars and fifty-six cents in twenty "
        "nineteen.");
  CHECK(normalizeForSpeech("A $5 million deal") == "A five million dollars deal");
  CHECK(normalizeForSpeech("Only $1.") == "Only one dollar.");
  CHECK(normalizeForSpeech("\xC2\xA3"
                           "3.50") == "three pounds and fifty pence");
  CHECK(normalizeForSpeech("\xE2\x82\xAC"
                           "1") == "one euro");
  CHECK(normalizeForSpeech("50% of 3.5% growth") ==
        "fifty percent of three point five percent growth");
  CHECK(normalizeForSpeech("the 1990s and 21st century, 3rd place") ==
        "the nineteen nineties and twenty-first century, third place");
  CHECK(normalizeForSpeech("In 1984, 2005 and 1905.") ==
        "In nineteen eighty-four, two thousand five and nineteen oh five.");
}

TEST_CASE("plain numbers, decimals, negatives, versions and identifiers") {
  CHECK(normalizeForSpeech("100 people") == "one hundred people");
  CHECK(normalizeForSpeech("1,000,000 users") == "one million users");
  CHECK(normalizeForSpeech("pi is 3.14") == "pi is three point one four");
  CHECK(normalizeForSpeech("It was -5 degrees") == "It was minus five degrees");
  CHECK(normalizeForSpeech("version 1.2.3") == "version one point two point three");
  CHECK(normalizeForSpeech("H2O and mp3") == "H2O and mp3");
  CHECK(normalizeForSpeech("3D printing") == "three D printing");
  CHECK(normalizeForSpeech("code 007") == "code zero zero seven");
}

TEST_CASE("times and ranges") {
  CHECK(normalizeForSpeech("Meet at 3:30 p.m. sharp") == "Meet at three thirty P M sharp");
  CHECK(normalizeForSpeech("At 9:05am") == "At nine oh five A M");
  CHECK(normalizeForSpeech("pages 10-20 and 1999\xE2\x80\x93"
                           "2001") ==
        "pages ten to twenty and nineteen ninety-nine to two thousand one");
}

TEST_CASE("footnote markers and URLs are removed") {
  CHECK(normalizeForSpeech("Claim.[1] More[2,3] text [citation needed].") == "Claim. More text.");
  CHECK(normalizeForSpeech("See https://example.com/a?b=1, or www.test.org. Done.") ==
        "See, or. Done.");
  CHECK(normalizeForSpeech("An array a[i] stays.") == "An array a[i] stays.");
}

TEST_CASE("smart quotes and dashes are simplified") {
  CHECK(normalizeForSpeech("\xE2\x80\x9C"
                           "Hello,\xE2\x80\x9D she said \xE2\x80\x94 \xE2\x80\x9C"
                           "it\xE2\x80\x99s late.\xE2\x80\x9D") ==
        "\"Hello,\" she said, \"it's late.\"");
  CHECK(normalizeForSpeech("Wait\xE2\x80\xA6 what?") == "Wait... what?");
  CHECK(normalizeForSpeech("one -- two") == "one, two");
}

TEST_CASE("whitespace is collapsed and symbols are spoken") {
  CHECK(normalizeForSpeech("  lots   of\n\tspace  ") == "lots of space");
  CHECK(normalizeForSpeech("Tom & Jerry") == "Tom and Jerry");
  CHECK(normalizeForSpeech("20\xC2\xB0"
                           "C today") == "twenty degrees Celsius today");
  CHECK(normalizeForSpeech("").empty());
}

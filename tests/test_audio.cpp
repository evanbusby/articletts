#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "audio.hpp"
#include "tts/fake_backend.hpp"

using namespace narrate;

namespace {

Audio chunkOf(std::size_t samples, int rate = 1000) {
  Audio a;
  a.sampleRate = rate;
  a.samples.assign(samples, 0.5f);
  return a;
}

}  // namespace

TEST_CASE("assembler inserts pauses between chunks and records contiguous chapter marks") {
  PauseConfig pauses;
  pauses.sentenceMs = 200;
  pauses.paragraphMs = 600;
  pauses.chapterMs = 1500;

  AudioAssembler assembler(pauses);  // 1 kHz: one sample == one millisecond
  assembler.beginChapter("A");
  REQUIRE(assembler.appendChunk(chunkOf(500), Pause::Sentence).ok());
  REQUIRE(assembler.appendChunk(chunkOf(300), Pause::Chapter).ok());
  assembler.beginChapter("B");
  REQUIRE(assembler.appendChunk(chunkOf(100), Pause::Chapter).ok());

  const Timeline timeline = assembler.finish();
  // 500 + 200 + 300 + 1500 + 100; the trailing pause is dropped.
  CHECK(timeline.samples.size() == 2600);
  REQUIRE(timeline.chapters.size() == 2);
  CHECK(timeline.chapters[0].title == "A");
  CHECK(timeline.chapters[0].startMs == 0);
  CHECK(timeline.chapters[0].endMs == 2500);
  CHECK(timeline.chapters[1].startMs == 2500);
  CHECK(timeline.chapters[1].endMs == 2600);
  CHECK(timeline.samples[600] == 0.0f);  // inside the first sentence pause
  CHECK(timeline.samples[499] == 0.5f);
  CHECK(timeline.durationSeconds() == doctest::Approx(2.6));
}

TEST_CASE("assembler rejects mixed sample rates") {
  AudioAssembler assembler(PauseConfig{});
  assembler.beginChapter("A");
  REQUIRE(assembler.appendChunk(chunkOf(10, 16000), Pause::Sentence).ok());
  const auto result = assembler.appendChunk(chunkOf(10, 22050), Pause::Sentence);
  CHECK_FALSE(result.ok());
}

TEST_CASE("limitPeak only attenuates") {
  std::vector<float> loud{2.0f, -1.0f, 0.5f};
  const float factor = limitPeak(loud, 0.95f);
  CHECK(factor == doctest::Approx(0.475f));
  CHECK(loud[0] == doctest::Approx(0.95f));

  std::vector<float> quiet{0.5f, -0.25f};
  CHECK(limitPeak(quiet, 0.95f) == 1.0f);
  CHECK(quiet[0] == 0.5f);
}

TEST_CASE("fake backend output is deterministic and proportional to text length") {
  FakeBackend backend;
  const std::string text = "The quick brown fox jumps over the lazy dog near the quiet river bank.";
  const auto a = backend.synthesize(text, 0, 1.0f);
  const auto b = backend.synthesize(text, 0, 1.0f);
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  CHECK(a.value().samples == b.value().samples);
  CHECK(a.value().sampleRate == FakeBackend::kSampleRate);

  const double perChar = a.value().durationSeconds() / static_cast<double>(text.size());
  CHECK(perChar > 0.04);
  CHECK(perChar < 0.09);

  const auto doubled = backend.synthesize(text + " " + text, 0, 1.0f);
  REQUIRE(doubled.ok());
  CHECK(doubled.value().durationSeconds() ==
        doctest::Approx(2.0 * a.value().durationSeconds()).epsilon(0.05));

  const auto fast = backend.synthesize(text, 0, 2.0f);
  REQUIRE(fast.ok());
  CHECK(fast.value().durationSeconds() ==
        doctest::Approx(a.value().durationSeconds() / 2.0).epsilon(0.05));

  const auto otherVoice = backend.synthesize(text, 2, 1.0f);
  REQUIRE(otherVoice.ok());
  CHECK(otherVoice.value().samples != a.value().samples);
}

TEST_CASE("fake backend validates its arguments") {
  FakeBackend backend;
  CHECK_FALSE(backend.synthesize("hi", 99, 1.0f).ok());
  CHECK_FALSE(backend.synthesize("hi", -1, 1.0f).ok());
  CHECK_FALSE(backend.synthesize("hi", 0, 0.0f).ok());
  const auto empty = backend.synthesize("", 0, 1.0f);
  REQUIRE(empty.ok());
  CHECK(empty.value().samples.empty());
  CHECK(backend.voices().size() == static_cast<std::size_t>(FakeBackend::kVoiceCount));
}

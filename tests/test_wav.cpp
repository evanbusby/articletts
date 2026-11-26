#include <doctest/doctest.h>

#include <filesystem>
#include <vector>

#include "test_util.hpp"
#include "wav.hpp"

using namespace narrate;

TEST_CASE("encodeWav writes a valid 16-bit mono PCM header") {
  const std::vector<float> samples(100, 0.25f);
  const auto bytes = encodeWav(samples, 22050);

  REQUIRE(bytes.size() == kWavHeaderSize + 200);
  CHECK(testutil::tag(bytes, 0) == "RIFF");
  CHECK(testutil::u32(bytes, 4) == 36 + 200);
  CHECK(testutil::tag(bytes, 8) == "WAVE");
  CHECK(testutil::tag(bytes, 12) == "fmt ");
  CHECK(testutil::u32(bytes, 16) == 16);
  CHECK(testutil::u16(bytes, 20) == 1);      // PCM
  CHECK(testutil::u16(bytes, 22) == 1);      // mono
  CHECK(testutil::u32(bytes, 24) == 22050);  // sample rate
  CHECK(testutil::u32(bytes, 28) == 44100);  // byte rate
  CHECK(testutil::u16(bytes, 32) == 2);      // block align
  CHECK(testutil::u16(bytes, 34) == 16);     // bits per sample
  CHECK(testutil::tag(bytes, 36) == "data");
  CHECK(testutil::u32(bytes, 40) == 200);
}

TEST_CASE("sample conversion clips and rounds") {
  CHECK(toPcm16(0.0f) == 0);
  CHECK(toPcm16(1.0f) == 32767);
  CHECK(toPcm16(-1.0f) == -32767);
  CHECK(toPcm16(2.5f) == 32767);
  CHECK(toPcm16(-9.0f) == -32767);

  const auto bytes = encodeWav({0.0f, 1.0f, -1.0f}, 8000);
  CHECK(testutil::u16(bytes, 44) == 0);
  CHECK(testutil::u16(bytes, 46) == 0x7FFF);
  CHECK(testutil::u16(bytes, 48) == 0x8001);
}

TEST_CASE("an empty signal still produces a valid header") {
  const auto bytes = encodeWav({}, 16000);
  CHECK(bytes.size() == kWavHeaderSize);
  CHECK(testutil::u32(bytes, 40) == 0);
}

TEST_CASE("writeWavFile produces a file of the expected length") {
  const testutil::TempDir dir;
  const auto path = dir.path() / "out.wav";
  const std::vector<float> samples(1000, 0.1f);
  REQUIRE(writeWavFile(path, samples, 24000).ok());
  CHECK(std::filesystem::file_size(path) == kWavHeaderSize + 2000);
  CHECK(testutil::readBytes(path) == encodeWav(samples, 24000));
}

TEST_CASE("writeWavFile reports unwritable paths") {
  const testutil::TempDir dir;
  const auto result = writeWavFile(dir.path() / "missing-dir" / "x.wav", {0.0f}, 8000);
  CHECK_FALSE(result.ok());
}

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

#include "cache.hpp"
#include "sha256.hpp"
#include "test_util.hpp"

using namespace narrate;
namespace fs = std::filesystem;

TEST_CASE("sha256 matches the published test vectors") {
  CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST_CASE("cache keys depend on text, model, voice and speed") {
  const std::string base = makeCacheKey("Hello there.", "model-a", 0, 1.0f);
  CHECK(base.size() == 64);
  CHECK(base == makeCacheKey("Hello there.", "model-a", 0, 1.0f));
  CHECK(base != makeCacheKey("Hello there!", "model-a", 0, 1.0f));
  CHECK(base != makeCacheKey("Hello there.", "model-b", 0, 1.0f));
  CHECK(base != makeCacheKey("Hello there.", "model-a", 1, 1.0f));
  CHECK(base != makeCacheKey("Hello there.", "model-a", 0, 1.25f));
  // Field boundaries are part of the hash: shifting characters between fields must not collide.
  CHECK(makeCacheKey("bc", "a", 0, 1.0f) != makeCacheKey("c", "ab", 0, 1.0f));
}

TEST_CASE("cached audio round-trips through the disk format") {
  const testutil::TempDir dir;
  const ChunkCache cache(dir.path() / "cache");
  const std::string key = makeCacheKey("text", "m", 0, 1.0f);

  CHECK_FALSE(cache.load(key).has_value());

  Audio audio;
  audio.sampleRate = 16000;
  audio.samples = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f};
  REQUIRE(cache.store(key, audio).ok());

  const auto loaded = cache.load(key);
  REQUIRE(loaded.has_value());
  CHECK(loaded->sampleRate == 16000);
  REQUIRE(loaded->samples.size() == audio.samples.size());
  for (std::size_t i = 0; i < audio.samples.size(); ++i) {
    CHECK(loaded->samples[i] == doctest::Approx(audio.samples[i]).epsilon(1e-4));
  }
}

TEST_CASE("truncated or corrupt cache entries are treated as misses") {
  const testutil::TempDir dir;
  const ChunkCache cache(dir.path());
  const std::string key = makeCacheKey("text", "m", 0, 1.0f);
  Audio audio;
  audio.sampleRate = 8000;
  audio.samples.assign(100, 0.3f);
  REQUIRE(cache.store(key, audio).ok());
  REQUIRE(cache.load(key).has_value());

  fs::path entry;
  for (const auto& e : fs::recursive_directory_iterator(dir.path())) {
    if (e.is_regular_file()) entry = e.path();
  }
  REQUIRE_FALSE(entry.empty());

  fs::resize_file(entry, fs::file_size(entry) - 3);
  CHECK_FALSE(cache.load(key).has_value());

  fs::resize_file(entry, 5);
  CHECK_FALSE(cache.load(key).has_value());
}

TEST_CASE("storing twice overwrites cleanly and leaves no temporary files") {
  const testutil::TempDir dir;
  const ChunkCache cache(dir.path());
  const std::string key = makeCacheKey("x", "m", 0, 1.0f);
  Audio audio;
  audio.sampleRate = 8000;
  audio.samples.assign(10, 0.1f);
  REQUIRE(cache.store(key, audio).ok());
  REQUIRE(cache.store(key, audio).ok());

  int files = 0;
  for (const auto& e : fs::recursive_directory_iterator(dir.path())) {
    if (e.is_regular_file()) {
      ++files;
      CHECK(e.path().extension() == ".pcm");
    }
  }
  CHECK(files == 1);
}

#include <doctest/doctest.h>

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "extract.hpp"
#include "pipeline.hpp"
#include "plan.hpp"
#include "test_util.hpp"
#include "tts/fake_backend.hpp"
#include "wav.hpp"

using namespace narrate;
namespace fs = std::filesystem;

namespace {

Plan samplePlan() {
  const std::string html =
      testutil::readText(std::string(NARRATE_EXAMPLES_DIR) + "/sample_article.html");
  const Document doc = extractHtml(html);
  PlanOptions options;
  options.maxChunkChars = 200;
  return buildPlan(doc, options);
}

PipelineConfig configFor(const fs::path& output) {
  PipelineConfig config;
  config.output = output;
  config.metadata.title = "Sample";
  config.synth.threads = 3;
  return config;
}

}  // namespace

TEST_CASE("end to end: sample article -> chapters -> WAV with a plausible duration") {
  const Plan plan = samplePlan();
  REQUIRE(plan.chapters.size() >= 5);  // intro + four sections
  REQUIRE(plan.chunkCount() > 10);

  const testutil::TempDir dir;
  FakeBackend backend;
  const auto report =
      runPipeline(plan, backend, configFor(dir.path() / "out.wav"), nullptr, nullptr);
  REQUIRE(report.ok());
  CHECK(report.value().warnings.empty());
  CHECK(report.value().format == OutputFormat::Wav);

  const auto bytes = testutil::readBytes(report.value().outputPath);
  REQUIRE(bytes.size() > kWavHeaderSize);
  CHECK(testutil::tag(bytes, 0) == "RIFF");
  CHECK(testutil::tag(bytes, 8) == "WAVE");
  CHECK(testutil::u32(bytes, 24) == static_cast<std::uint32_t>(FakeBackend::kSampleRate));
  const std::uint32_t dataBytes = testutil::u32(bytes, 40);
  CHECK(dataBytes == bytes.size() - kWavHeaderSize);

  const double seconds = static_cast<double>(dataBytes / 2) / FakeBackend::kSampleRate;
  const double chars = static_cast<double>(plan.charCount());
  CHECK(seconds == doctest::Approx(report.value().audioSeconds).epsilon(0.001));
  // Speech alone is ~0.055-0.065 s per character; pauses add at most 1.5 s per chunk.
  CHECK(seconds > chars * 0.04);
  CHECK(seconds < chars * 0.09 + 1.5 * static_cast<double>(plan.chunkCount()));

  const auto& marks = report.value().chapters;
  REQUIRE(marks.size() == plan.chapters.size());
  CHECK(marks.front().startMs == 0);
  for (std::size_t i = 0; i < marks.size(); ++i) {
    CHECK(marks[i].title == plan.chapters[i].title);
    CHECK(marks[i].endMs > marks[i].startMs);
    if (i + 1 < marks.size()) CHECK(marks[i].endMs == marks[i + 1].startMs);
  }
  CHECK(marks.back().endMs == doctest::Approx(seconds * 1000.0).epsilon(0.001));
}

TEST_CASE("parallel and serial synthesis produce identical audio") {
  const Plan plan = samplePlan();
  const testutil::TempDir dir;
  FakeBackend backend;

  PipelineConfig serial = configFor(dir.path() / "serial.wav");
  serial.synth.threads = 1;
  PipelineConfig parallel = configFor(dir.path() / "parallel.wav");
  parallel.synth.threads = 4;

  REQUIRE(runPipeline(plan, backend, serial, nullptr, nullptr).ok());
  REQUIRE(runPipeline(plan, backend, parallel, nullptr, nullptr).ok());
  CHECK(testutil::readBytes(dir.path() / "serial.wav") ==
        testutil::readBytes(dir.path() / "parallel.wav"));
}

TEST_CASE("a second run is served entirely from the cache and yields the same file") {
  const Plan plan = samplePlan();
  const testutil::TempDir dir;
  FakeBackend backend;

  PipelineConfig config = configFor(dir.path() / "first.wav");
  config.cacheDir = dir.path() / "cache";

  std::size_t progressCalls = 0;
  const auto first = runPipeline(
      plan, backend, config,
      [&](const ProgressInfo& info) {
        ++progressCalls;
        CHECK(info.chunksDone <= info.chunksTotal);
      },
      nullptr);
  REQUIRE(first.ok());
  CHECK(progressCalls == plan.chunkCount());
  CHECK(first.value().synthesis.chunksSynthesized + first.value().synthesis.chunksFromCache ==
        plan.chunkCount());
  CHECK(first.value().synthesis.chunksSynthesized > 0);

  config.output = dir.path() / "second.wav";
  const auto second = runPipeline(plan, backend, config, nullptr, nullptr);
  REQUIRE(second.ok());
  CHECK(second.value().synthesis.chunksFromCache == plan.chunkCount());
  CHECK(second.value().synthesis.chunksSynthesized == 0);
  CHECK(testutil::readBytes(dir.path() / "first.wav") ==
        testutil::readBytes(dir.path() / "second.wav"));
}

TEST_CASE("an interrupted run stops with an error") {
  const Plan plan = samplePlan();
  const testutil::TempDir dir;
  FakeBackend backend;
  const std::atomic<bool> cancel{true};
  const auto report =
      runPipeline(plan, backend, configFor(dir.path() / "never.wav"), nullptr, &cancel);
  REQUIRE_FALSE(report.ok());
  CHECK(report.error().message == "interrupted");
  CHECK_FALSE(fs::exists(dir.path() / "never.wav"));
}

TEST_CASE("unsupported output extensions are rejected before any work is done") {
  const Plan plan = samplePlan();
  const testutil::TempDir dir;
  FakeBackend backend;
  const auto report =
      runPipeline(plan, backend, configFor(dir.path() / "book.ogg"), nullptr, nullptr);
  REQUIRE_FALSE(report.ok());
  CHECK(report.error().message.find(".ogg") != std::string::npos);
}

TEST_CASE("an empty plan is an error") {
  FakeBackend backend;
  const testutil::TempDir dir;
  const auto report =
      runPipeline(Plan{}, backend, configFor(dir.path() / "x.wav"), nullptr, nullptr);
  CHECK_FALSE(report.ok());
}

#ifndef _WIN32
TEST_CASE("MP3 output falls back to WAV with a warning when ffmpeg is missing") {
  const Plan plan = samplePlan();
  const testutil::TempDir dir;
  FakeBackend backend;

  const char* oldPath = std::getenv("PATH");
  const std::string savedPath = oldPath != nullptr ? oldPath : "";
  const char* oldFfmpeg = std::getenv("NARRATE_FFMPEG");
  const std::string savedFfmpeg = oldFfmpeg != nullptr ? oldFfmpeg : "";
  ::setenv("PATH", dir.path().string().c_str(), 1);  // a directory with no executables in it
  ::unsetenv("NARRATE_FFMPEG");

  const auto report =
      runPipeline(plan, backend, configFor(dir.path() / "book.mp3"), nullptr, nullptr);

  ::setenv("PATH", savedPath.c_str(), 1);
  if (oldFfmpeg != nullptr) ::setenv("NARRATE_FFMPEG", savedFfmpeg.c_str(), 1);

  REQUIRE(report.ok());
  CHECK(report.value().format == OutputFormat::Wav);
  CHECK(report.value().outputPath == dir.path() / "book.wav");
  CHECK(fs::exists(dir.path() / "book.wav"));
  CHECK_FALSE(fs::exists(dir.path() / "book.mp3"));
  REQUIRE(report.value().warnings.size() == 1);
  CHECK(report.value().warnings[0].find("ffmpeg") != std::string::npos);
}
#endif

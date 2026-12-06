#pragma once

#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "cache.hpp"
#include "encode.hpp"
#include "plan.hpp"
#include "result.hpp"
#include "synth.hpp"
#include "tts/backend.hpp"

namespace narrate {

struct PipelineConfig {
  std::filesystem::path output;  // .wav, .mp3 or .m4b
  BookMetadata metadata;
  SynthOptions synth;
  std::optional<std::filesystem::path> cacheDir;  // nullopt disables the cache
};

struct PipelineReport {
  std::filesystem::path outputPath;  // where the audio actually went
  OutputFormat format = OutputFormat::Wav;
  std::vector<std::string> warnings;
  SynthResult synthesis;  // timeline moved out into `chapters`/`audioSeconds`
  std::vector<ChapterMark> chapters;
  double audioSeconds = 0.0;
};

// Synthesizes `plan`, limits peaks, and writes the audiobook. MP3/M4B go through ffmpeg; if
// ffmpeg is not installed the audio is written as WAV next to the requested path and a warning
// is recorded instead.
Result<PipelineReport> runPipeline(const Plan& plan, TtsBackend& backend,
                                   const PipelineConfig& config, const ProgressCallback& progress,
                                   const std::atomic<bool>* cancel);

}  // namespace narrate

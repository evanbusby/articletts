#include "pipeline.hpp"

#include <chrono>
#include <system_error>

#include "wav.hpp"

namespace narrate {
namespace {

namespace fs = std::filesystem;

// A scratch WAV file in the system temp directory, removed on scope exit.
class TempWav {
 public:
  TempWav() {
    std::error_code ec;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path_ = fs::temp_directory_path(ec) / ("narrate-" + std::to_string(stamp) + ".wav");
  }
  TempWav(const TempWav&) = delete;
  TempWav& operator=(const TempWav&) = delete;
  ~TempWav() {
    std::error_code ec;
    fs::remove(path_, ec);
  }
  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

Result<void> ensureParentDirectory(const fs::path& file) {
  const fs::path parent = file.parent_path();
  if (parent.empty()) return {};
  std::error_code ec;
  fs::create_directories(parent, ec);
  if (ec) return Error{"cannot create output directory '" + parent.string() + "': " + ec.message()};
  return {};
}

}  // namespace

Result<PipelineReport> runPipeline(const Plan& plan, TtsBackend& backend,
                                   const PipelineConfig& config, const ProgressCallback& progress,
                                   const std::atomic<bool>* cancel) {
  const std::optional<OutputFormat> requested = formatFromPath(config.output);
  if (!requested) {
    return Error{"Unsupported output extension in '" + config.output.string() +
                 "'. Use .wav, .mp3 or .m4b."};
  }

  std::optional<ChunkCache> cache;
  if (config.cacheDir) cache.emplace(*config.cacheDir);

  Result<SynthResult> synthesized =
      synthesizePlan(plan, backend, cache ? &*cache : nullptr, config.synth, progress, cancel);
  if (!synthesized.ok()) return synthesized.error();

  PipelineReport report;
  report.synthesis = std::move(synthesized).value();
  Timeline timeline = std::move(report.synthesis.timeline);
  report.synthesis.timeline = Timeline{};
  report.chapters = timeline.chapters;
  report.audioSeconds = timeline.durationSeconds();
  if (report.synthesis.cacheWriteFailures > 0) {
    report.warnings.push_back("Could not write " +
                              std::to_string(report.synthesis.cacheWriteFailures) +
                              " chunk(s) to the cache; a resumed run will redo them.");
  }

  limitPeak(timeline.samples);

  fs::path target = config.output;
  OutputFormat format = *requested;
  std::optional<fs::path> ffmpeg;
  if (format != OutputFormat::Wav) {
    ffmpeg = findFfmpeg();
    if (!ffmpeg) {
      target.replace_extension(".wav");
      format = OutputFormat::Wav;
      report.warnings.push_back(
          "ffmpeg was not found on PATH (set NARRATE_FFMPEG to point at it), so the audio was "
          "saved as WAV instead: " +
          target.string());
    }
  }

  if (const Result<void> parent = ensureParentDirectory(target); !parent.ok())
    return parent.error();

  if (format == OutputFormat::Wav) {
    if (const Result<void> wrote = writeWavFile(target, timeline.samples, timeline.sampleRate);
        !wrote.ok()) {
      return wrote.error();
    }
  } else {
    const TempWav temp;
    if (const Result<void> wrote = writeWavFile(temp.path(), timeline.samples, timeline.sampleRate);
        !wrote.ok()) {
      return wrote.error();
    }
    if (const Result<void> encoded = encodeWithFfmpeg(*ffmpeg, format, temp.path(), target,
                                                      config.metadata, report.chapters);
        !encoded.ok()) {
      return encoded.error();
    }
  }

  report.outputPath = target;
  report.format = format;
  return report;
}

}  // namespace narrate

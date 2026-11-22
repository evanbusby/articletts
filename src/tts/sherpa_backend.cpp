#ifdef NARRATE_HAVE_SHERPA

#include "tts/sherpa_backend.hpp"

#include <algorithm>
#include <cstring>
#include <system_error>
#include <vector>

#include "sherpa-onnx/c-api/c-api.h"

namespace narrate {
namespace {

namespace fs = std::filesystem;

constexpr const char* kDownloadHint =
    "Run scripts/download_model.sh to fetch a voice into models/, or pass --model-dir.";

// Accepts either the model directory itself or a parent that contains exactly one model
// directory (which is how the download script unpacks archives).
fs::path resolveModelDir(const fs::path& dir) {
  std::error_code ec;
  const auto hasModel = [&](const fs::path& p) {
    for (const auto& entry : fs::directory_iterator(p, ec)) {
      if (entry.path().extension() == ".onnx") return true;
    }
    return false;
  };
  if (hasModel(dir)) return dir;
  std::vector<fs::path> candidates;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (entry.is_directory(ec) && hasModel(entry.path())) candidates.push_back(entry.path());
  }
  return candidates.size() == 1 ? candidates.front() : dir;
}

fs::path findOnnxFile(const fs::path& dir) {
  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (entry.path().extension() == ".onnx") files.push_back(entry.path());
  }
  std::sort(files.begin(), files.end());
  // Prefer the full-precision model when quantized variants are also present.
  for (const fs::path& f : files) {
    if (f.stem().string().find("int8") == std::string::npos) return f;
  }
  return files.empty() ? fs::path{} : files.front();
}

}  // namespace

Result<std::unique_ptr<SherpaBackend>> SherpaBackend::create(const SherpaOptions& options) {
  std::error_code ec;
  if (!fs::is_directory(options.modelDir, ec)) {
    return Error{"Model directory '" + options.modelDir.string() + "' does not exist. " +
                 kDownloadHint};
  }
  const fs::path dir = resolveModelDir(options.modelDir);
  const fs::path onnx = findOnnxFile(dir);
  if (onnx.empty()) {
    return Error{"No .onnx model file found in '" + dir.string() + "'. " + kDownloadHint};
  }
  const fs::path tokens = dir / "tokens.txt";
  if (!fs::is_regular_file(tokens, ec)) {
    return Error{"Model directory '" + dir.string() + "' has no tokens.txt. " + kDownloadHint};
  }
  const fs::path espeakData = dir / "espeak-ng-data";
  if (!fs::is_directory(espeakData, ec)) {
    return Error{"Model directory '" + dir.string() +
                 "' has no espeak-ng-data folder (needed for phonemization). " + kDownloadHint};
  }
  const fs::path lexicon = dir / "lexicon.txt";

  // Strings must outlive the create call.
  const std::string onnxPath = onnx.string();
  const std::string tokensPath = tokens.string();
  const std::string dataPath = espeakData.string();
  const std::string lexiconPath = fs::is_regular_file(lexicon, ec) ? lexicon.string() : "";

  SherpaOnnxOfflineTtsConfig config;
  std::memset(&config, 0, sizeof(config));
  config.model.num_threads = std::max(1, options.numThreads);
  config.model.debug = 0;
  config.model.provider = "cpu";
  config.max_num_sentences = 1;

  if (options.modelType == "vits") {
    config.model.vits.model = onnxPath.c_str();
    config.model.vits.tokens = tokensPath.c_str();
    config.model.vits.data_dir = dataPath.c_str();
    if (!lexiconPath.empty()) config.model.vits.lexicon = lexiconPath.c_str();
    config.model.vits.noise_scale = 0.667f;
    config.model.vits.noise_scale_w = 0.8f;
    config.model.vits.length_scale = 1.0f;
  } else if (options.modelType == "kokoro") {
#ifdef NARRATE_SHERPA_KOKORO
    const std::string voicesPath = (dir / "voices.bin").string();
    if (!fs::is_regular_file(dir / "voices.bin", ec)) {
      return Error{"Kokoro model directory '" + dir.string() + "' has no voices.bin."};
    }
    config.model.kokoro.model = onnxPath.c_str();
    config.model.kokoro.voices = voicesPath.c_str();
    config.model.kokoro.tokens = tokensPath.c_str();
    config.model.kokoro.data_dir = dataPath.c_str();
    config.model.kokoro.length_scale = 1.0f;
    if (!lexiconPath.empty()) config.model.kokoro.lexicon = lexiconPath.c_str();
#else
    return Error{
        "This build of Narrate does not include Kokoro support. Rebuild with "
        "-DNARRATE_SHERPA_KOKORO=ON against a sherpa-onnx release that supports it."};
#endif
  } else {
    return Error{"Unknown --model-type '" + options.modelType + "' (expected vits or kokoro)."};
  }

  std::unique_ptr<SherpaBackend> backend(new SherpaBackend());
  backend->tts_ = SherpaOnnxCreateOfflineTts(&config);
  if (backend->tts_ == nullptr) {
    return Error{"sherpa-onnx could not load the model in '" + dir.string() +
                 "'. Check that the directory holds a complete model (see messages above)."};
  }
  backend->speakers_ = SherpaOnnxOfflineTtsNumSpeakers(backend->tts_);
  backend->modelId_ = "sherpa:" + options.modelType + ":" + onnx.filename().string() + ":" +
                      std::to_string(fs::file_size(onnx, ec));
  return backend;
}

SherpaBackend::~SherpaBackend() {
  if (tts_ != nullptr) SherpaOnnxDestroyOfflineTts(tts_);
}

std::vector<VoiceInfo> SherpaBackend::voices() const {
  std::vector<VoiceInfo> out;
  for (int i = 0; i < speakers_; ++i) out.push_back({i, "speaker " + std::to_string(i)});
  return out;
}

Result<Audio> SherpaBackend::synthesize(const std::string& text, int voice, float speed) {
  if (voice < 0 || voice >= std::max(1, speakers_)) {
    return Error{"speaker id " + std::to_string(voice) + " is out of range; this model has " +
                 std::to_string(speakers_) + " speaker(s) (ids start at 0)."};
  }
  const std::lock_guard<std::mutex> lock(mutex_);
  const SherpaOnnxGeneratedAudio* generated =
      SherpaOnnxOfflineTtsGenerate(tts_, text.c_str(), voice, speed);
  if (generated == nullptr || generated->n <= 0) {
    if (generated != nullptr) SherpaOnnxDestroyOfflineTtsGeneratedAudio(generated);
    return Error{"sherpa-onnx produced no audio for the text: \"" + text.substr(0, 60) + "\""};
  }
  Audio audio;
  audio.sampleRate = generated->sample_rate;
  audio.samples.assign(generated->samples, generated->samples + generated->n);
  SherpaOnnxDestroyOfflineTtsGeneratedAudio(generated);
  return audio;
}

}  // namespace narrate

#endif  // NARRATE_HAVE_SHERPA

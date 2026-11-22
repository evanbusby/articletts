#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

#include "tts/backend.hpp"

#ifdef NARRATE_HAVE_SHERPA

struct SherpaOnnxOfflineTts;

namespace narrate {

struct SherpaOptions {
  std::filesystem::path modelDir;
  std::string modelType = "vits";  // "vits" (Piper) or "kokoro"
  int numThreads = 2;
};

// Offline neural synthesis through the sherpa-onnx C API. Supports Piper (VITS) models and, when
// built with NARRATE_SHERPA_KOKORO, Kokoro models.
//
// The underlying engine is not assumed to be thread-safe, so calls are serialized; `--threads`
// is passed to onnxruntime as its intra-op thread count instead.
class SherpaBackend final : public TtsBackend {
 public:
  static Result<std::unique_ptr<SherpaBackend>> create(const SherpaOptions& options);
  ~SherpaBackend() override;

  std::string name() const override { return "sherpa"; }
  std::string modelId() const override { return modelId_; }
  bool threadSafe() const override { return false; }
  std::vector<VoiceInfo> voices() const override;
  Result<Audio> synthesize(const std::string& text, int voice, float speed) override;

 private:
  SherpaBackend() = default;

  SherpaOnnxOfflineTts* tts_ = nullptr;
  std::string modelId_;
  int speakers_ = 0;
  std::mutex mutex_;
};

}  // namespace narrate

#endif  // NARRATE_HAVE_SHERPA

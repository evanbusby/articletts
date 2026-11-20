#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "result.hpp"
#include "tts/backend.hpp"

namespace narrate {

struct BackendOptions {
  std::string name = "sherpa";  // "sherpa" or "fake"
  std::filesystem::path modelDir = "models";
  std::string modelType = "vits";
  int threads = 2;
};

// True if this binary was built with sherpa-onnx support.
bool sherpaAvailable();

Result<std::unique_ptr<TtsBackend>> createBackend(const BackendOptions& options);

}  // namespace narrate

#include "tts/factory.hpp"

#include "tts/fake_backend.hpp"
#include "tts/sherpa_backend.hpp"

namespace narrate {

bool sherpaAvailable() {
#ifdef NARRATE_HAVE_SHERPA
  return true;
#else
  return false;
#endif
}

Result<std::unique_ptr<TtsBackend>> createBackend(const BackendOptions& options) {
  if (options.name == "fake") return std::unique_ptr<TtsBackend>(std::make_unique<FakeBackend>());

  if (options.name == "sherpa") {
#ifdef NARRATE_HAVE_SHERPA
    SherpaOptions sherpa;
    sherpa.modelDir = options.modelDir;
    sherpa.modelType = options.modelType;
    sherpa.numThreads = options.threads;
    auto backend = SherpaBackend::create(sherpa);
    if (!backend.ok()) return backend.error();
    return std::unique_ptr<TtsBackend>(std::move(backend).value());
#else
    return Error{
        "This build of Narrate has no sherpa-onnx support. Use --backend fake to try the "
        "pipeline, or rebuild with -DNARRATE_SHERPA_DIR=<path to a sherpa-onnx release> "
        "(see the README)."};
#endif
  }
  return Error{"Unknown backend '" + options.name + "' (expected sherpa or fake)."};
}

}  // namespace narrate

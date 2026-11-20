#pragma once

#include <string>
#include <vector>

#include "result.hpp"

namespace narrate {

// Mono PCM audio, samples in [-1, 1].
struct Audio {
  std::vector<float> samples;
  int sampleRate = 0;

  double durationSeconds() const {
    return sampleRate > 0 ? static_cast<double>(samples.size()) / sampleRate : 0.0;
  }
};

struct VoiceInfo {
  int id = 0;
  std::string name;
};

// A text-to-speech engine. Implementations turn one chunk of already-normalized text into audio.
//
// To add a backend: derive from this class, implement the pure virtuals, and register it in
// createBackend (tts/factory.cpp).
class TtsBackend {
 public:
  virtual ~TtsBackend() = default;

  // Short identifier shown to the user ("fake", "sherpa").
  virtual std::string name() const = 0;

  // Identifies the exact model; part of the chunk cache key, so it must change whenever the
  // produced audio would change.
  virtual std::string modelId() const = 0;

  // True if synthesize() may be called from several threads at once and benefits from it.
  virtual bool threadSafe() const = 0;

  virtual std::vector<VoiceInfo> voices() const = 0;

  virtual Result<Audio> synthesize(const std::string& text, int voice, float speed) = 0;
};

}  // namespace narrate

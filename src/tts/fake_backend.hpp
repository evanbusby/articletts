#pragma once

#include "tts/backend.hpp"

namespace narrate {

// Deterministic stand-in for a neural voice: each word becomes a short tone whose pitch depends on
// the word and the voice, so output length is proportional to text length (about 17 characters per
// second at speed 1.0). Needs no model and is safe to call concurrently.
class FakeBackend final : public TtsBackend {
 public:
  static constexpr int kSampleRate = 22050;
  static constexpr double kSecondsPerChar = 0.055;
  static constexpr int kVoiceCount = 4;

  std::string name() const override { return "fake"; }
  std::string modelId() const override { return "fake-v1"; }
  bool threadSafe() const override { return true; }
  std::vector<VoiceInfo> voices() const override;
  Result<Audio> synthesize(const std::string& text, int voice, float speed) override;
};

}  // namespace narrate

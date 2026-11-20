#include "tts/fake_backend.hpp"

#include <algorithm>
#include <cmath>

#include "textutil.hpp"

namespace narrate {
namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr double kAmplitude = 0.25;
constexpr double kFadeSeconds = 0.01;
constexpr double kWordGapSeconds = 0.02;

}  // namespace

std::vector<VoiceInfo> FakeBackend::voices() const {
  std::vector<VoiceInfo> out;
  for (int i = 0; i < kVoiceCount; ++i) out.push_back({i, "fake-tone-" + std::to_string(i)});
  return out;
}

Result<Audio> FakeBackend::synthesize(const std::string& input, int voice, float speed) {
  if (voice < 0 || voice >= kVoiceCount) {
    return Error{"the fake backend has voices 0-" + std::to_string(kVoiceCount - 1) + ", not " +
                 std::to_string(voice)};
  }
  if (!(speed > 0.0f)) return Error{"speed must be positive"};

  const double rate = static_cast<double>(std::clamp(speed, 0.25f, 4.0f));
  const double baseFrequency = 180.0 + 45.0 * voice;
  const int fadeSamples = std::max(1, static_cast<int>(kFadeSeconds * kSampleRate));

  Audio audio;
  audio.sampleRate = kSampleRate;
  double phase = 0.0;

  std::size_t i = 0;
  while (i < input.size()) {
    while (i < input.size() && text::isSpace(input[i])) ++i;
    const std::size_t start = i;
    while (i < input.size() && !text::isSpace(input[i])) ++i;
    if (i == start) break;

    unsigned checksum = 0;
    for (std::size_t k = start; k < i; ++k) checksum += static_cast<unsigned char>(input[k]);
    const double frequency = baseFrequency + 12.0 * static_cast<double>(checksum % 9);

    const auto count =
        static_cast<int>(static_cast<double>(i - start + 1) * kSecondsPerChar / rate * kSampleRate);
    for (int s = 0; s < count; ++s) {
      const double fadeIn = std::min(1.0, static_cast<double>(s) / fadeSamples);
      const double fadeOut = std::min(1.0, static_cast<double>(count - 1 - s) / fadeSamples);
      const double envelope = std::min(fadeIn, fadeOut);
      audio.samples.push_back(static_cast<float>(kAmplitude * envelope * std::sin(phase)));
      phase += kTwoPi * frequency / kSampleRate;
      if (phase > kTwoPi) phase -= kTwoPi;
    }
    const auto gap = static_cast<std::size_t>(kWordGapSeconds / rate * kSampleRate);
    audio.samples.insert(audio.samples.end(), gap, 0.0f);
  }
  return audio;
}

}  // namespace narrate

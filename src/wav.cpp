#include "wav.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

namespace narrate {
namespace {

void putU16(std::uint8_t* out, std::uint16_t v) {
  out[0] = static_cast<std::uint8_t>(v & 0xFF);
  out[1] = static_cast<std::uint8_t>(v >> 8);
}

void putU32(std::uint8_t* out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out[i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
}

void putTag(std::uint8_t* out, const char (&tag)[5]) {
  for (int i = 0; i < 4; ++i) out[i] = static_cast<std::uint8_t>(tag[i]);
}

constexpr std::uint16_t kChannels = 1;
constexpr std::uint16_t kBitsPerSample = 16;

}  // namespace

std::array<std::uint8_t, kWavHeaderSize> makeWavHeader(std::uint32_t dataBytes, int sampleRate) {
  std::array<std::uint8_t, kWavHeaderSize> h{};
  const auto rate = static_cast<std::uint32_t>(sampleRate);
  const std::uint16_t blockAlign = kChannels * kBitsPerSample / 8;
  putTag(&h[0], "RIFF");
  putU32(&h[4], 36 + dataBytes);
  putTag(&h[8], "WAVE");
  putTag(&h[12], "fmt ");
  putU32(&h[16], 16);  // fmt chunk size
  putU16(&h[20], 1);   // PCM
  putU16(&h[22], kChannels);
  putU32(&h[24], rate);
  putU32(&h[28], rate * blockAlign);
  putU16(&h[32], blockAlign);
  putU16(&h[34], kBitsPerSample);
  putTag(&h[36], "data");
  putU32(&h[40], dataBytes);
  return h;
}

std::int16_t toPcm16(float sample) {
  const float clipped = std::clamp(sample, -1.0f, 1.0f);
  return static_cast<std::int16_t>(std::lrintf(clipped * 32767.0f));
}

std::vector<std::uint8_t> encodeWav(const std::vector<float>& samples, int sampleRate) {
  const auto dataBytes = static_cast<std::uint32_t>(samples.size() * 2);
  const auto header = makeWavHeader(dataBytes, sampleRate);
  std::vector<std::uint8_t> out(header.begin(), header.end());
  out.reserve(kWavHeaderSize + samples.size() * 2);
  for (const float s : samples) {
    const auto v = static_cast<std::uint16_t>(toPcm16(s));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
  }
  return out;
}

Result<void> writeWavFile(const std::filesystem::path& path, const std::vector<float>& samples,
                          int sampleRate) {
  const std::uint64_t dataBytes = static_cast<std::uint64_t>(samples.size()) * 2;
  if (dataBytes + 36 > std::numeric_limits<std::uint32_t>::max()) {
    return Error{"audio is too long for a WAV file (4 GiB limit); use --output with .mp3 or .m4b"};
  }
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (!file) return Error{"cannot open '" + path.string() + "' for writing"};

  const auto header = makeWavHeader(static_cast<std::uint32_t>(dataBytes), sampleRate);
  file.write(reinterpret_cast<const char*>(header.data()),
             static_cast<std::streamsize>(header.size()));

  constexpr std::size_t kBlock = 1 << 16;
  std::vector<std::uint8_t> block;
  block.reserve(kBlock * 2);
  for (std::size_t i = 0; i < samples.size(); i += kBlock) {
    const std::size_t end = std::min(samples.size(), i + kBlock);
    block.clear();
    for (std::size_t k = i; k < end; ++k) {
      const auto v = static_cast<std::uint16_t>(toPcm16(samples[k]));
      block.push_back(static_cast<std::uint8_t>(v & 0xFF));
      block.push_back(static_cast<std::uint8_t>(v >> 8));
    }
    file.write(reinterpret_cast<const char*>(block.data()),
               static_cast<std::streamsize>(block.size()));
  }
  file.flush();
  if (!file) return Error{"failed while writing '" + path.string() + "' (disk full?)"};
  return {};
}

}  // namespace narrate

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "result.hpp"

namespace narrate {

constexpr std::size_t kWavHeaderSize = 44;

// RIFF/WAVE header for mono 16-bit PCM with `dataBytes` bytes of sample data.
std::array<std::uint8_t, kWavHeaderSize> makeWavHeader(std::uint32_t dataBytes, int sampleRate);

// Float [-1, 1] -> clipped 16-bit PCM.
std::int16_t toPcm16(float sample);

// Complete WAV file image in memory.
std::vector<std::uint8_t> encodeWav(const std::vector<float>& samples, int sampleRate);

// Streams a WAV file to disk. Fails for files over the 4 GiB RIFF limit or on I/O errors.
Result<void> writeWavFile(const std::filesystem::path& path, const std::vector<float>& samples,
                          int sampleRate);

}  // namespace narrate

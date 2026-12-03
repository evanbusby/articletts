#include "cache.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <system_error>
#include <thread>
#include <vector>

#include "sha256.hpp"
#include "wav.hpp"

namespace narrate {
namespace {

namespace fs = std::filesystem;

constexpr char kMagic[4] = {'N', 'R', 'C', '1'};
constexpr std::size_t kHeaderSize = 16;  // magic + u32 sample rate + u64 sample count

std::optional<std::string> envVar(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return std::nullopt;
  return std::string(value);
}

}  // namespace

std::string makeCacheKey(const std::string& text, const std::string& modelId, int voice,
                         float speed) {
  char speedBuf[32];
  std::snprintf(speedBuf, sizeof speedBuf, "%.3f", static_cast<double>(speed));
  std::string material = "narrate-cache-v1";
  material.push_back('\0');
  material += modelId;
  material.push_back('\0');
  material += std::to_string(voice);
  material.push_back('\0');
  material += speedBuf;
  material.push_back('\0');
  material += text;
  return sha256Hex(material);
}

fs::path defaultCacheDir() {
  if (const auto dir = envVar("NARRATE_CACHE_DIR")) return fs::path(*dir);
  if (const auto xdg = envVar("XDG_CACHE_HOME")) return fs::path(*xdg) / "narrate";
#ifdef _WIN32
  if (const auto local = envVar("LOCALAPPDATA")) return fs::path(*local) / "narrate" / "cache";
#endif
  if (const auto home = envVar("HOME")) return fs::path(*home) / ".cache" / "narrate";
  std::error_code ec;
  return fs::temp_directory_path(ec) / "narrate-cache";
}

fs::path ChunkCache::pathFor(const std::string& key) const {
  return directory_ / key.substr(0, 2) / (key + ".pcm");
}

std::optional<Audio> ChunkCache::load(const std::string& key) const {
  std::ifstream file(pathFor(key), std::ios::binary);
  if (!file) return std::nullopt;

  std::uint8_t header[kHeaderSize];
  file.read(reinterpret_cast<char*>(header), kHeaderSize);
  if (file.gcount() != static_cast<std::streamsize>(kHeaderSize)) return std::nullopt;
  for (int i = 0; i < 4; ++i) {
    if (static_cast<char>(header[i]) != kMagic[i]) return std::nullopt;
  }
  std::uint32_t rate = 0;
  for (int i = 0; i < 4; ++i) rate |= static_cast<std::uint32_t>(header[4 + i]) << (8 * i);
  std::uint64_t count = 0;
  for (int i = 0; i < 8; ++i) count |= static_cast<std::uint64_t>(header[8 + i]) << (8 * i);
  if (rate == 0 || count > (1ULL << 33)) return std::nullopt;

  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(count) * 2);
  file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (file.gcount() != static_cast<std::streamsize>(bytes.size())) return std::nullopt;
  if (file.peek() != std::ifstream::traits_type::eof()) return std::nullopt;  // trailing garbage

  Audio audio;
  audio.sampleRate = static_cast<int>(rate);
  audio.samples.reserve(static_cast<std::size_t>(count));
  for (std::size_t i = 0; i < bytes.size(); i += 2) {
    const auto v =
        static_cast<std::int16_t>(static_cast<std::uint16_t>(bytes[i] | (bytes[i + 1] << 8)));
    audio.samples.push_back(static_cast<float>(v) / 32767.0f);
  }
  return audio;
}

Result<void> ChunkCache::store(const std::string& key, const Audio& audio) const {
  const fs::path finalPath = pathFor(key);
  std::error_code ec;
  fs::create_directories(finalPath.parent_path(), ec);
  if (ec)
    return Error{"cannot create cache directory '" + finalPath.parent_path().string() +
                 "': " + ec.message()};

  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path tempPath =
      finalPath.parent_path() /
      (key + "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + "." +
       std::to_string(stamp) + ".tmp");

  {
    std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
    if (!file) return Error{"cannot write cache file '" + tempPath.string() + "'"};

    std::vector<std::uint8_t> out;
    out.reserve(kHeaderSize + audio.samples.size() * 2);
    for (const char c : kMagic) out.push_back(static_cast<std::uint8_t>(c));
    const auto rate = static_cast<std::uint32_t>(audio.sampleRate);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>((rate >> (8 * i)) & 0xFF));
    const auto count = static_cast<std::uint64_t>(audio.samples.size());
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>((count >> (8 * i)) & 0xFF));
    for (const float s : audio.samples) {
      const auto v = static_cast<std::uint16_t>(toPcm16(s));
      out.push_back(static_cast<std::uint8_t>(v & 0xFF));
      out.push_back(static_cast<std::uint8_t>(v >> 8));
    }
    file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    file.flush();
    if (!file) {
      file.close();
      fs::remove(tempPath, ec);
      return Error{"failed writing cache file '" + tempPath.string() + "' (disk full?)"};
    }
  }

  fs::rename(tempPath, finalPath, ec);
  if (ec) {
    std::error_code ignored;
    fs::remove(tempPath, ignored);
    return Error{"cannot move cache file into place: " + ec.message()};
  }
  return {};
}

}  // namespace narrate

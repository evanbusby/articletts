#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include "result.hpp"
#include "tts/backend.hpp"

namespace narrate {

// Hash of everything that determines a chunk's audio: text, model, voice and speed.
std::string makeCacheKey(const std::string& text, const std::string& modelId, int voice,
                         float speed);

// $NARRATE_CACHE_DIR, else $XDG_CACHE_HOME/narrate, else ~/.cache/narrate (LOCALAPPDATA on
// Windows), else a folder in the system temp directory.
std::filesystem::path defaultCacheDir();

// On-disk store of synthesized chunks (16-bit PCM). Safe for concurrent use: entries are written
// to a temporary file and renamed into place, and unreadable or truncated entries count as misses.
class ChunkCache {
 public:
  explicit ChunkCache(std::filesystem::path directory) : directory_(std::move(directory)) {}

  std::optional<Audio> load(const std::string& key) const;
  Result<void> store(const std::string& key, const Audio& audio) const;

  const std::filesystem::path& directory() const { return directory_; }

 private:
  std::filesystem::path pathFor(const std::string& key) const;

  std::filesystem::path directory_;
};

}  // namespace narrate

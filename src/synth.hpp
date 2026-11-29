#pragma once

#include <atomic>
#include <cstddef>
#include <functional>

#include "audio.hpp"
#include "cache.hpp"
#include "plan.hpp"
#include "result.hpp"
#include "tts/backend.hpp"

namespace narrate {

struct SynthOptions {
  int voice = 0;
  float speed = 1.0f;
  int threads = 2;  // parallel chunk workers; only used by backends that report threadSafe()
  PauseConfig pauses;
};

struct ProgressInfo {
  std::size_t chunksDone = 0;
  std::size_t chunksTotal = 0;
  std::size_t charsDone = 0;
  std::size_t charsTotal = 0;
  std::size_t chunksFromCache = 0;
  double elapsedSeconds = 0.0;
};

using ProgressCallback = std::function<void(const ProgressInfo&)>;

struct SynthResult {
  Timeline timeline;
  std::size_t chunksFromCache = 0;
  std::size_t chunksSynthesized = 0;
  std::size_t cacheWriteFailures = 0;
  double wallSeconds = 0.0;  // time spent in the synthesis phase
};

// Synthesizes every chunk of `plan` (reusing cached audio when `cache` is non-null), in parallel
// where the backend allows it, and assembles the result in plan order. `progress` is called on
// the calling thread after each chunk is assembled. If `cancel` becomes true the run stops
// promptly with an error; chunks already finished stay in the cache.
Result<SynthResult> synthesizePlan(const Plan& plan, TtsBackend& backend, const ChunkCache* cache,
                                   const SynthOptions& options, const ProgressCallback& progress,
                                   const std::atomic<bool>* cancel);

}  // namespace narrate

#include "synth.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace narrate {
namespace {

struct WorkItem {
  std::size_t chapter = 0;
  const PlannedChunk* chunk = nullptr;
};

struct Slot {
  bool ready = false;
  bool fromCache = false;
  bool cacheWriteFailed = false;
  std::optional<Result<Audio>> result;
};

// State shared between the consumer (calling thread) and the workers.
struct Shared {
  std::mutex mutex;
  std::condition_variable workReady;     // signalled when a slot is filled
  std::condition_variable windowOpened;  // signalled when the consumer advances
  std::vector<Slot> slots;
  std::size_t nextToStart = 0;
  std::size_t nextToConsume = 0;
  bool stop = false;
};

// Stops the workers and joins them on every exit path.
class WorkerGroup {
 public:
  explicit WorkerGroup(Shared& shared) : shared_(shared) {}
  WorkerGroup(const WorkerGroup&) = delete;
  WorkerGroup& operator=(const WorkerGroup&) = delete;
  ~WorkerGroup() {
    {
      const std::lock_guard<std::mutex> lock(shared_.mutex);
      shared_.stop = true;
    }
    shared_.windowOpened.notify_all();
    for (std::thread& t : threads_) {
      if (t.joinable()) t.join();
    }
  }
  void add(std::thread t) { threads_.push_back(std::move(t)); }

 private:
  Shared& shared_;
  std::vector<std::thread> threads_;
};

}  // namespace

Result<SynthResult> synthesizePlan(const Plan& plan, TtsBackend& backend, const ChunkCache* cache,
                                   const SynthOptions& options, const ProgressCallback& progress,
                                   const std::atomic<bool>* cancel) {
  std::vector<WorkItem> items;
  std::size_t charsTotal = 0;
  for (std::size_t c = 0; c < plan.chapters.size(); ++c) {
    for (const PlannedChunk& chunk : plan.chapters[c].chunks) {
      items.push_back({c, &chunk});
      charsTotal += chunk.text.size();
    }
  }
  if (items.empty()) return Error{"nothing to synthesize"};

  const std::size_t workerCount =
      backend.threadSafe() ? static_cast<std::size_t>(std::max(1, options.threads)) : 1;
  // Workers may run this far ahead of the consumer; bounds memory for long documents.
  const std::size_t window = workerCount * 3 + 1;

  Shared shared;
  shared.slots.resize(items.size());

  const std::string modelId = backend.modelId();
  const auto worker = [&]() {
    for (;;) {
      std::size_t index = 0;
      {
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.windowOpened.wait(lock, [&] {
          return shared.stop || shared.nextToStart >= items.size() ||
                 shared.nextToStart < shared.nextToConsume + window;
        });
        if (shared.stop || shared.nextToStart >= items.size()) return;
        index = shared.nextToStart++;
      }

      const PlannedChunk& chunk = *items[index].chunk;
      Slot done;
      done.ready = true;
      std::string key;
      std::optional<Audio> cached;
      if (cache != nullptr) {
        key = makeCacheKey(chunk.text, modelId, options.voice, options.speed);
        cached = cache->load(key);
      }
      if (cached) {
        done.fromCache = true;
        done.result.emplace(std::move(*cached));
      } else {
        done.result.emplace(backend.synthesize(chunk.text, options.voice, options.speed));
        if (cache != nullptr && done.result->ok()) {
          done.cacheWriteFailed = !cache->store(key, done.result->value()).ok();
        }
      }

      {
        const std::lock_guard<std::mutex> lock(shared.mutex);
        shared.slots[index] = std::move(done);
      }
      shared.workReady.notify_all();
    }
  };

  const auto startTime = std::chrono::steady_clock::now();
  const auto elapsed = [&]() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
  };

  SynthResult out;
  AudioAssembler assembler(options.pauses);
  std::optional<std::size_t> currentChapter;
  ProgressInfo info;
  info.chunksTotal = items.size();
  info.charsTotal = charsTotal;

  {
    WorkerGroup group(shared);
    for (std::size_t i = 0; i < workerCount; ++i) group.add(std::thread(worker));

    for (std::size_t i = 0; i < items.size(); ++i) {
      if (cancel != nullptr && cancel->load()) return Error{"interrupted"};
      Slot slot;
      {
        std::unique_lock<std::mutex> lock(shared.mutex);
        while (!shared.slots[i].ready) {
          if (cancel != nullptr && cancel->load()) return Error{"interrupted"};
          shared.workReady.wait_for(lock, std::chrono::milliseconds(100));
        }
        slot = std::move(shared.slots[i]);
        shared.nextToConsume = i + 1;
      }
      shared.windowOpened.notify_all();

      if (!slot.result->ok()) return slot.result->error();
      if (!currentChapter || *currentChapter != items[i].chapter) {
        currentChapter = items[i].chapter;
        assembler.beginChapter(plan.chapters[items[i].chapter].title);
      }
      const Result<void> appended =
          assembler.appendChunk(slot.result->value(), items[i].chunk->pauseAfter);
      if (!appended.ok()) return appended.error();

      if (slot.fromCache) {
        ++out.chunksFromCache;
      } else {
        ++out.chunksSynthesized;
      }
      if (slot.cacheWriteFailed) ++out.cacheWriteFailures;

      info.chunksDone = i + 1;
      info.charsDone += items[i].chunk->text.size();
      info.chunksFromCache = out.chunksFromCache;
      info.elapsedSeconds = elapsed();
      if (progress) progress(info);
    }
  }

  out.wallSeconds = elapsed();
  out.timeline = assembler.finish();
  return out;
}

}  // namespace narrate

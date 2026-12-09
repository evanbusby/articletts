#include "progress.hpp"

#include <algorithm>

#include "textutil.hpp"

namespace narrate {

std::string ProgressDisplay::formatLine(const ProgressInfo& info, int barWidth) {
  const double fraction = info.charsTotal > 0 ? static_cast<double>(info.charsDone) /
                                                    static_cast<double>(info.charsTotal)
                                              : 0.0;
  const int filled = std::clamp(static_cast<int>(fraction * barWidth), 0, barWidth);
  std::string bar = "[" + std::string(static_cast<std::size_t>(filled), '#') +
                    std::string(static_cast<std::size_t>(barWidth - filled), '-') + "]";

  std::string eta = "--:--";
  if (info.charsDone > 0 && info.charsDone < info.charsTotal) {
    // Estimate from the progress rate so far, measured in characters rather than chunks.
    const double perChar = info.elapsedSeconds / static_cast<double>(info.charsDone);
    eta = text::formatDuration(perChar * static_cast<double>(info.charsTotal - info.charsDone));
  } else if (info.charsDone >= info.charsTotal && info.charsTotal > 0) {
    eta = "00:00";
  }

  char buf[160];
  std::snprintf(buf, sizeof buf, " %3d%%  %zu/%zu chunks  elapsed %s  ETA %s",
                static_cast<int>(fraction * 100.0), info.chunksDone, info.chunksTotal,
                text::formatDuration(info.elapsedSeconds).c_str(), eta.c_str());
  std::string line = bar + buf;
  if (info.chunksFromCache > 0) line += "  (" + std::to_string(info.chunksFromCache) + " cached)";
  return line;
}

void ProgressDisplay::update(const ProgressInfo& info) {
  if (interactive_) {
    std::fprintf(stream_, "\r%s\x1b[K", formatLine(info, 30).c_str());
    std::fflush(stream_);
    drewBar_ = true;
    return;
  }
  const int decile =
      info.charsTotal > 0 ? static_cast<int>(info.charsDone * 10 / info.charsTotal) : 0;
  if (decile != lastDecile_) {
    lastDecile_ = decile;
    std::fprintf(stream_, "%s\n", formatLine(info, 30).c_str());
    std::fflush(stream_);
  }
}

void ProgressDisplay::finish() {
  if (drewBar_) {
    std::fputc('\n', stream_);
    std::fflush(stream_);
    drewBar_ = false;
  }
}

}  // namespace narrate

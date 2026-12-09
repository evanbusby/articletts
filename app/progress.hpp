#pragma once

#include <cstdio>
#include <string>

#include "synth.hpp"

namespace narrate {

// Text progress display on stderr. On a terminal it redraws a single bar line; otherwise it prints
// a plain line roughly every 10%.
class ProgressDisplay {
 public:
  ProgressDisplay(std::FILE* stream, bool interactive)
      : stream_(stream), interactive_(interactive) {}

  void update(const ProgressInfo& info);
  void finish();

  // "[#####-----]  50%  12/24 chunks  elapsed 00:10  ETA 00:09" (exposed for testing).
  static std::string formatLine(const ProgressInfo& info, int barWidth);

 private:
  std::FILE* stream_;
  bool interactive_;
  bool drewBar_ = false;
  int lastDecile_ = -1;
};

}  // namespace narrate

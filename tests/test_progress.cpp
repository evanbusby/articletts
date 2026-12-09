#include <doctest/doctest.h>

#include "progress.hpp"

using narrate::ProgressDisplay;
using narrate::ProgressInfo;

TEST_CASE("progress line shows bar, percentage, chunks, elapsed time and ETA") {
  ProgressInfo info;
  info.chunksDone = 5;
  info.chunksTotal = 10;
  info.charsDone = 50;
  info.charsTotal = 100;
  info.elapsedSeconds = 10.0;
  CHECK(ProgressDisplay::formatLine(info, 10) ==
        "[#####-----]  50%  5/10 chunks  elapsed 00:10  ETA 00:10");
}

TEST_CASE("progress line at the start and the end") {
  ProgressInfo info;
  info.chunksTotal = 4;
  info.charsTotal = 40;
  CHECK(ProgressDisplay::formatLine(info, 4) ==
        "[----]   0%  0/4 chunks  elapsed 00:00  ETA --:--");

  info.chunksDone = 4;
  info.charsDone = 40;
  info.elapsedSeconds = 75.0;
  info.chunksFromCache = 2;
  CHECK(ProgressDisplay::formatLine(info, 4) ==
        "[####] 100%  4/4 chunks  elapsed 01:15  ETA 00:00  (2 cached)");
}

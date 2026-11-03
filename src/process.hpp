#pragma once

#include <string>
#include <vector>

#include "result.hpp"

namespace narrate {

struct ProcessResult {
  int exitCode = 0;
  std::string stderrText;  // captured standard error (truncated to 64 KiB)
};

// Runs `argv[0]` (looked up on PATH) with the given arguments, without a shell: arguments are
// passed as an array, so no quoting or escaping is involved. stdin and stdout are redirected to
// the null device. Supported on POSIX systems; returns an error on Windows.
Result<ProcessResult> runProcess(const std::vector<std::string>& argv);

}  // namespace narrate

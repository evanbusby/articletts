#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

#include "result.hpp"

namespace narrate {

struct FetchOptions {
  long timeoutSeconds = 30;         // whole transfer
  long connectTimeoutSeconds = 10;  // connection phase
  std::size_t maxBytes = 20u * 1024 * 1024;
};

// True for strings starting with http:// or https:// (case-insensitive).
bool looksLikeUrl(std::string_view s);

// Downloads a page with libcurl: follows redirects, sends a descriptive User-Agent, accepts
// compressed responses, enforces timeouts and the size limit, and rejects non-text content.
Result<std::string> fetchUrl(const std::string& url, const FetchOptions& options = {});

Result<std::string> readTextFile(const std::filesystem::path& path,
                                 std::size_t maxBytes = FetchOptions{}.maxBytes);

Result<std::string> readStdin(std::size_t maxBytes = FetchOptions{}.maxBytes);

}  // namespace narrate

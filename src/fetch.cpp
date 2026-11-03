#include "fetch.hpp"

#include <curl/curl.h>

#include <cerrno>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>

#include "textutil.hpp"

namespace narrate {
namespace {

// libcurl needs one-time global initialization; a function-local static does it exactly once.
struct CurlGlobal {
  CurlGlobal() { curl_global_init(CURL_GLOBAL_DEFAULT); }
  ~CurlGlobal() { curl_global_cleanup(); }
  CurlGlobal(const CurlGlobal&) = delete;
  CurlGlobal& operator=(const CurlGlobal&) = delete;
};

struct Sink {
  std::string data;
  std::size_t limit = 0;
  bool exceeded = false;
};

std::size_t writeCallback(char* ptr, std::size_t size, std::size_t count, void* userdata) {
  auto* sink = static_cast<Sink*>(userdata);
  const std::size_t bytes = size * count;
  if (sink->data.size() + bytes > sink->limit) {
    sink->exceeded = true;
    return 0;  // aborts the transfer
  }
  sink->data.append(ptr, bytes);
  return bytes;
}

bool isBinaryContentType(const std::string& type) {
  static const char* const kPrefixes[] = {"image/",          "audio/",
                                          "video/",          "application/pdf",
                                          "application/zip", "application/octet-stream"};
  for (const char* prefix : kPrefixes) {
    if (type.rfind(prefix, 0) == 0) return true;
  }
  return false;
}

std::string describeCurlFailure(CURLcode code, const char* detail) {
  std::string message = curl_easy_strerror(code);
  if (detail != nullptr && *detail != '\0') message = detail;
  switch (code) {
    case CURLE_COULDNT_RESOLVE_HOST:
      return message + ". Check the URL spelling and your internet connection.";
    case CURLE_COULDNT_CONNECT:
      return message + ". The server refused or could not be reached.";
    case CURLE_OPERATION_TIMEDOUT:
      return message + ". The server was too slow; try again later.";
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_PEER_FAILED_VERIFICATION:
      return message + ". The HTTPS handshake failed.";
    case CURLE_TOO_MANY_REDIRECTS:
      return message + ". The site redirected too many times.";
    default:
      return message;
  }
}

}  // namespace

bool looksLikeUrl(std::string_view s) {
  const std::string head = text::toLower(s.substr(0, 8));
  return head.rfind("http://", 0) == 0 || head.rfind("https://", 0) == 0;
}

Result<std::string> fetchUrl(const std::string& url, const FetchOptions& options) {
  static const CurlGlobal global;
  (void)global;

  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(),
                                                                   curl_easy_cleanup);
  if (!handle) return Error{"could not initialize libcurl"};

  Sink sink;
  sink.limit = options.maxBytes;
  char errorBuffer[CURL_ERROR_SIZE] = {0};

  CURL* h = handle.get();
  curl_easy_setopt(h, CURLOPT_URL, url.c_str());
  curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(h, CURLOPT_MAXREDIRS, 10L);
  curl_easy_setopt(h, CURLOPT_TIMEOUT, options.timeoutSeconds);
  curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, options.connectTimeoutSeconds);
  curl_easy_setopt(h, CURLOPT_USERAGENT, "Narrate/1.0 (article-to-audiobook tool; libcurl)");
  curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");
  curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(h, CURLOPT_ERRORBUFFER, errorBuffer);
  curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, &writeCallback);
  curl_easy_setopt(h, CURLOPT_WRITEDATA, &sink);
#if LIBCURL_VERSION_NUM >= 0x075500
  curl_easy_setopt(h, CURLOPT_PROTOCOLS_STR, "http,https");
  curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
  curl_easy_setopt(h, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
  curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif

  const CURLcode code = curl_easy_perform(h);
  if (sink.exceeded) {
    return Error{"The page is larger than the " + std::to_string(options.maxBytes / (1024 * 1024)) +
                 " MiB limit; refusing to download it."};
  }
  if (code != CURLE_OK) {
    return Error{"Could not download " + url + ": " + describeCurlFailure(code, errorBuffer)};
  }

  long status = 0;
  curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
  if (status >= 400) {
    return Error{"Could not download " + url + ": the server answered HTTP " +
                 std::to_string(status) + "."};
  }

  const char* contentType = nullptr;
  curl_easy_getinfo(h, CURLINFO_CONTENT_TYPE, &contentType);
  if (contentType != nullptr && isBinaryContentType(text::toLower(contentType))) {
    return Error{"The URL serves '" + std::string(contentType) +
                 "', not a web page or text document."};
  }
  return std::move(sink.data);
}

Result<std::string> readTextFile(const std::filesystem::path& path, std::size_t maxBytes) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return Error{"Cannot open '" + path.string() + "': " + std::strerror(errno) +
                 ". Is the path right? (URLs must start with http:// or https://)"};
  }
  std::string data;
  char buffer[65536];
  while (file.read(buffer, sizeof buffer) || file.gcount() > 0) {
    data.append(buffer, static_cast<std::size_t>(file.gcount()));
    if (data.size() > maxBytes) {
      return Error{"'" + path.string() + "' is larger than the size limit of " +
                   std::to_string(maxBytes / (1024 * 1024)) + " MiB."};
    }
  }
  return data;
}

Result<std::string> readStdin(std::size_t maxBytes) {
  std::string data;
  char buffer[65536];
  while (std::cin.read(buffer, sizeof buffer) || std::cin.gcount() > 0) {
    data.append(buffer, static_cast<std::size_t>(std::cin.gcount()));
    if (data.size() > maxBytes) {
      return Error{"Input on stdin is larger than the size limit of " +
                   std::to_string(maxBytes / (1024 * 1024)) + " MiB."};
    }
  }
  return data;
}

}  // namespace narrate

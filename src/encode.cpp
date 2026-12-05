#include "encode.hpp"

#include <cstdlib>
#include <fstream>
#include <system_error>
#include <utility>

#include "process.hpp"
#include "textutil.hpp"

namespace narrate {
namespace {

namespace fs = std::filesystem;

std::string escapeMetadataValue(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (const char c : value) {
    switch (c) {
      case '=':
      case ';':
      case '#':
      case '\\':
        out.push_back('\\');
        out.push_back(c);
        break;
      case '\n':
        out += "\\\n";
        break;
      case '\r':
        break;
      default:
        out.push_back(c);
    }
  }
  return out;
}

#ifdef _WIN32
constexpr char kPathSeparator = ';';
#else
constexpr char kPathSeparator = ':';
#endif

bool isExecutableFile(const fs::path& path) {
  std::error_code ec;
  if (!fs::is_regular_file(path, ec)) return false;
#ifdef _WIN32
  return true;
#else
  const auto perms = fs::status(path, ec).permissions();
  return !ec && (perms & (fs::perms::owner_exec | fs::perms::group_exec |
                          fs::perms::others_exec)) != fs::perms::none;
#endif
}

// Removes the temporary metadata file when the scope ends.
class ScopedFile {
 public:
  explicit ScopedFile(fs::path path) : path_(std::move(path)) {}
  ScopedFile(const ScopedFile&) = delete;
  ScopedFile& operator=(const ScopedFile&) = delete;
  ~ScopedFile() {
    std::error_code ec;
    fs::remove(path_, ec);
  }

 private:
  fs::path path_;
};

}  // namespace

std::optional<OutputFormat> formatFromPath(const fs::path& path) {
  const std::string ext = text::toLower(path.extension().string());
  if (ext == ".wav") return OutputFormat::Wav;
  if (ext == ".mp3") return OutputFormat::Mp3;
  if (ext == ".m4b") return OutputFormat::M4b;
  return std::nullopt;
}

std::string buildFfMetadata(const BookMetadata& metadata,
                            const std::vector<ChapterMark>& chapters) {
  std::string out = ";FFMETADATA1\n";
  if (!metadata.title.empty()) {
    out += "title=" + escapeMetadataValue(metadata.title) + "\n";
    out += "album=" + escapeMetadataValue(metadata.title) + "\n";
  }
  if (!metadata.author.empty()) {
    out += "artist=" + escapeMetadataValue(metadata.author) + "\n";
    out += "album_artist=" + escapeMetadataValue(metadata.author) + "\n";
  }
  out += "genre=Audiobook\n";
  for (const ChapterMark& chapter : chapters) {
    out += "\n[CHAPTER]\nTIMEBASE=1/1000\n";
    out += "START=" + std::to_string(chapter.startMs) + "\n";
    out += "END=" + std::to_string(chapter.endMs) + "\n";
    out += "title=" + escapeMetadataValue(chapter.title) + "\n";
  }
  return out;
}

std::optional<fs::path> findExecutable(const std::string& name, const std::string& pathVariable) {
  std::vector<std::string> directories;
  std::string current;
  for (const char c : pathVariable) {
    if (c == kPathSeparator) {
      directories.push_back(current);
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  directories.push_back(current);

  for (const std::string& dir : directories) {
    if (dir.empty()) continue;
    fs::path candidate = fs::path(dir) / name;
    if (isExecutableFile(candidate)) return candidate;
#ifdef _WIN32
    candidate += ".exe";
    if (isExecutableFile(candidate)) return candidate;
#endif
  }
  return std::nullopt;
}

std::optional<fs::path> findFfmpeg() {
  if (const char* override = std::getenv("NARRATE_FFMPEG")) {
    if (*override != '\0') {
      const fs::path candidate(override);
      if (isExecutableFile(candidate)) return candidate;
    }
  }
  const char* pathVariable = std::getenv("PATH");
  return findExecutable("ffmpeg", pathVariable != nullptr ? pathVariable : "");
}

std::vector<std::string> buildFfmpegArgs(const fs::path& ffmpeg, OutputFormat format,
                                         const fs::path& wavInput, const fs::path& metadataFile,
                                         const fs::path& output) {
  std::vector<std::string> args{ffmpeg.string(),
                                "-y",
                                "-hide_banner",
                                "-loglevel",
                                "error",
                                "-i",
                                wavInput.string(),
                                "-i",
                                metadataFile.string(),
                                "-map",
                                "0:a",
                                "-map_metadata",
                                "1",
                                "-map_chapters",
                                "1"};
  if (format == OutputFormat::Mp3) {
    for (const char* a : {"-c:a", "libmp3lame", "-q:a", "4", "-id3v2_version", "3", "-f", "mp3"}) {
      args.emplace_back(a);
    }
  } else {
    for (const char* a : {"-c:a", "aac", "-b:a", "64k", "-movflags", "+faststart", "-f", "ipod"}) {
      args.emplace_back(a);
    }
  }
  args.push_back(output.string());
  return args;
}

Result<void> encodeWithFfmpeg(const fs::path& ffmpeg, OutputFormat format, const fs::path& wavInput,
                              const fs::path& output, const BookMetadata& metadata,
                              const std::vector<ChapterMark>& chapters) {
  const fs::path metadataFile = wavInput.parent_path() / (wavInput.stem().string() + ".ffmetadata");
  {
    std::ofstream file(metadataFile, std::ios::binary | std::ios::trunc);
    if (!file) return Error{"cannot write '" + metadataFile.string() + "'"};
    file << buildFfMetadata(metadata, chapters);
    if (!file) return Error{"failed writing '" + metadataFile.string() + "'"};
  }
  const ScopedFile cleanup(metadataFile);

  const Result<ProcessResult> run =
      runProcess(buildFfmpegArgs(ffmpeg, format, wavInput, metadataFile, output));
  if (!run.ok()) return run.error();
  if (run.value().exitCode != 0) {
    std::string detail = text::trim(run.value().stderrText);
    if (detail.size() > 600) detail = detail.substr(detail.size() - 600);
    return Error{"ffmpeg failed (exit code " + std::to_string(run.value().exitCode) + ")" +
                 (detail.empty() ? "" : ": " + detail)};
  }
  return {};
}

}  // namespace narrate

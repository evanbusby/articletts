#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "audio.hpp"
#include "result.hpp"

namespace narrate {

enum class OutputFormat { Wav, Mp3, M4b };

// Chooses the format from the extension (.wav, .mp3, .m4b; case-insensitive).
std::optional<OutputFormat> formatFromPath(const std::filesystem::path& path);

struct BookMetadata {
  std::string title;
  std::string author;
};

// ffmetadata (the text file format ffmpeg reads with -f ffmetadata): global tags followed by one
// [CHAPTER] block per chapter, with millisecond timestamps. Values are escaped as the format
// requires ('=', ';', '#', '\' and newlines).
std::string buildFfMetadata(const BookMetadata& metadata, const std::vector<ChapterMark>& chapters);

// Finds `name` in the directories of `pathVariable` (the PATH syntax of this OS).
std::optional<std::filesystem::path> findExecutable(const std::string& name,
                                                    const std::string& pathVariable);

// $NARRATE_FFMPEG if set, otherwise "ffmpeg" on PATH.
std::optional<std::filesystem::path> findFfmpeg();

// Full argument vector (argv[0] included) for converting a WAV to MP3 or M4B with chapters.
std::vector<std::string> buildFfmpegArgs(const std::filesystem::path& ffmpeg, OutputFormat format,
                                         const std::filesystem::path& wavInput,
                                         const std::filesystem::path& metadataFile,
                                         const std::filesystem::path& output);

// Converts `wavInput` into `output` (MP3 or M4B) via ffmpeg, embedding metadata and chapters.
Result<void> encodeWithFfmpeg(const std::filesystem::path& ffmpeg, OutputFormat format,
                              const std::filesystem::path& wavInput,
                              const std::filesystem::path& output, const BookMetadata& metadata,
                              const std::vector<ChapterMark>& chapters);

}  // namespace narrate

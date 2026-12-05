#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "encode.hpp"
#include "test_util.hpp"

using namespace narrate;
namespace fs = std::filesystem;

TEST_CASE("ffmetadata contains escaped tags and millisecond chapter timestamps") {
  BookMetadata metadata;
  metadata.title = "My Book; Vol=1";
  metadata.author = "A. Author";
  const std::vector<ChapterMark> chapters{{"Intro", 0, 1500}, {"Two #2", 1500, 4000}};

  const std::string expected =
      ";FFMETADATA1\n"
      "title=My Book\\; Vol\\=1\n"
      "album=My Book\\; Vol\\=1\n"
      "artist=A. Author\n"
      "album_artist=A. Author\n"
      "genre=Audiobook\n"
      "\n"
      "[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=1500\ntitle=Intro\n"
      "\n"
      "[CHAPTER]\nTIMEBASE=1/1000\nSTART=1500\nEND=4000\ntitle=Two \\#2\n";
  CHECK(buildFfMetadata(metadata, chapters) == expected);
}

TEST_CASE("ffmetadata escapes backslashes and newlines, and omits empty tags") {
  BookMetadata metadata;
  const std::vector<ChapterMark> chapters{{"A\\B\nC", 0, 10}};
  const std::string out = buildFfMetadata(metadata, chapters);
  CHECK(out.find("title=A\\\\B\\\nC\n") != std::string::npos);
  CHECK(out.find("artist=") == std::string::npos);
  CHECK(out.rfind(";FFMETADATA1\n", 0) == 0);
}

TEST_CASE("formatFromPath recognizes the supported extensions") {
  CHECK(formatFromPath("book.wav") == OutputFormat::Wav);
  CHECK(formatFromPath("dir/book.MP3") == OutputFormat::Mp3);
  CHECK(formatFromPath("book.M4b") == OutputFormat::M4b);
  CHECK_FALSE(formatFromPath("book.ogg").has_value());
  CHECK_FALSE(formatFromPath("book").has_value());
}

TEST_CASE("ffmpeg arguments are an exec-style vector, never a shell string") {
  const fs::path output = "out dir/my \"book\"; rm -rf.m4b";
  const auto args = buildFfmpegArgs("/usr/bin/ffmpeg", OutputFormat::M4b, "/tmp/in put.wav",
                                    "/tmp/meta.txt", output);
  CHECK(args.front() == "/usr/bin/ffmpeg");
  CHECK(args.back() == output.string());  // one argument, spaces and quotes untouched
  CHECK(args[5] == "-i");
  CHECK(args[6] == "/tmp/in put.wav");

  const auto has = [&](const std::string& s) {
    return std::find(args.begin(), args.end(), s) != args.end();
  };
  CHECK(has("-map_chapters"));
  CHECK(has("aac"));
  CHECK(has("ipod"));
  CHECK_FALSE(has("libmp3lame"));

  const auto mp3 = buildFfmpegArgs("ffmpeg", OutputFormat::Mp3, "a.wav", "m.txt", "b.mp3");
  CHECK(std::find(mp3.begin(), mp3.end(), "libmp3lame") != mp3.end());
  CHECK(mp3.back() == "b.mp3");
}

#ifndef _WIN32
TEST_CASE("findExecutable searches the given PATH") {
  const testutil::TempDir dir;
  const fs::path tool = dir.path() / "faketool";
  {
    std::ofstream(tool) << "#!/bin/sh\n";
  }
  fs::permissions(tool, fs::perms::owner_all);
  const fs::path plain = dir.path() / "notexec";
  {
    std::ofstream(plain) << "data";
  }
  fs::permissions(plain, fs::perms::owner_read | fs::perms::owner_write);

  const std::string path = "/definitely/not/here:" + dir.path().string();
  const auto found = findExecutable("faketool", path);
  REQUIRE(found.has_value());
  CHECK(*found == tool);
  CHECK_FALSE(findExecutable("notexec", path).has_value());
  CHECK_FALSE(findExecutable("faketool", "/definitely/not/here").has_value());
  CHECK_FALSE(findExecutable("faketool", "").has_value());
}
#endif

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "document.hpp"

namespace narrate {

struct Chapter {
  std::string title;
  // True when the title is real text (a heading or the article title) that should be read aloud
  // at the start of the chapter; false for generated names such as "Part 2".
  bool announceTitle = false;
  std::vector<Block> blocks;

  std::size_t charCount() const {
    std::size_t total = 0;
    for (const Block& b : blocks) total += b.text.size();
    return total;
  }
};

struct ChapterOptions {
  // Used only when the document has no usable headings: longer documents are cut into parts of
  // roughly equal size at paragraph boundaries.
  std::size_t maxChapterChars = 30000;
};

// Splits at the shallowest heading level present (a leading level-1 heading is treated as the
// document title and does not start a chapter). Content before the first heading becomes the
// first chapter, named after the document title. Without headings the document is split by
// length. Chapters that end up empty are dropped.
std::vector<Chapter> splitChapters(const Document& doc, const ChapterOptions& options);

}  // namespace narrate

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace narrate {

enum class BlockKind { Heading, Paragraph };

// One structural unit of an article: a heading (level 1-6) or a paragraph (level 0).
struct Block {
  BlockKind kind = BlockKind::Paragraph;
  int level = 0;
  std::string text;
};

// The cleaned article, before any speech-specific processing.
struct Document {
  std::string title;
  std::vector<Block> blocks;

  std::size_t charCount() const {
    std::size_t total = 0;
    for (const Block& b : blocks) total += b.text.size();
    return total;
  }
};

}  // namespace narrate

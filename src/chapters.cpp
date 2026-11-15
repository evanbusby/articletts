#include "chapters.hpp"

#include <algorithm>
#include <limits>

namespace narrate {
namespace {

std::string leadTitle(const std::string& docTitle) {
  return docTitle.empty() ? "Introduction" : docTitle;
}

std::vector<Chapter> splitByLength(const std::string& docTitle, const std::vector<Block>& blocks,
                                   std::size_t maxChars) {
  std::size_t total = 0;
  for (const Block& b : blocks) total += b.text.size();

  const std::size_t limit = std::max<std::size_t>(maxChars, 1);
  const std::size_t parts = std::max<std::size_t>(1, (total + limit - 1) / limit);
  std::vector<Chapter> chapters;

  if (parts == 1) {
    Chapter chapter;
    chapter.title = docTitle.empty() ? "Article" : docTitle;
    chapter.announceTitle = !docTitle.empty();
    chapter.blocks = blocks;
    chapters.push_back(std::move(chapter));
    return chapters;
  }

  const std::size_t target = total / parts;
  Chapter current;
  std::size_t accumulated = 0;
  const auto startChapter = [&]() {
    current = Chapter{};
    const std::size_t index = chapters.size() + 1;
    const std::string label = "Part " + std::to_string(index);
    current.title = docTitle.empty() ? label : docTitle + ", " + label;
    current.announceTitle = index == 1 && !docTitle.empty();
    accumulated = 0;
  };
  startChapter();
  for (const Block& block : blocks) {
    current.blocks.push_back(block);
    accumulated += block.text.size();
    if (accumulated >= target && chapters.size() + 1 < parts) {
      chapters.push_back(std::move(current));
      startChapter();
    }
  }
  if (!current.blocks.empty()) chapters.push_back(std::move(current));
  return chapters;
}

}  // namespace

std::vector<Chapter> splitChapters(const Document& doc, const ChapterOptions& options) {
  std::string docTitle = doc.title;
  std::vector<Block> blocks = doc.blocks;

  // A leading level-1 heading names the document rather than starting a chapter.
  if (!blocks.empty() && blocks.front().kind == BlockKind::Heading && blocks.front().level == 1) {
    if (docTitle.empty()) docTitle = blocks.front().text;
    blocks.erase(blocks.begin());
  }

  int splitLevel = std::numeric_limits<int>::max();
  for (const Block& b : blocks) {
    if (b.kind == BlockKind::Heading) splitLevel = std::min(splitLevel, b.level);
  }

  if (splitLevel == std::numeric_limits<int>::max()) {
    return splitByLength(docTitle, blocks, options.maxChapterChars);
  }

  std::vector<Chapter> chapters;
  Chapter current;
  current.title = leadTitle(docTitle);
  current.announceTitle = !docTitle.empty();

  for (const Block& block : blocks) {
    if (block.kind == BlockKind::Heading && block.level == splitLevel) {
      if (!current.blocks.empty()) chapters.push_back(std::move(current));
      current = Chapter{};
      current.title = block.text;
      current.announceTitle = true;
      continue;
    }
    current.blocks.push_back(block);
  }
  if (!current.blocks.empty()) chapters.push_back(std::move(current));
  return chapters;
}

}  // namespace narrate

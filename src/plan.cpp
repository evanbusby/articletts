#include "plan.hpp"

#include "normalize.hpp"
#include "segment.hpp"

namespace narrate {
namespace {

// Headings have no final punctuation; add some so the engine pauses after them.
std::string withTerminalPunctuation(std::string s) {
  if (s.empty()) return s;
  const char last = s.back();
  if (last != '.' && last != '!' && last != '?' && last != ':' && last != ';') s.push_back('.');
  return s;
}

}  // namespace

std::size_t Plan::chunkCount() const {
  std::size_t total = 0;
  for (const PlannedChapter& chapter : chapters) total += chapter.chunks.size();
  return total;
}

std::size_t Plan::charCount() const {
  std::size_t total = 0;
  for (const PlannedChapter& chapter : chapters) {
    for (const PlannedChunk& chunk : chapter.chunks) total += chunk.text.size();
  }
  return total;
}

Plan buildPlan(const Document& doc, const PlanOptions& options) {
  Plan plan;
  plan.title = doc.title;

  for (const Chapter& chapter : splitChapters(doc, options.chapters)) {
    std::vector<std::string> paragraphs;
    if (chapter.announceTitle) {
      paragraphs.push_back(withTerminalPunctuation(normalizeForSpeech(chapter.title)));
    }
    for (const Block& block : chapter.blocks) {
      std::string spoken = normalizeForSpeech(block.text);
      if (block.kind == BlockKind::Heading) spoken = withTerminalPunctuation(std::move(spoken));
      if (!spoken.empty()) paragraphs.push_back(std::move(spoken));
    }

    PlannedChapter planned;
    planned.title = chapter.title;
    for (const std::string& paragraph : paragraphs) {
      const std::vector<std::string> chunks =
          packSentences(splitSentences(paragraph), options.maxChunkChars);
      for (std::size_t i = 0; i < chunks.size(); ++i) {
        const bool lastInParagraph = i + 1 == chunks.size();
        planned.chunks.push_back(
            PlannedChunk{chunks[i], lastInParagraph ? Pause::Paragraph : Pause::Sentence});
      }
    }
    if (planned.chunks.empty()) continue;
    planned.chunks.back().pauseAfter = Pause::Chapter;
    plan.chapters.push_back(std::move(planned));
  }
  return plan;
}

}  // namespace narrate

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "chapters.hpp"
#include "document.hpp"

namespace narrate {

// Silence that follows a chunk.
enum class Pause { Sentence, Paragraph, Chapter };

struct PlannedChunk {
  std::string text;  // normalized, ready for the TTS engine
  Pause pauseAfter = Pause::Sentence;
};

struct PlannedChapter {
  std::string title;
  std::vector<PlannedChunk> chunks;
};

// Everything the synthesizer needs: chapters, each an ordered list of speakable chunks.
struct Plan {
  std::string title;
  std::vector<PlannedChapter> chapters;

  std::size_t chunkCount() const;
  std::size_t charCount() const;
};

struct PlanOptions {
  std::size_t maxChunkChars = 400;
  ChapterOptions chapters;
};

// Document -> chapters -> normalized paragraphs -> sentences -> packed chunks. Chunks never span
// paragraphs, so Pause::Paragraph and Pause::Chapter always mark real boundaries.
Plan buildPlan(const Document& doc, const PlanOptions& options);

}  // namespace narrate

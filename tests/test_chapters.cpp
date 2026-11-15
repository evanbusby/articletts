#include <doctest/doctest.h>

#include <string>

#include "chapters.hpp"
#include "plan.hpp"

using namespace narrate;

namespace {

Block para(const std::string& text) {
  return Block{BlockKind::Paragraph, 0, text};
}
Block heading(int level, const std::string& text) {
  return Block{BlockKind::Heading, level, text};
}

}  // namespace

TEST_CASE("chapters split at the shallowest heading level") {
  Document doc;
  doc.title = "T";
  doc.blocks = {para("intro"),     heading(2, "One"), para("a"),         para("b"),
                heading(2, "Two"), para("c"),         heading(3, "Sub"), para("d")};

  const auto chapters = splitChapters(doc, ChapterOptions{});
  REQUIRE(chapters.size() == 3);
  CHECK(chapters[0].title == "T");
  CHECK(chapters[0].announceTitle);
  CHECK(chapters[0].blocks.size() == 1);
  CHECK(chapters[1].title == "One");
  CHECK(chapters[1].announceTitle);
  CHECK(chapters[1].blocks.size() == 2);
  CHECK(chapters[2].title == "Two");
  REQUIRE(chapters[2].blocks.size() == 3);
  CHECK(chapters[2].blocks[1].kind == BlockKind::Heading);  // deeper headings stay inside
}

TEST_CASE("a leading level-1 heading names the document instead of starting a chapter") {
  Document doc;
  doc.blocks = {heading(1, "Doc"), heading(2, "A"), para("x")};
  const auto chapters = splitChapters(doc, ChapterOptions{});
  REQUIRE(chapters.size() == 1);
  CHECK(chapters[0].title == "A");
}

TEST_CASE("content before the first heading is an introduction when the document is untitled") {
  Document doc;
  doc.blocks = {para("before"), heading(2, "A"), para("x")};
  const auto chapters = splitChapters(doc, ChapterOptions{});
  REQUIRE(chapters.size() == 2);
  CHECK(chapters[0].title == "Introduction");
  CHECK_FALSE(chapters[0].announceTitle);
}

TEST_CASE("documents without headings stay whole when short") {
  Document doc;
  doc.blocks = {para("one"), para("two")};
  const auto chapters = splitChapters(doc, ChapterOptions{});
  REQUIRE(chapters.size() == 1);
  CHECK(chapters[0].title == "Article");
  CHECK_FALSE(chapters[0].announceTitle);
  CHECK(chapters[0].blocks.size() == 2);
}

TEST_CASE("documents without headings are split by length at paragraph boundaries") {
  Document doc;
  for (int i = 0; i < 10; ++i) doc.blocks.push_back(para(std::string(1000, 'a')));
  ChapterOptions options;
  options.maxChapterChars = 3000;

  const auto chapters = splitChapters(doc, options);
  REQUIRE(chapters.size() == 4);
  std::size_t blocks = 0;
  for (std::size_t i = 0; i < chapters.size(); ++i) {
    CHECK(chapters[i].title == "Part " + std::to_string(i + 1));
    blocks += chapters[i].blocks.size();
  }
  CHECK(blocks == 10);
}

TEST_CASE("buildPlan creates chunks whose pauses mark paragraph and chapter boundaries") {
  Document doc;
  doc.title = "Title";
  doc.blocks = {para("First sentence here. Second sentence here."), para("Another paragraph."),
                heading(2, "Next"), para("Final words.")};
  PlanOptions options;
  options.maxChunkChars = 30;

  const Plan plan = buildPlan(doc, options);
  REQUIRE(plan.chapters.size() == 2);
  CHECK(plan.chapters[0].title == "Title");
  CHECK(plan.chapters[1].title == "Next");

  for (const PlannedChapter& chapter : plan.chapters) {
    REQUIRE_FALSE(chapter.chunks.empty());
    CHECK(chapter.chunks.back().pauseAfter == Pause::Chapter);
    for (const PlannedChunk& chunk : chapter.chunks) CHECK(chunk.text.size() <= 30);
  }
  // Chapter 0 speaks its title, then two paragraphs; sentences of paragraph one pack separately.
  const auto& first = plan.chapters[0].chunks;
  CHECK(first[0].text == "Title.");
  CHECK(first[0].pauseAfter == Pause::Paragraph);
  CHECK(first[1].pauseAfter == Pause::Sentence);
  CHECK(first[2].pauseAfter == Pause::Paragraph);
}

TEST_CASE("buildPlan drops chapters with nothing to say") {
  Document doc;
  doc.blocks = {para("Some text to read aloud."), heading(2, "Empty"), heading(2, "Real"),
                para("More text.")};
  const Plan plan = buildPlan(doc, PlanOptions{});
  REQUIRE(plan.chapters.size() == 2);
  CHECK(plan.chapters[1].title == "Real");
}

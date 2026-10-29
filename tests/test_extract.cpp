#include <doctest/doctest.h>

#include <string>

#include "extract.hpp"
#include "test_util.hpp"

using namespace narrate;

namespace {

std::string joinedText(const Document& doc) {
  std::string all;
  for (const Block& b : doc.blocks) all += b.text + "\n";
  return all;
}

bool contains(const std::string& haystack, const std::string& needle) {
  return haystack.find(needle) != std::string::npos;
}

}  // namespace

TEST_CASE("extractHtml keeps the article and drops navigation, ads, sidebars and footers") {
  const std::string html = R"(
<html><head><title>Big News | Daily Planet</title>
<script>var tracking = "SCRIPT SHOULD NOT APPEAR";</script></head>
<body>
<nav><a href="/">Home</a> <a href="/news">News</a></nav>
<div class="ad-slot">Buy our stuff now! Limited offer!</div>
<div class="content">
  <h1>Big News Today</h1>
  <p>The city council voted on Tuesday to approve a new park, which will open next spring,
     after months of debate among residents, planners, and local businesses.</p>
  <h2>Reaction</h2>
  <p>Residents were pleased, although some worried about parking, noise, and the long
     construction schedule that lies ahead for the neighborhood.</p>
</div>
<div class="sidebar"><p>Sign up for our newsletter to get daily updates in your inbox every morning.</p></div>
<footer>Copyright Daily Planet. All rights reserved.</footer>
</body></html>)";

  const Document doc = extractHtml(html);
  CHECK(doc.title == "Big News Today");
  REQUIRE(doc.blocks.size() == 3);
  CHECK(doc.blocks[0].kind == BlockKind::Paragraph);
  CHECK(contains(doc.blocks[0].text, "city council voted"));
  CHECK(doc.blocks[1].kind == BlockKind::Heading);
  CHECK(doc.blocks[1].level == 2);
  CHECK(doc.blocks[1].text == "Reaction");
  CHECK(doc.blocks[2].kind == BlockKind::Paragraph);

  const std::string all = joinedText(doc);
  CHECK_FALSE(contains(all, "Buy our stuff"));
  CHECK_FALSE(contains(all, "newsletter"));
  CHECK_FALSE(contains(all, "Copyright"));
  CHECK_FALSE(contains(all, "SCRIPT SHOULD NOT APPEAR"));
  CHECK_FALSE(contains(all, "Home"));
}

TEST_CASE("extractHtml handles a page without any headings") {
  const std::string html = R"(
<html><body><div id="main">
<p>First paragraph is long enough to count as real content for the scorer, honestly.</p>
<p>Second paragraph is also long enough, with commas, clauses, and more words to read.</p>
</div></body></html>)";

  const Document doc = extractHtml(html);
  CHECK(doc.title.empty());
  REQUIRE(doc.blocks.size() == 2);
  CHECK(doc.blocks[0].kind == BlockKind::Paragraph);
  CHECK(doc.blocks[1].kind == BlockKind::Paragraph);
}

TEST_CASE("extractHtml copes with messy markup: br breaks, unclosed tags, entities, comments") {
  const std::string html = R"(
<html><body><div>
<!-- a comment that must not be read -->
Plain text line one with enough words to count as content, truly.<br><br>
Second paragraph after a double break, with <b>bold</b> and <i>italic &amp; more</i> text.<br>
<p>Unclosed paragraph with an entity &mdash; and a very long run of text to pass the threshold ok
<p>Another unclosed paragraph that is also long enough to be scored by the heuristic, yes.
</div></body></html>)";

  const Document doc = extractHtml(html);
  REQUIRE(doc.blocks.size() == 4);
  CHECK(doc.blocks[0].text.rfind("Plain text line one", 0) == 0);
  CHECK(contains(doc.blocks[1].text, "with bold and italic & more text."));
  CHECK(contains(doc.blocks[2].text, "entity \xE2\x80\x94 and"));
  CHECK(contains(doc.blocks[3].text, "Another unclosed paragraph"));
  CHECK_FALSE(contains(joinedText(doc), "comment that must not"));
}

TEST_CASE("extractHtml prefers the headline over a site-name title") {
  const std::string html =
      "<html><head><title>Big News | Daily Planet</title></head><body><article>"
      "<h1>Big News</h1><p>A sufficiently long paragraph, with commas, so that the article is "
      "recognised as the main content of the page.</p></article></body></html>";
  const Document doc = extractHtml(html);
  CHECK(doc.title == "Big News");
  REQUIRE(doc.blocks.size() == 1);
}

TEST_CASE("extractHtml on the bundled sample article") {
  const std::string html =
      testutil::readText(std::string(NARRATE_EXAMPLES_DIR) + "/sample_article.html");
  REQUIRE_FALSE(html.empty());

  const Document doc = extractHtml(html);
  CHECK(doc.title == "The Quiet Revolution of Lighthouse Keeping");

  int h2 = 0;
  for (const Block& b : doc.blocks) {
    if (b.kind == BlockKind::Heading && b.level == 2) ++h2;
  }
  CHECK(h2 == 4);

  const std::string all = joinedText(doc);
  CHECK(contains(all, "fewer than 3%"));
  CHECK_FALSE(contains(all, "Advertisement"));
  CHECK_FALSE(contains(all, "Related stories"));
  CHECK_FALSE(contains(all, "Great piece"));
  CHECK_FALSE(contains(all, "All rights reserved"));
  CHECK_FALSE(contains(all, "dataLayer"));
}

TEST_CASE("extractMarkdown understands headings, lists, links, emphasis and code fences") {
  const std::string md =
      "# My Title\n\n"
      "Intro paragraph with **bold** and a [link](https://x.com).\n"
      "It wraps onto a second line.\n\n"
      "## Section One\n\n"
      "- item one\n"
      "- item two\n\n"
      "```cpp\nignored();\n```\n\n"
      "Last para with snake_case kept.\n";

  const Document doc = extractMarkdown(md);
  CHECK(doc.title == "My Title");
  REQUIRE(doc.blocks.size() == 5);
  CHECK(doc.blocks[0].text == "Intro paragraph with bold and a link. It wraps onto a second line.");
  CHECK(doc.blocks[1].kind == BlockKind::Heading);
  CHECK(doc.blocks[1].level == 2);
  CHECK(doc.blocks[2].text == "item one");
  CHECK(doc.blocks[3].text == "item two");
  CHECK(doc.blocks[4].text == "Last para with snake_case kept.");
}

TEST_CASE("extractMarkdown reads front matter titles") {
  const Document doc = extractMarkdown("---\ntitle: \"Hello There\"\n---\n\nBody text here.\n");
  CHECK(doc.title == "Hello There");
  REQUIRE(doc.blocks.size() == 1);
}

TEST_CASE("extractPlainText joins wrapped lines and detects chapter lines") {
  const Document doc =
      extractPlainText("Chapter 1\n\nFirst para line one\nstill first para.\n\nSecond para.\n");
  REQUIRE(doc.blocks.size() == 3);
  CHECK(doc.blocks[0].kind == BlockKind::Heading);
  CHECK(doc.blocks[0].text == "Chapter 1");
  CHECK(doc.blocks[1].text == "First para line one still first para.");
  CHECK(doc.blocks[2].text == "Second para.");
}

TEST_CASE("extractPlainText treats each line as a paragraph when there are no blank lines") {
  const Document doc = extractPlainText("Line one is here.\nLine two is here.\n");
  REQUIRE(doc.blocks.size() == 2);
  CHECK(doc.blocks[0].text == "Line one is here.");
  CHECK(doc.blocks[1].text == "Line two is here.");
}

TEST_CASE("extractPlainText does not mistake ordinary sentences for chapter headings") {
  const Document doc = extractPlainText("Part of the reason is cost.\n\nChapter and verse.\n");
  for (const Block& b : doc.blocks) CHECK(b.kind == BlockKind::Paragraph);
}

TEST_CASE("detectFormat uses extensions first, then content") {
  CHECK(detectFormat("<html><body>", "") == InputFormat::Html);
  CHECK(detectFormat("hello", "notes.md") == InputFormat::Markdown);
  CHECK(detectFormat("hello", "") == InputFormat::PlainText);
  CHECK(detectFormat("<p>hi</p>", "https://a.com/x.txt?y=1") == InputFormat::PlainText);
  CHECK(detectFormat("whatever", "page.HTML") == InputFormat::Html);
}

TEST_CASE("parseFormatName") {
  CHECK(parseFormatName("MD") == InputFormat::Markdown);
  CHECK(parseFormatName("text") == InputFormat::PlainText);
  CHECK_FALSE(parseFormatName("docx").has_value());
}

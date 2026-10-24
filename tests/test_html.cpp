#include <doctest/doctest.h>

#include "html.hpp"

using narrate::decodeEntities;
using narrate::HtmlNode;
using narrate::parseHtml;

TEST_CASE("decodeEntities handles named, numeric and unknown references") {
  CHECK(decodeEntities("Tom &amp; Jerry") == "Tom & Jerry");
  CHECK(decodeEntities("&#65;&#x42;") == "AB");
  CHECK(decodeEntities("&mdash;") == "\xE2\x80\x94");
  CHECK(decodeEntities("&unknown; & done") == "&unknown; & done");
  CHECK(decodeEntities("AT&T rocks") == "AT&T rocks");
}

TEST_CASE("parseHtml closes implied paragraphs and list items") {
  const auto root = parseHtml("<div><p>One<p>Two</div>");
  REQUIRE(root->children.size() == 1);
  const HtmlNode& div = *root->children[0];
  REQUIRE(div.children.size() == 2);
  CHECK(div.children[0]->tag == "p");
  CHECK(div.children[1]->tag == "p");

  const auto list = parseHtml("<ul><li>a<li>b<li>c</ul>");
  CHECK(list->children[0]->children.size() == 3);
}

TEST_CASE("parseHtml ignores unmatched end tags and unclosed elements") {
  const auto root = parseHtml("</span><div><b>bold</i></div><p>after");
  REQUIRE(root->children.size() == 2);
  CHECK(root->children[0]->tag == "div");
  CHECK(root->children[1]->tag == "p");
}

TEST_CASE("parseHtml keeps script content as raw text and skips comments") {
  const auto root = parseHtml("<!-- hi --><script>if (a<b) { x(); }</script><p>x</p>");
  REQUIRE(root->children.size() == 2);
  REQUIRE(root->children[0]->children.size() == 1);
  CHECK(root->children[0]->children[0]->text == "if (a<b) { x(); }");
  CHECK(root->children[1]->tag == "p");
}

TEST_CASE("parseHtml reads attributes in all quoting styles") {
  const auto root = parseHtml("<a href=\"/x?a=1&amp;b=2\" class='k l' data-x=7 hidden>t</a>");
  const HtmlNode& a = *root->children[0];
  REQUIRE(a.attr("href") != nullptr);
  CHECK(*a.attr("href") == "/x?a=1&b=2");
  CHECK(*a.attr("class") == "k l");
  CHECK(*a.attr("data-x") == "7");
  CHECK(a.attr("hidden") != nullptr);
  CHECK(a.attr("missing") == nullptr);
}

TEST_CASE("parseHtml survives garbage and very deep nesting") {
  std::string deep;
  for (int i = 0; i < 5000; ++i) deep += "<div>";
  deep += "text";
  CHECK(parseHtml(deep) != nullptr);
  CHECK(parseHtml("<<<>>> <a <b = ' unterminated") != nullptr);
  CHECK(parseHtml("") != nullptr);
}

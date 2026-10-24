#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace narrate {

// A node of the lenient DOM built by parseHtml. Text nodes have an empty `tag`.
struct HtmlNode {
  std::string tag;   // lower-case element name; empty for text nodes
  std::string text;  // decoded character data (text nodes only)
  std::vector<std::pair<std::string, std::string>> attrs;
  std::vector<std::unique_ptr<HtmlNode>> children;
  HtmlNode* parent = nullptr;

  bool isText() const { return tag.empty(); }
  const std::string* attr(std::string_view name) const;
};

// Decodes named (common subset) and numeric character references into UTF-8.
std::string decodeEntities(std::string_view in);

// Builds a DOM from possibly broken HTML. Never fails: unknown constructs are skipped,
// unmatched end tags are ignored, unclosed elements are closed at end of input.
// The returned root has the synthetic tag "#document".
std::unique_ptr<HtmlNode> parseHtml(std::string_view html);

}  // namespace narrate

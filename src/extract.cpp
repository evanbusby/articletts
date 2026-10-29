#include "extract.hpp"

#include <algorithm>
#include <iterator>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "html.hpp"
#include "textutil.hpp"

namespace narrate {
namespace {

using text::collapseWhitespace;
using text::hasAlnum;
using text::isAlnum;
using text::isDigit;
using text::isSpace;
using text::toLower;
using text::trim;

// ---------------------------------------------------------------------------------------------
// HTML helpers
// ---------------------------------------------------------------------------------------------

int headingLevel(const std::string& tag) {
  if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') return tag[1] - '0';
  return 0;
}

bool isBlockTag(const std::string& tag) {
  static const std::unordered_set<std::string> kBlocks{
      "p",          "div",      "section",    "article", "main",    "ul",      "ol",      "li",
      "blockquote", "pre",      "table",      "tr",      "td",      "th",      "dl",      "dt",
      "dd",         "figure",   "figcaption", "header",  "address", "details", "summary", "body",
      "html",       "fieldset", "thead",      "tbody",   "tfoot",   "caption", "center"};
  return kBlocks.count(tag) > 0;
}

bool isJunkTag(const std::string& tag) {
  static const std::unordered_set<std::string> kJunk{
      "script", "style", "noscript", "template", "iframe", "svg",    "canvas", "object",
      "embed",  "nav",   "footer",   "aside",    "select", "button", "input",  "textarea",
      "dialog", "audio", "video",    "map",      "head",   "menu",   "link",   "meta"};
  return kJunk.count(tag) > 0;
}

bool isProtectedTag(const std::string& tag) {
  return tag == "body" || tag == "html" || tag == "article" || tag == "main";
}

const std::unordered_set<std::string>& negativeTokens() {
  static const std::unordered_set<std::string> kTokens{
      "comment",       "comments",     "sidebar",     "ad",        "ads",     "advert",
      "advertisement", "promo",        "promoted",    "share",     "sharing", "social",
      "related",       "newsletter",   "cookie",      "cookies",   "popup",   "modal",
      "menu",          "breadcrumb",   "breadcrumbs", "footer",    "nav",     "navigation",
      "subscribe",     "subscription", "sponsor",     "sponsored", "banner",  "masthead",
      "toolbar",       "widget",       "paywall"};
  return kTokens;
}

const std::unordered_set<std::string>& positiveTokens() {
  static const std::unordered_set<std::string> kTokens{"article", "content", "main",
                                                       "body",    "story",   "entry"};
  return kTokens;
}

std::vector<std::string> classIdTokens(const HtmlNode& node) {
  std::string joined;
  if (const std::string* cls = node.attr("class")) joined += *cls;
  joined += ' ';
  if (const std::string* id = node.attr("id")) joined += *id;
  std::vector<std::string> tokens;
  std::string current;
  for (const char c : joined) {
    if (isAlnum(c)) {
      current.push_back(text::toLowerChar(c));
    } else if (!current.empty()) {
      tokens.push_back(std::move(current));
      current.clear();
    }
  }
  if (!current.empty()) tokens.push_back(std::move(current));
  return tokens;
}

bool looksLikeBoilerplateClass(const HtmlNode& node) {
  bool negative = false;
  bool positive = false;
  for (const std::string& token : classIdTokens(node)) {
    negative = negative || negativeTokens().count(token) > 0;
    positive = positive || positiveTokens().count(token) > 0;
  }
  return negative && !positive;
}

bool isHidden(const HtmlNode& node) {
  if (node.attr("hidden") != nullptr) return true;
  if (const std::string* aria = node.attr("aria-hidden")) {
    if (*aria == "true") return true;
  }
  if (const std::string* style = node.attr("style")) {
    std::string compact;
    for (const char c : toLower(*style)) {
      if (!isSpace(c)) compact.push_back(c);
    }
    if (compact.find("display:none") != std::string::npos) return true;
  }
  return false;
}

std::size_t approxTextLength(const HtmlNode& node) {
  if (node.isText()) return node.text.size();
  std::size_t total = 0;
  for (const auto& child : node.children) total += approxTextLength(*child);
  return total;
}

bool shouldRemove(const HtmlNode& node, bool insideArticle) {
  if (isJunkTag(node.tag)) return true;
  if (node.tag == "header" && !insideArticle) return true;
  // Some CMSs wrap the whole page in a <form>; only drop small ones.
  if (node.tag == "form") return approxTextLength(node) < 1500;
  if (isHidden(node)) return true;
  if (isProtectedTag(node.tag)) return false;
  return looksLikeBoilerplateClass(node);
}

void prune(HtmlNode& node, bool insideArticle) {
  auto& kids = node.children;
  kids.erase(std::remove_if(kids.begin(), kids.end(),
                            [&](const std::unique_ptr<HtmlNode>& child) {
                              return !child->isText() && shouldRemove(*child, insideArticle);
                            }),
             kids.end());
  for (const auto& child : kids) {
    if (child->isText()) continue;
    prune(*child, insideArticle || child->tag == "article" || child->tag == "main");
  }
}

const HtmlNode* findFirst(const HtmlNode& node, const std::string& tag) {
  if (node.tag == tag) return &node;
  for (const auto& child : node.children) {
    if (const HtmlNode* found = findFirst(*child, tag)) return found;
  }
  return nullptr;
}

void appendTextContent(const HtmlNode& node, std::string& out) {
  if (node.isText()) {
    out += node.text;
    return;
  }
  if (node.tag == "br") out.push_back(' ');
  for (const auto& child : node.children) appendTextContent(*child, out);
}

std::string textContent(const HtmlNode& node) {
  std::string out;
  appendTextContent(node, out);
  return collapseWhitespace(out);
}

std::string findMetaTitle(const HtmlNode& node) {
  if (node.tag == "meta") {
    const std::string* property = node.attr("property");
    const std::string* name = node.attr("name");
    const std::string* content = node.attr("content");
    const bool isTitle = (property != nullptr && *property == "og:title") ||
                         (name != nullptr && *name == "twitter:title");
    if (isTitle && content != nullptr) return collapseWhitespace(*content);
  }
  for (const auto& child : node.children) {
    std::string found = findMetaTitle(*child);
    if (!found.empty()) return found;
  }
  return {};
}

// "Headline | Site Name" -> "Headline". Keeps the longest segment, which is almost always the
// headline rather than the site name.
std::string cleanTitle(const std::string& raw) {
  static const char* const kSeparators[] = {" | ", " \xE2\x80\x94 ", " \xE2\x80\x93 ",
                                            " - ", " :: ",           " \xC2\xBB "};
  std::vector<std::string> parts{collapseWhitespace(raw)};
  for (const char* sep : kSeparators) {
    std::vector<std::string> next;
    for (const std::string& part : parts) {
      std::size_t start = 0;
      std::size_t found;
      while ((found = part.find(sep, start)) != std::string::npos) {
        next.push_back(part.substr(start, found - start));
        start = found + std::char_traits<char>::length(sep);
      }
      next.push_back(part.substr(start));
    }
    parts = std::move(next);
  }
  std::string best;
  for (const std::string& part : parts) {
    if (part.size() > best.size()) best = part;
  }
  return trim(best);
}

bool titlesSimilar(const std::string& a, const std::string& b) {
  const std::string la = toLower(a);
  const std::string lb = toLower(b);
  if (la.empty() || lb.empty()) return false;
  return la == lb || la.find(lb) != std::string::npos || lb.find(la) != std::string::npos;
}

// ---------------------------------------------------------------------------------------------
// Content scoring
// ---------------------------------------------------------------------------------------------

struct Stats {
  std::size_t textLen = 0;  // non-whitespace characters
  std::size_t linkLen = 0;  // of which inside <a>
};

using StatsMap = std::unordered_map<const HtmlNode*, Stats>;

Stats computeStats(const HtmlNode& node, bool inLink, StatsMap& map) {
  Stats stats;
  if (node.isText()) {
    for (const char c : node.text) {
      if (!isSpace(c)) ++stats.textLen;
    }
    if (inLink) stats.linkLen = stats.textLen;
    return stats;
  }
  const bool childInLink = inLink || node.tag == "a";
  for (const auto& child : node.children) {
    const Stats childStats = computeStats(*child, childInLink, map);
    stats.textLen += childStats.textLen;
    stats.linkLen += childStats.linkLen;
  }
  map[&node] = stats;
  return stats;
}

double linkDensity(const HtmlNode& node, const StatsMap& stats) {
  const auto it = stats.find(&node);
  if (it == stats.end() || it->second.textLen == 0) return 0.0;
  return static_cast<double>(it->second.linkLen) / static_cast<double>(it->second.textLen);
}

double baseScore(const HtmlNode& node) {
  if (node.tag == "article") return 5.0;
  if (node.tag == "main") return 3.0;
  if (node.tag == "blockquote" || node.tag == "ul" || node.tag == "ol" || node.tag == "dl") {
    return -3.0;
  }
  return 0.0;
}

class Scorer {
 public:
  void add(const HtmlNode* node, double value) {
    const auto inserted = scores_.try_emplace(node, baseScore(*node));
    if (inserted.second) order_.push_back(node);
    inserted.first->second += value;
  }

  double score(const HtmlNode* node) const {
    const auto it = scores_.find(node);
    return it == scores_.end() ? 0.0 : it->second;
  }

  const std::vector<const HtmlNode*>& order() const { return order_; }

 private:
  std::unordered_map<const HtmlNode*, double> scores_;
  std::vector<const HtmlNode*> order_;
};

std::size_t directTextLength(const HtmlNode& node) {
  std::size_t total = 0;
  for (const auto& child : node.children) {
    if (!child->isText()) continue;
    for (const char c : child->text) {
      if (!isSpace(c)) ++total;
    }
  }
  return total;
}

bool hasBlockChild(const HtmlNode& node) {
  for (const auto& child : node.children) {
    if (!child->isText() && (isBlockTag(child->tag) || headingLevel(child->tag) > 0)) return true;
  }
  return false;
}

void scoreParagraphs(const HtmlNode& node, Scorer& scorer) {
  for (const auto& child : node.children) {
    if (child->isText()) continue;
    const HtmlNode& el = *child;
    const bool paragraph = el.tag == "p" || el.tag == "pre";
    const bool textDiv = !paragraph && (el.tag == "div" || el.tag == "section" || el.tag == "td") &&
                         !hasBlockChild(el) && directTextLength(el) >= 80;
    if (paragraph || textDiv) {
      const std::string content = textContent(el);
      if (content.size() >= 25) {
        const double commas = static_cast<double>(std::count(content.begin(), content.end(), ','));
        const double lengthBonus = std::min(static_cast<double>(content.size()) / 100.0, 3.0);
        const double value = 1.0 + commas + lengthBonus;
        if (textDiv) scorer.add(&el, value);
        scorer.add(&node, value);
        if (node.parent != nullptr) scorer.add(node.parent, value / 2.0);
      }
    }
    scoreParagraphs(el, scorer);
  }
}

const HtmlNode* pickContainer(const HtmlNode& root, const StatsMap& stats) {
  Scorer scorer;
  scoreParagraphs(root, scorer);

  const HtmlNode* best = nullptr;
  double bestScore = 0.0;
  for (const HtmlNode* candidate : scorer.order()) {
    const double adjusted = scorer.score(candidate) * (1.0 - linkDensity(*candidate, stats));
    if (adjusted > bestScore) {
      bestScore = adjusted;
      best = candidate;
    }
  }
  if (best == nullptr) {
    const HtmlNode* body = findFirst(root, "body");
    return body != nullptr ? body : &root;
  }

  // The article body is often split across sibling containers; climb while the parent is nearly
  // as good as the child.
  for (;;) {
    const HtmlNode* parent = best->parent;
    if (parent == nullptr || parent->tag == "body" || parent->tag == "html" ||
        parent->tag == "#document") {
      break;
    }
    const double parentScore = scorer.score(parent) * (1.0 - linkDensity(*parent, stats));
    if (parentScore < bestScore * 0.75) break;
    best = parent;
    bestScore = std::max(bestScore, parentScore);
  }
  return best;
}

// ---------------------------------------------------------------------------------------------
// Block collection
// ---------------------------------------------------------------------------------------------

class BlockCollector {
 public:
  std::vector<Block> run(const HtmlNode& container) {
    walk(container);
    flush();
    return std::move(blocks_);
  }

 private:
  void walk(const HtmlNode& node) {
    for (const auto& child : node.children) {
      if (child->isText()) {
        addText(child->text);
        continue;
      }
      const std::string& tag = child->tag;
      if (tag == "br") {
        ++lineBreaks_;
        if (lineBreaks_ >= 2) {
          flush();
        } else {
          buffer_.push_back(' ');
        }
        continue;
      }
      const int level = headingLevel(tag);
      if (level > 0) {
        flush();
        std::string heading = textContent(*child);
        if (hasAlnum(heading)) blocks_.push_back(Block{BlockKind::Heading, level, heading});
        continue;
      }
      if (tag == "hr") {
        flush();
        continue;
      }
      if (isBlockTag(tag)) {
        flush();
        walk(*child);
        flush();
        continue;
      }
      walk(*child);
    }
  }

  void addText(const std::string& value) {
    buffer_ += value;
    for (const char c : value) {
      if (!isSpace(c)) {
        lineBreaks_ = 0;
        break;
      }
    }
  }

  void flush() {
    std::string paragraph = collapseWhitespace(buffer_);
    buffer_.clear();
    lineBreaks_ = 0;
    if (hasAlnum(paragraph))
      blocks_.push_back(Block{BlockKind::Paragraph, 0, std::move(paragraph)});
  }

  std::vector<Block> blocks_;
  std::string buffer_;
  int lineBreaks_ = 0;
};

// Moves a leading level-1 heading into the document title when it repeats the title.
void adoptLeadingTitle(Document& doc) {
  if (doc.blocks.empty()) return;
  const Block& first = doc.blocks.front();
  if (first.kind != BlockKind::Heading || first.level != 1) return;
  if (doc.title.empty()) {
    doc.title = first.text;
    doc.blocks.erase(doc.blocks.begin());
  } else if (titlesSimilar(doc.title, first.text)) {
    doc.blocks.erase(doc.blocks.begin());
  }
}

// ---------------------------------------------------------------------------------------------
// Markdown helpers
// ---------------------------------------------------------------------------------------------

std::vector<std::string> splitLines(std::string_view s) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start <= s.size()) {
    std::size_t end = s.find('\n', start);
    if (end == std::string_view::npos) end = s.size();
    std::string line(s.substr(start, end - start));
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(std::move(line));
    start = end + 1;
  }
  return lines;
}

std::string stripInlineMarkdown(const std::string& in) {
  std::string out;
  const std::size_t n = in.size();
  for (std::size_t i = 0; i < n;) {
    const char c = in[i];
    if (c == '\\' && i + 1 < n && !isAlnum(in[i + 1]) && !isSpace(in[i + 1])) {
      out.push_back(in[i + 1]);
      i += 2;
      continue;
    }
    if (c == '!' && i + 1 < n && in[i + 1] == '[') {
      const std::size_t close = in.find(']', i + 2);
      if (close != std::string::npos && close + 1 < n && in[close + 1] == '(') {
        const std::size_t paren = in.find(')', close + 2);
        if (paren != std::string::npos) {
          i = paren + 1;
          continue;
        }
      }
    }
    if (c == '[') {
      const std::size_t close = in.find(']', i + 1);
      if (close != std::string::npos) {
        const std::string label = in.substr(i + 1, close - i - 1);
        if (!label.empty() && label[0] == '^') {
          i = close + 1;
          continue;
        }
        if (close + 1 < n && in[close + 1] == '(') {
          const std::size_t paren = in.find(')', close + 2);
          if (paren != std::string::npos) {
            out += stripInlineMarkdown(label);
            i = paren + 1;
            continue;
          }
        }
        if (close + 1 < n && in[close + 1] == '[') {
          const std::size_t refClose = in.find(']', close + 2);
          if (refClose != std::string::npos) {
            out += stripInlineMarkdown(label);
            i = refClose + 1;
            continue;
          }
        }
      }
    }
    if (c == '<' && i + 1 < n && (isAlnum(in[i + 1]) || in[i + 1] == '/' || in[i + 1] == '!')) {
      const std::size_t close = in.find('>', i + 1);
      if (close != std::string::npos) {
        i = close + 1;
        continue;
      }
    }
    if (c == '*' || c == '`' || c == '~') {
      ++i;
      continue;
    }
    if (c == '_') {
      const bool prevWord = i > 0 && isAlnum(in[i - 1]);
      const bool nextWord = i + 1 < n && isAlnum(in[i + 1]);
      if (!(prevWord && nextWord)) {
        ++i;
        continue;
      }
    }
    out.push_back(c);
    ++i;
  }
  return out;
}

bool allOf(const std::string& s, const char* allowed) {
  return !s.empty() && s.find_first_not_of(allowed) == std::string::npos;
}

bool isHorizontalRule(const std::string& line) {
  if (!allOf(line, "-*_ ")) return false;
  std::size_t markers = 0;
  char kind = 0;
  for (const char c : line) {
    if (c == ' ') continue;
    if (kind == 0) kind = c;
    if (c != kind) return false;
    ++markers;
  }
  return markers >= 3;
}

// Returns the text after a list marker ("- ", "* ", "+ ", "1. ", "2) "), if present.
std::optional<std::string> stripListMarker(const std::string& line) {
  if (line.size() >= 2 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ') {
    return trim(line.substr(2));
  }
  std::size_t i = 0;
  while (i < line.size() && isDigit(line[i])) ++i;
  if (i > 0 && i + 1 < line.size() && (line[i] == '.' || line[i] == ')') && line[i + 1] == ' ') {
    return trim(line.substr(i + 2));
  }
  return std::nullopt;
}

// ---------------------------------------------------------------------------------------------
// Plain-text helpers
// ---------------------------------------------------------------------------------------------

bool isChapterToken(const std::string& token) {
  static const std::unordered_set<std::string> kWords{
      "one",     "two",     "three",     "four",     "five",     "six",      "seven",
      "eight",   "nine",    "ten",       "eleven",   "twelve",   "thirteen", "fourteen",
      "fifteen", "sixteen", "seventeen", "eighteen", "nineteen", "twenty"};
  if (token.empty()) return false;
  if (allOf(token, "0123456789")) return true;
  if (allOf(token, "ivxlcIVXLC")) return true;
  std::string word = toLower(token);
  while (!word.empty() && !text::isAlpha(word.back())) word.pop_back();
  return kWords.count(word) > 0;
}

bool looksLikeChapterLine(const std::string& line) {
  if (line.empty() || line.size() > 80) return false;
  const std::string lower = toLower(line);
  static const char* const kStandalone[] = {"prologue",   "epilogue",  "preface", "introduction",
                                            "conclusion", "afterword", "foreword"};
  for (const char* word : kStandalone) {
    if (lower == word) return true;
  }
  static const char* const kPrefixes[] = {"chapter ", "part ", "book "};
  for (const char* prefix : kPrefixes) {
    if (lower.rfind(prefix, 0) != 0) continue;
    const std::string rest = line.substr(std::char_traits<char>::length(prefix));
    const std::size_t end = rest.find_first_of(" .:-");
    return isChapterToken(rest.substr(0, end));
  }
  return false;
}

}  // namespace

// -------------------------------------------------------------------------------------------------
// Public API
// -------------------------------------------------------------------------------------------------

std::optional<InputFormat> parseFormatName(std::string_view name) {
  const std::string lower = toLower(name);
  if (lower == "auto") return InputFormat::Auto;
  if (lower == "html") return InputFormat::Html;
  if (lower == "markdown" || lower == "md") return InputFormat::Markdown;
  if (lower == "text" || lower == "txt" || lower == "plain") return InputFormat::PlainText;
  return std::nullopt;
}

InputFormat detectFormat(std::string_view content, std::string_view nameHint) {
  std::string hint = toLower(nameHint);
  const std::size_t cut = hint.find_first_of("?#");
  if (cut != std::string::npos) hint.resize(cut);
  const auto hasExt = [&](const char* ext) {
    const std::string e(ext);
    return hint.size() >= e.size() && hint.compare(hint.size() - e.size(), e.size(), e) == 0;
  };
  if (hasExt(".md") || hasExt(".markdown")) return InputFormat::Markdown;
  if (hasExt(".txt")) return InputFormat::PlainText;
  if (hasExt(".html") || hasExt(".htm") || hasExt(".xhtml")) return InputFormat::Html;

  const std::string head = toLower(content.substr(0, 4096));
  static const char* const kMarkers[] = {"<!doctype html", "<html", "<body", "<head", "<article",
                                         "<div",           "<p>",   "<p ",   "<h1",   "<h2"};
  for (const char* marker : kMarkers) {
    if (head.find(marker) != std::string::npos) return InputFormat::Html;
  }
  return InputFormat::PlainText;
}

Document extractHtml(std::string_view html) {
  const std::unique_ptr<HtmlNode> root = parseHtml(html);

  const std::string metaTitle = cleanTitle(findMetaTitle(*root));
  std::string pageTitle;
  if (const HtmlNode* titleNode = findFirst(*root, "title")) {
    pageTitle = cleanTitle(textContent(*titleNode));
  }

  prune(*root, false);
  StatsMap stats;
  computeStats(*root, false, stats);
  const HtmlNode* container = pickContainer(*root, stats);

  // Title priority: og:title, then the article's own leading <h1>, then the <title> element
  // (which usually carries the site name too, so it is the least reliable).
  Document doc;
  doc.title = metaTitle;
  doc.blocks = BlockCollector().run(*container);
  adoptLeadingTitle(doc);
  if (doc.title.empty()) doc.title = pageTitle;
  return doc;
}

Document extractMarkdown(std::string_view markdown) {
  std::vector<std::string> lines = splitLines(markdown);
  Document doc;
  std::size_t first = 0;

  if (!lines.empty() && trim(lines[0]) == "---") {
    for (std::size_t i = 1; i < lines.size(); ++i) {
      const std::string line = trim(lines[i]);
      if (line == "---" || line == "...") {
        first = i + 1;
        break;
      }
      if (line.rfind("title:", 0) == 0) {
        std::string value = trim(line.substr(6));
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
            value.back() == value.front()) {
          value = value.substr(1, value.size() - 2);
        }
        doc.title = value;
      }
    }
  }

  std::string paragraph;
  bool inFence = false;
  const auto flushParagraph = [&]() {
    std::string cleaned = collapseWhitespace(stripInlineMarkdown(paragraph));
    paragraph.clear();
    if (hasAlnum(cleaned)) doc.blocks.push_back(Block{BlockKind::Paragraph, 0, std::move(cleaned)});
  };
  const auto pushHeading = [&](int level, const std::string& raw) {
    std::string cleaned = collapseWhitespace(stripInlineMarkdown(raw));
    if (hasAlnum(cleaned))
      doc.blocks.push_back(Block{BlockKind::Heading, level, std::move(cleaned)});
  };

  for (std::size_t i = first; i < lines.size(); ++i) {
    std::string line = trim(lines[i]);
    if (line.rfind("```", 0) == 0 || line.rfind("~~~", 0) == 0) {
      flushParagraph();
      inFence = !inFence;
      continue;
    }
    if (inFence) continue;
    while (!line.empty() && line[0] == '>') line = trim(line.substr(1));
    if (line.empty()) {
      flushParagraph();
      continue;
    }

    std::size_t hashes = 0;
    while (hashes < line.size() && line[hashes] == '#') ++hashes;
    if (hashes >= 1 && hashes <= 6 && (hashes == line.size() || line[hashes] == ' ')) {
      flushParagraph();
      std::string heading = trim(line.substr(hashes));
      while (!heading.empty() && heading.back() == '#') heading.pop_back();
      pushHeading(static_cast<int>(hashes), trim(heading));
      continue;
    }

    if (!paragraph.empty() && line.size() >= 2 && allOf(line, "=")) {
      pushHeading(1, paragraph);
      paragraph.clear();
      continue;
    }
    if (!paragraph.empty() && line.size() >= 2 && allOf(line, "-")) {
      pushHeading(2, paragraph);
      paragraph.clear();
      continue;
    }
    if (isHorizontalRule(line)) {
      flushParagraph();
      continue;
    }

    if (line[0] == '|') {
      flushParagraph();
      if (!allOf(line, "|-: ")) {
        paragraph = text::replaceAll(line, "|", ", ");
        flushParagraph();
      }
      continue;
    }

    if (const std::optional<std::string> item = stripListMarker(line)) {
      flushParagraph();
      paragraph = *item;
      continue;
    }

    if (!paragraph.empty()) paragraph.push_back(' ');
    paragraph += line;
  }
  flushParagraph();

  adoptLeadingTitle(doc);
  return doc;
}

Document extractPlainText(std::string_view input) {
  const std::vector<std::string> lines = splitLines(input);
  const auto isBlank = [](const std::string& l) { return trim(l).empty(); };
  const auto firstText = std::find_if_not(lines.begin(), lines.end(), isBlank);
  const auto lastText = std::find_if_not(lines.rbegin(), lines.rend(), isBlank).base();
  const bool multiline = firstText != lines.end() && std::distance(firstText, lastText) > 1;
  const bool hasBlankLines = multiline && std::any_of(firstText, lastText, isBlank);

  Document doc;
  std::string paragraph;
  const auto flushParagraph = [&]() {
    std::string cleaned = collapseWhitespace(paragraph);
    paragraph.clear();
    if (hasAlnum(cleaned)) doc.blocks.push_back(Block{BlockKind::Paragraph, 0, std::move(cleaned)});
  };

  for (const std::string& raw : lines) {
    const std::string line = trim(raw);
    if (line.empty()) {
      flushParagraph();
      continue;
    }
    if (looksLikeChapterLine(line)) {
      flushParagraph();
      doc.blocks.push_back(Block{BlockKind::Heading, 2, line});
      continue;
    }
    if (!paragraph.empty()) paragraph.push_back(' ');
    paragraph += line;
    // Without any blank lines, each line is its own paragraph (typical of copy-pasted text).
    if (!hasBlankLines && multiline) flushParagraph();
  }
  flushParagraph();
  return doc;
}

Document extractDocument(std::string_view content, InputFormat format, std::string_view nameHint) {
  const InputFormat actual = format == InputFormat::Auto ? detectFormat(content, nameHint) : format;
  switch (actual) {
    case InputFormat::Html:
      return extractHtml(content);
    case InputFormat::Markdown:
      return extractMarkdown(content);
    case InputFormat::PlainText:
    case InputFormat::Auto:
      break;
  }
  return extractPlainText(content);
}

}  // namespace narrate

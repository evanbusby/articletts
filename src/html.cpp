#include "html.hpp"

#include <cstdlib>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "textutil.hpp"

namespace narrate {

const std::string* HtmlNode::attr(std::string_view name) const {
  for (const auto& kv : attrs) {
    if (kv.first == name) return &kv.second;
  }
  return nullptr;
}

namespace {

using text::isAlpha;
using text::isSpace;
using text::toLower;

constexpr std::size_t kMaxDepth = 256;

bool isVoidTag(const std::string& tag) {
  static const std::unordered_set<std::string> kVoid{"area",  "base",   "br",    "col",  "embed",
                                                     "hr",    "img",    "input", "link", "meta",
                                                     "param", "source", "track", "wbr"};
  return kVoid.count(tag) > 0;
}

bool isRawTextTag(const std::string& tag) {
  return tag == "script" || tag == "style" || tag == "textarea" || tag == "title";
}

// Start tags that implicitly close an open <p>.
bool closesParagraph(const std::string& tag) {
  static const std::unordered_set<std::string> kClosers{
      "address", "article", "aside", "blockquote", "div", "dl",      "fieldset", "figure", "footer",
      "form",    "h1",      "h2",    "h3",         "h4",  "h5",      "h6",       "header", "hr",
      "main",    "nav",     "ol",    "p",          "pre", "section", "table",    "ul"};
  return kClosers.count(tag) > 0;
}

void appendUtf8(std::string& out, unsigned long cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

const std::unordered_map<std::string, unsigned long>& namedEntities() {
  static const std::unordered_map<std::string, unsigned long> kEntities{
      {"amp", '&'},       {"lt", '<'},       {"gt", '>'},        {"quot", '"'},
      {"apos", '\''},     {"nbsp", ' '},     {"ndash", 0x2013},  {"mdash", 0x2014},
      {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019},  {"ldquo", 0x201C},
      {"rdquo", 0x201D},  {"laquo", 0xAB},   {"raquo", 0xBB},    {"copy", 0xA9},
      {"reg", 0xAE},      {"trade", 0x2122}, {"bull", 0x2022},   {"middot", 0xB7},
      {"deg", 0xB0},      {"times", 0xD7},   {"euro", 0x20AC},   {"pound", 0xA3},
      {"yen", 0xA5},      {"cent", 0xA2},    {"sect", 0xA7},     {"para", 0xB6},
      {"eacute", 0xE9},   {"egrave", 0xE8},  {"agrave", 0xE0},   {"aacute", 0xE1},
      {"uuml", 0xFC},     {"ouml", 0xF6},    {"auml", 0xE4},     {"ntilde", 0xF1},
      {"ccedil", 0xE7},   {"shy", 0xAD},     {"thinsp", 0x2009}, {"ensp", 0x2002},
      {"emsp", 0x2003}};
  return kEntities;
}

std::size_t findClosingTag(std::string_view s, std::size_t from, const std::string& name) {
  for (std::size_t i = from; i + 2 + name.size() <= s.size(); ++i) {
    if (s[i] != '<' || s[i + 1] != '/') continue;
    bool match = true;
    for (std::size_t k = 0; k < name.size(); ++k) {
      if (text::toLowerChar(s[i + 2 + k]) != name[k]) {
        match = false;
        break;
      }
    }
    if (match) return i;
  }
  return std::string_view::npos;
}

class Builder {
 public:
  explicit Builder(std::string_view src) : src_(src), root_(std::make_unique<HtmlNode>()) {
    root_->tag = "#document";
    stack_.push_back(root_.get());
  }

  std::unique_ptr<HtmlNode> run() {
    while (pos_ < src_.size()) {
      if (src_[pos_] == '<') {
        parseMarkup();
      } else {
        parseText();
      }
    }
    return std::move(root_);
  }

 private:
  void parseText() {
    std::size_t end = src_.find('<', pos_);
    if (end == std::string_view::npos) end = src_.size();
    appendText(decodeEntities(src_.substr(pos_, end - pos_)));
    pos_ = end;
  }

  void parseMarkup() {
    const std::string_view rest = src_.substr(pos_);
    if (rest.substr(0, 4) == "<!--") {
      const std::size_t end = src_.find("-->", pos_ + 4);
      pos_ = end == std::string_view::npos ? src_.size() : end + 3;
      return;
    }
    if (rest.size() > 1 && (rest[1] == '!' || rest[1] == '?')) {
      const std::size_t end = src_.find('>', pos_);
      pos_ = end == std::string_view::npos ? src_.size() : end + 1;
      return;
    }
    if (rest.size() > 1 && rest[1] == '/') {
      parseEndTag();
      return;
    }
    if (rest.size() > 1 && isAlpha(rest[1])) {
      parseStartTag();
      return;
    }
    appendText("<");
    ++pos_;
  }

  void parseEndTag() {
    std::size_t i = pos_ + 2;
    const std::size_t nameStart = i;
    while (i < src_.size() && !isSpace(src_[i]) && src_[i] != '>') ++i;
    const std::string name = toLower(src_.substr(nameStart, i - nameStart));
    const std::size_t end = src_.find('>', i);
    pos_ = end == std::string_view::npos ? src_.size() : end + 1;
    if (!name.empty()) closeTag(name);
  }

  void parseStartTag() {
    const std::size_t n = src_.size();
    std::size_t i = pos_ + 1;
    const std::size_t nameStart = i;
    while (i < n && !isSpace(src_[i]) && src_[i] != '/' && src_[i] != '>') ++i;

    auto node = std::make_unique<HtmlNode>();
    node->tag = toLower(src_.substr(nameStart, i - nameStart));
    bool selfClosing = false;

    while (i < n) {
      while (i < n && isSpace(src_[i])) ++i;
      if (i >= n) break;
      if (src_[i] == '>') {
        ++i;
        break;
      }
      if (src_[i] == '/') {
        selfClosing = i + 1 < n && src_[i + 1] == '>';
        ++i;
        continue;
      }
      const std::size_t attrStart = i;
      while (i < n && !isSpace(src_[i]) && src_[i] != '=' && src_[i] != '>' && src_[i] != '/') ++i;
      const std::string attrName = toLower(src_.substr(attrStart, i - attrStart));
      std::string attrValue;
      std::size_t j = i;
      while (j < n && isSpace(src_[j])) ++j;
      if (j < n && src_[j] == '=') {
        i = j + 1;
        while (i < n && isSpace(src_[i])) ++i;
        if (i < n && (src_[i] == '"' || src_[i] == '\'')) {
          const char quote = src_[i];
          const std::size_t close = src_.find(quote, i + 1);
          if (close == std::string_view::npos) {
            attrValue = std::string(src_.substr(i + 1));
            i = n;
          } else {
            attrValue = std::string(src_.substr(i + 1, close - i - 1));
            i = close + 1;
          }
        } else {
          const std::size_t valueStart = i;
          while (i < n && !isSpace(src_[i]) && src_[i] != '>') ++i;
          attrValue = std::string(src_.substr(valueStart, i - valueStart));
        }
      }
      if (!attrName.empty()) node->attrs.emplace_back(attrName, decodeEntities(attrValue));
    }
    pos_ = i;
    openElement(std::move(node), selfClosing);
  }

  void popIf(std::initializer_list<const char*> tags) {
    while (stack_.size() > 1) {
      bool match = false;
      for (const char* t : tags) match = match || stack_.back()->tag == t;
      if (!match) return;
      stack_.pop_back();
    }
  }

  void applyImpliedClose(const std::string& tag) {
    if (closesParagraph(tag)) popIf({"p"});
    if (tag == "li") popIf({"li"});
    if (tag == "dt" || tag == "dd") popIf({"dt", "dd"});
    if (tag == "tr") popIf({"td", "th", "tr"});
    if (tag == "td" || tag == "th") popIf({"td", "th"});
    if (tag == "option") popIf({"option"});
  }

  void openElement(std::unique_ptr<HtmlNode> node, bool selfClosing) {
    applyImpliedClose(node->tag);
    HtmlNode* element = node.get();
    element->parent = stack_.back();
    stack_.back()->children.push_back(std::move(node));

    if (selfClosing || isVoidTag(element->tag)) return;

    if (isRawTextTag(element->tag)) {
      const std::size_t close = findClosingTag(src_, pos_, element->tag);
      const std::size_t contentEnd = close == std::string_view::npos ? src_.size() : close;
      std::string content(src_.substr(pos_, contentEnd - pos_));
      if (element->tag == "textarea" || element->tag == "title") content = decodeEntities(content);
      if (!content.empty()) {
        auto textNode = std::make_unique<HtmlNode>();
        textNode->text = std::move(content);
        textNode->parent = element;
        element->children.push_back(std::move(textNode));
      }
      if (close == std::string_view::npos) {
        pos_ = src_.size();
      } else {
        const std::size_t end = src_.find('>', close);
        pos_ = end == std::string_view::npos ? src_.size() : end + 1;
      }
      return;
    }

    if (stack_.size() < kMaxDepth) stack_.push_back(element);
  }

  void closeTag(const std::string& name) {
    for (std::size_t i = stack_.size(); i-- > 1;) {
      if (stack_[i]->tag == name) {
        stack_.resize(i);
        return;
      }
    }
  }

  void appendText(std::string value) {
    if (value.empty()) return;
    HtmlNode* current = stack_.back();
    if (!current->children.empty() && current->children.back()->isText()) {
      current->children.back()->text += value;
      return;
    }
    auto node = std::make_unique<HtmlNode>();
    node->text = std::move(value);
    node->parent = current;
    current->children.push_back(std::move(node));
  }

  std::string_view src_;
  std::size_t pos_ = 0;
  std::unique_ptr<HtmlNode> root_;
  std::vector<HtmlNode*> stack_;
};

}  // namespace

std::string decodeEntities(std::string_view in) {
  std::string out;
  out.reserve(in.size());
  for (std::size_t i = 0; i < in.size();) {
    if (in[i] != '&') {
      out.push_back(in[i++]);
      continue;
    }
    const std::size_t semi = in.find(';', i + 1);
    if (semi == std::string_view::npos || semi - i > 10) {
      out.push_back('&');
      ++i;
      continue;
    }
    const std::string name(in.substr(i + 1, semi - i - 1));
    unsigned long cp = 0;
    bool ok = false;
    if (name.size() > 1 && name[0] == '#') {
      const bool hex = name[1] == 'x' || name[1] == 'X';
      const std::string digits = name.substr(hex ? 2 : 1);
      bool valid = !digits.empty();
      for (const char c : digits) {
        const bool isHex = text::isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (hex ? !isHex : !text::isDigit(c)) valid = false;
      }
      if (valid) {
        cp = std::strtoul(digits.c_str(), nullptr, hex ? 16 : 10);
        ok = cp != 0 && cp <= 0x10FFFF;
      }
    } else {
      const auto it = namedEntities().find(name);
      if (it != namedEntities().end()) {
        cp = it->second;
        ok = true;
      }
    }
    if (ok) {
      appendUtf8(out, cp);
      i = semi + 1;
    } else {
      out.push_back('&');
      ++i;
    }
  }
  return out;
}

std::unique_ptr<HtmlNode> parseHtml(std::string_view html) {
  return Builder(html).run();
}

}  // namespace narrate

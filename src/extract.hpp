#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "document.hpp"

namespace narrate {

enum class InputFormat { Auto, Html, Markdown, PlainText };

// Parses "auto", "html", "markdown"/"md", "text"/"txt" (case-insensitive).
std::optional<InputFormat> parseFormatName(std::string_view name);

// Chooses a format from the file extension of `nameHint` (a path or URL) and, failing that,
// by sniffing the content for HTML markup.
InputFormat detectFormat(std::string_view content, std::string_view nameHint);

// Readability-style extraction: drops navigation, ads, scripts and other boilerplate, scores the
// remaining blocks by text density and paragraph count, and returns the best content container
// as headings and paragraphs.
Document extractHtml(std::string_view html);

Document extractMarkdown(std::string_view markdown);

// Paragraphs are separated by blank lines; hard-wrapped lines are re-joined. Lines such as
// "Chapter 3" or "Epilogue" become headings.
Document extractPlainText(std::string_view text);

// Dispatches on `format`; Auto uses detectFormat.
Document extractDocument(std::string_view content, InputFormat format, std::string_view nameHint);

}  // namespace narrate

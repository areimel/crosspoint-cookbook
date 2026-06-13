#pragma once
#include <cstddef>

#include "MarkdownEvents.h"

class MarkdownStreamParser {
 public:
  // Byte offset of body after a valid LEADING frontmatter block, else 0.
  // Grammar: byte 0 must begin a line that is exactly "---" (then \n or \r\n);
  // scan at most 2048 bytes for a closing line that is exactly "---";
  // malformed/absent/oversized -> return 0 (whole file is body).
  // (Phase 1 strips only; Phase 2 adds key:value parsing separately.)
  static size_t frontmatterEndOffset(const char* text, size_t size);

  // Runs MD4C over [text, text+size). Returns false on parser failure (md_parse != 0).
  bool parse(const char* text, size_t size, MarkdownContentSink& sink);
};

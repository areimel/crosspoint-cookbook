#pragma once
#include <cstddef>
#include <cstdint>

// Fixed-size recipe metadata parsed from a leading frontmatter block (PRD 4.3).
// No std::string: lives briefly on the heap during cache build and serializes
// verbatim into meta.bin (Phase 2.2).
struct RecipeMetadata {
  char title[128] = {};
  char servings[32] = {};
  char prep_time[32] = {};
  char cook_time[32] = {};
  char total_time[32] = {};
  char tags[6][24] = {};
  uint8_t tagCount = 0;
  bool hasAny() const;  // true if any field is non-empty
};

class FrontmatterParser {
 public:
  static constexpr size_t MAX_SCAN = 2048;  // bytes; same cap as MarkdownStreamParser::frontmatterEndOffset
  static constexpr int MAX_LINES = 32;      // key:value lines per PRD 4.3

  // Parses a leading frontmatter block from [text, text+size).
  // Returns the byte offset where the body starts (just past the closing ---
  // line's terminator). Malformed / absent / oversized frontmatter -> returns 0
  // and leaves meta untouched (whole file is body). Never crashes on any input.
  static size_t parse(const char* text, size_t size, RecipeMetadata& meta);
};

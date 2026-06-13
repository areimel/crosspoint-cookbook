#pragma once
#include <cstddef>
#include <cstdint>

// Mirror EpdFontFamily::Style bit values; static_assert'ed by the firmware sink (Phase 1.3).
// This header must stay Arduino-free for host tests, hence the duplication.
namespace MdStyle {
constexpr uint8_t Bold = 1, Italic = 2, Underline = 4, Strike = 8;
}

struct MdBlockMeta {
  enum class Kind : uint8_t { Paragraph, Heading, ListItem, CodeBlock };
  Kind kind = Kind::Paragraph;
  uint8_t headingLevel = 0;     // 1..3 when Kind::Heading (H4-H6 pre-clamped to 3)
  uint8_t listDepth = 0;        // 1 = top-level list item; 0 = not in a list
  uint8_t quoteDepth = 0;       // blockquote nesting depth
  bool looseListItem = false;   // list is "loose" (blank-line separated)
  bool liContinuation = false;  // 2nd+ paragraph inside the same list item: indent, no prefix
  char prefix[8] = {};          // "•" (UTF-8), "12.", "[ ]", "[x]", or "" — computed here, rendered verbatim later
};

class MarkdownContentSink {
 public:
  virtual ~MarkdownContentSink() = default;
  virtual void onBlockStart(const MdBlockMeta& meta) = 0;
  virtual void onWord(const char* word, size_t len, uint8_t styleBits, bool attachToPrevious) = 0;
  virtual void onHardBreak() = 0;  // explicit line break within a block
  virtual void onBlockEnd() = 0;
  virtual void onHorizontalRule() = 0;
};

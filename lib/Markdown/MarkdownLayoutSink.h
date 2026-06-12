#pragma once

#include <GfxRenderer.h>

#include <cstdint>
#include <memory>

#include "Epub/Page.h"
#include "Epub/ParsedText.h"
#include "MarkdownEvents.h"

// Zero-overhead page callback: avoids std::function heap allocation (CLAUDE.md).
struct PageSink {
  void* ctx;
  bool (*fn)(void* ctx, std::unique_ptr<Page> page);
};

// Implements MarkdownContentSink; mirrors ChapterHtmlSlimParser's layout loop.
// Receives parser events, accumulates text into ParsedText blocks, and emits
// fully laid-out Page objects via PageSink (serialize-and-free; never accumulates pages).
class MarkdownLayoutSink final : public MarkdownContentSink {
 public:
  MarkdownLayoutSink(GfxRenderer& renderer, int fontId, float lineCompression, bool extraParagraphSpacing,
                     uint8_t paragraphAlignment, uint16_t viewportWidth, uint16_t viewportHeight, PageSink pageSink);

  // MarkdownContentSink overrides
  void onBlockStart(const MdBlockMeta& meta) override;
  void onWord(const char* word, size_t len, uint8_t styleBits, bool attachToPrevious) override;
  void onHardBreak() override;
  void onBlockEnd() override;
  void onHorizontalRule() override;

  // Flush any pending block and emit the final partial page. Returns false if
  // any allocation failure occurred during layout.
  bool finish();

  // Returns true if any nothrow allocation failed; all events become no-ops after failure.
  bool failed() const { return hasFailed; }

 private:
  GfxRenderer& renderer;
  int fontId;
  float lineCompression;
  bool extraParagraphSpacing;
  uint8_t paragraphAlignment;
  uint16_t viewportWidth;
  uint16_t viewportHeight;
  PageSink pageSink;

  std::unique_ptr<ParsedText> currentTextBlock;
  std::unique_ptr<Page> currentPage;
  int16_t currentPageNextY = 0;
  bool hasFailed = false;
  uint8_t currentQuoteDepth = 0;  // quoteDepth of the active block; triggers ITALIC in onWord

  // Layout helpers (mirror ChapterHtmlSlimParser)
  void makePages();
  void addLineToPage(std::shared_ptr<TextBlock> line);

  // Flush current block (if non-empty) to pages without starting a new block.
  void flushCurrentBlock();

  // Complete the current page and hand it to pageSink. Resets currentPage.
  void completePage();
};

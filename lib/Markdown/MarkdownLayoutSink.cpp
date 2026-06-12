#include "MarkdownLayoutSink.h"

#include <EpdFontFamily.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <new>
#include <string>

#include "Epub/blocks/BlockStyle.h"
#include "Epub/css/CssStyle.h"

// Pin MdStyle bit values to EpdFontFamily::Style so the two enums stay in sync.
static_assert(MdStyle::Bold == EpdFontFamily::BOLD, "MdStyle::Bold must equal EpdFontFamily::BOLD");
static_assert(MdStyle::Italic == EpdFontFamily::ITALIC, "MdStyle::Italic must equal EpdFontFamily::ITALIC");
static_assert(MdStyle::Underline == EpdFontFamily::UNDERLINE, "MdStyle::Underline must equal EpdFontFamily::UNDERLINE");
static_assert(MdStyle::Strike == EpdFontFamily::STRIKETHROUGH,
              "MdStyle::Strike must equal EpdFontFamily::STRIKETHROUGH");

// Convert the user's paragraphAlignment uint8 (stored as CssTextAlign) to CssTextAlign,
// matching the pattern used throughout ChapterHtmlSlimParser (~lines 401-403, 667-669).
static CssTextAlign resolveAlignment(uint8_t paragraphAlignment, CssTextAlign fallback) {
  if (paragraphAlignment == static_cast<uint8_t>(CssTextAlign::None)) {
    return fallback;
  }
  return static_cast<CssTextAlign>(paragraphAlignment);
}

MarkdownLayoutSink::MarkdownLayoutSink(GfxRenderer& renderer, int fontId, float lineCompression,
                                       bool extraParagraphSpacing, uint8_t paragraphAlignment, uint16_t viewportWidth,
                                       uint16_t viewportHeight, PageSink pageSink)
    : renderer(renderer),
      fontId(fontId),
      lineCompression(lineCompression),
      extraParagraphSpacing(extraParagraphSpacing),
      paragraphAlignment(paragraphAlignment),
      viewportWidth(viewportWidth),
      viewportHeight(viewportHeight),
      pageSink(pageSink) {}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

void MarkdownLayoutSink::completePage() {
  if (!currentPage || currentPage->elements.empty()) return;
  if (!pageSink.fn(pageSink.ctx, std::move(currentPage))) {
    LOG_ERR("MLS", "PageSink rejected page");
    hasFailed = true;
  }
  currentPage.reset();
  currentPageNextY = 0;
}

void MarkdownLayoutSink::addLineToPage(std::shared_ptr<TextBlock> line) {
  // Mirror ChapterHtmlSlimParser::addLineToPage (lines 1352-1380)
  const int lineHeight = static_cast<int>(renderer.getLineHeight(fontId) * lineCompression);

  if (!currentPage) {
    currentPage = makeUniqueNoThrow<Page>();
    if (!currentPage) {
      LOG_ERR("MLS", "OOM: Page");
      hasFailed = true;
      return;
    }
    currentPageNextY = 0;
  }

  if (currentPageNextY + lineHeight > viewportHeight) {
    completePage();
    currentPage = makeUniqueNoThrow<Page>();
    if (!currentPage) {
      LOG_ERR("MLS", "OOM: Page (after break)");
      hasFailed = true;
      return;
    }
    currentPageNextY = 0;
  }

  const int16_t xOffset = line->getBlockStyle().leftInset();
  auto pageLine = std::shared_ptr<PageLine>(new (std::nothrow) PageLine(line, xOffset, currentPageNextY));
  if (!pageLine) {
    LOG_ERR("MLS", "OOM: PageLine");
    hasFailed = true;
    return;
  }
  currentPage->elements.push_back(std::move(pageLine));
  currentPageNextY += static_cast<int16_t>(lineHeight);
}

void MarkdownLayoutSink::makePages() {
  // Mirror ChapterHtmlSlimParser::makePages (lines 1382-1435)
  if (!currentTextBlock) return;

  if (!currentPage) {
    currentPage = makeUniqueNoThrow<Page>();
    if (!currentPage) {
      LOG_ERR("MLS", "OOM: Page (makePages)");
      hasFailed = true;
      return;
    }
    currentPageNextY = 0;
  }

  const int lineHeight = static_cast<int>(renderer.getLineHeight(fontId) * lineCompression);

  const BlockStyle& blockStyle = currentTextBlock->getBlockStyle();
  if (blockStyle.marginTop > 0) {
    currentPageNextY += blockStyle.marginTop;
  }
  if (blockStyle.paddingTop > 0) {
    currentPageNextY += blockStyle.paddingTop;
  }

  const int horizontalInset = blockStyle.totalHorizontalInset();
  const uint16_t effectiveWidth =
      (horizontalInset < viewportWidth) ? static_cast<uint16_t>(viewportWidth - horizontalInset) : viewportWidth;

  currentTextBlock->layoutAndExtractLines(renderer, fontId, effectiveWidth,
                                          [this](const std::shared_ptr<TextBlock>& textBlock) {
                                            if (!hasFailed) addLineToPage(textBlock);
                                          });

  if (blockStyle.marginBottom > 0) {
    currentPageNextY += blockStyle.marginBottom;
  }
  if (blockStyle.paddingBottom > 0) {
    currentPageNextY += blockStyle.paddingBottom;
  }

  if (extraParagraphSpacing) {
    currentPageNextY += static_cast<int16_t>(lineHeight / 2);
  }
}

void MarkdownLayoutSink::flushCurrentBlock() {
  if (currentTextBlock && !currentTextBlock->isEmpty()) {
    makePages();
  }
  currentTextBlock.reset();
}

// ---------------------------------------------------------------------------
// MarkdownContentSink interface
// ---------------------------------------------------------------------------

void MarkdownLayoutSink::onBlockStart(const MdBlockMeta& meta) {
  if (hasFailed) return;

  // Flush any previous block first
  flushCurrentBlock();

  const float lineHeight = renderer.getLineHeight(fontId) * lineCompression;
  const int16_t em = static_cast<int16_t>(lineHeight + 0.5f);

  BlockStyle blockStyle;

  switch (meta.kind) {
    case MdBlockMeta::Kind::Heading: {
      blockStyle.textAlignDefined = true;
      if (meta.headingLevel == 1) {
        blockStyle.alignment = CssTextAlign::Center;
        blockStyle.marginTop = static_cast<int16_t>(em * 1.0f);
        blockStyle.marginBottom = static_cast<int16_t>(em * 0.5f);
      } else if (meta.headingLevel == 2) {
        blockStyle.alignment = CssTextAlign::Left;
        blockStyle.marginTop = static_cast<int16_t>(em * 0.75f);
        blockStyle.marginBottom = static_cast<int16_t>(em * 0.25f);
      } else {
        // 3 (clamped from 4-6 by parser)
        blockStyle.alignment = CssTextAlign::Left;
        blockStyle.marginTop = static_cast<int16_t>(em * 0.5f);
        blockStyle.marginBottom = static_cast<int16_t>(em * 0.25f);
      }
      break;
    }

    case MdBlockMeta::Kind::Paragraph: {
      blockStyle.textAlignDefined = (paragraphAlignment != static_cast<uint8_t>(CssTextAlign::None));
      blockStyle.alignment = resolveAlignment(paragraphAlignment, CssTextAlign::Justify);
      blockStyle.marginTop = 0;
      blockStyle.marginBottom = 0;
      break;
    }

    case MdBlockMeta::Kind::ListItem: {
      blockStyle.alignment = CssTextAlign::Left;
      blockStyle.textAlignDefined = true;

      const int16_t indentPx = static_cast<int16_t>(meta.listDepth * em);
      blockStyle.marginLeft = indentPx;

      if (meta.liContinuation) {
        // 2nd+ paragraph inside same list item: indent, no prefix, small top spacing
        blockStyle.marginTop = static_cast<int16_t>(em * 0.25f);
        blockStyle.marginBottom = 0;
      } else if (meta.looseListItem) {
        // Loose list (blank-line separated): add bottom spacing
        blockStyle.marginTop = 0;
        blockStyle.marginBottom = static_cast<int16_t>(em * 0.25f);
      } else {
        // Tight list
        blockStyle.marginTop = 0;
        blockStyle.marginBottom = 0;
      }
      break;
    }

    case MdBlockMeta::Kind::CodeBlock: {
      blockStyle.alignment = CssTextAlign::Left;
      blockStyle.textAlignDefined = true;
      blockStyle.marginTop = 0;
      blockStyle.marginBottom = 0;
      break;
    }
  }

  // Add blockquote indent (composes with list indent)
  if (meta.quoteDepth > 0) {
    blockStyle.marginLeft = static_cast<int16_t>(blockStyle.marginLeft + meta.quoteDepth * em);
  }

  currentTextBlock = makeUniqueNoThrow<ParsedText>(extraParagraphSpacing, /*hyphenation=*/false,
                                                   /*focusReading=*/false, blockStyle);
  if (!currentTextBlock) {
    LOG_ERR("MLS", "OOM: ParsedText");
    hasFailed = true;
    return;
  }

  // Remember quoteDepth so onWord can OR ITALIC into every word in a quoted block
  currentQuoteDepth = meta.quoteDepth;

  // If there is a prefix (bullet, number, checkbox), add it as the first word
  if (meta.prefix[0] != '\0') {
    // Base style for the block (headings carry BOLD in word bits, not here)
    const EpdFontFamily::Style baseStyle = EpdFontFamily::REGULAR;
    currentTextBlock->addWord(std::string(meta.prefix), baseStyle, /*underline=*/false, /*attachToPrevious=*/false);
  }
}

void MarkdownLayoutSink::onWord(const char* word, size_t len, uint8_t styleBits, bool attachToPrevious) {
  if (hasFailed) return;
  if (!currentTextBlock) {
    LOG_ERR("MLS", "onWord called with no active block");
    return;
  }

  // Convert MdStyle bits to EpdFontFamily::Style.
  // MdStyle bit values are static_assert'ed equal to EpdFontFamily values, so
  // the cast is valid for the defined bits (Bold=1, Italic=2, Underline=4, Strike=8).
  // EpdFontFamily::Style uses bits 0-1 for font variant (bold/italic) and bits 2+ for
  // decoration overlays (underline, strikethrough, sup, sub). Pass all bits through;
  // addWord takes underline as a separate bool in addition to the style bitmask.
  const bool underline = (styleBits & MdStyle::Underline) != 0;

  // For blockquotes the parser does NOT set italic; OR it in from currentQuoteDepth.
  const uint8_t effectiveBits =
      static_cast<uint8_t>(styleBits | (currentQuoteDepth > 0 ? static_cast<uint8_t>(MdStyle::Italic) : 0u));
  const auto style = static_cast<EpdFontFamily::Style>(effectiveBits);

  // addWord(word, style, underline, attachToPrevious)
  currentTextBlock->addWord(std::string(word, len), style, underline, attachToPrevious);
}

void MarkdownLayoutSink::onHardBreak() {
  if (hasFailed) return;
  if (!currentTextBlock) return;

  // Layout the current block contents, then start a continuation block
  // with the same style but zero top margin (mirror EPUB BR handling).
  const BlockStyle prevStyle = currentTextBlock->getBlockStyle().withoutBottom();
  BlockStyle contStyle = prevStyle;
  contStyle.marginTop = 0;
  contStyle.paddingTop = 0;

  makePages();

  currentTextBlock = makeUniqueNoThrow<ParsedText>(extraParagraphSpacing, /*hyphenation=*/false,
                                                   /*focusReading=*/false, contStyle);
  if (!currentTextBlock) {
    LOG_ERR("MLS", "OOM: ParsedText (hardBreak continuation)");
    hasFailed = true;
  }
}

void MarkdownLayoutSink::onBlockEnd() {
  // Layout is deferred: the current block is kept until the next onBlockStart
  // (which flushes it) or finish(). No action needed here.
  (void)hasFailed;
}

void MarkdownLayoutSink::onHorizontalRule() {
  if (hasFailed) return;

  // Flush any pending block first (mirror emitHorizontalRule setup)
  flushCurrentBlock();

  if (!currentPage) {
    currentPage = makeUniqueNoThrow<Page>();
    if (!currentPage) {
      LOG_ERR("MLS", "OOM: Page (HR)");
      hasFailed = true;
      return;
    }
    currentPageNextY = 0;
  }

  const int16_t lineHeight = static_cast<int16_t>(renderer.getLineHeight(fontId) * lineCompression + 0.5f);
  const int16_t defaultVerticalSpacing = static_cast<int16_t>(lineHeight / 2);
  constexpr uint8_t ruleThickness = 2;

  const int16_t availableWidth = std::max<int16_t>(1, static_cast<int16_t>(viewportWidth));
  const int16_t width = std::max<int16_t>(1, static_cast<int16_t>(availableWidth / 4));
  const int16_t xPos = static_cast<int16_t>((availableWidth - width) / 2);
  const int16_t totalHeight = static_cast<int16_t>(defaultVerticalSpacing + ruleThickness + defaultVerticalSpacing);

  // Page-break guard: if the rule doesn't fit and the page already has content, break first
  if (!currentPage->elements.empty() && currentPageNextY + totalHeight > viewportHeight) {
    completePage();
    currentPage = makeUniqueNoThrow<Page>();
    if (!currentPage) {
      LOG_ERR("MLS", "OOM: Page (after HR break)");
      hasFailed = true;
      return;
    }
    currentPageNextY = 0;
  }

  currentPageNextY += defaultVerticalSpacing;

  auto pageRule = std::shared_ptr<PageHorizontalRule>(
      new (std::nothrow) PageHorizontalRule(width, ruleThickness, xPos, currentPageNextY));
  if (!pageRule) {
    LOG_ERR("MLS", "OOM: PageHorizontalRule");
    hasFailed = true;
    return;
  }
  currentPage->elements.push_back(pageRule);
  currentPageNextY = static_cast<int16_t>(currentPageNextY + ruleThickness + defaultVerticalSpacing);
}

bool MarkdownLayoutSink::finish() {
  if (hasFailed) return false;

  // Flush any remaining text block
  flushCurrentBlock();

  // Emit the final partial page (even if partially filled)
  if (currentPage && !currentPage->elements.empty()) {
    if (!pageSink.fn(pageSink.ctx, std::move(currentPage))) {
      LOG_ERR("MLS", "PageSink rejected final page");
      hasFailed = true;
    }
    currentPage.reset();
    currentPageNextY = 0;
  }

  return !hasFailed;
}

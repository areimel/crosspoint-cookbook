#include "FrontmatterHeader.h"

#include <cstring>

#include "MarkdownEvents.h"

// ---------------------------------------------------------------------------
// Internal word-emission helpers (no heap — walks char arrays in place)
// ---------------------------------------------------------------------------

// Emit all whitespace-separated words from [text, text+len) to sink with
// the given styleBits. attachFirst controls whether the very first emitted
// word has attachToPrevious=true.
static void emitWords(MarkdownContentSink& sink, const char* text, size_t len, uint8_t styleBits,
                      bool attachFirst) {
  size_t i = 0;
  bool firstWord = true;
  while (i < len) {
    // Skip whitespace
    while (i < len && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (i >= len) break;

    // Find end of word
    size_t wordStart = i;
    while (i < len && text[i] != ' ' && text[i] != '\t') ++i;
    size_t wordLen = i - wordStart;
    if (wordLen == 0) continue;

    bool attach = (firstWord && attachFirst);
    sink.onWord(text + wordStart, wordLen, styleBits, attach);
    firstWord = false;
  }
}

// Emit a label string (e.g. "Servings:") then the value string as separate
// words within a single Paragraph block. The label has no style; the value
// has no style either (plain body text). Each call opens and closes its own
// Paragraph block.
static void emitLabelValueLine(MarkdownContentSink& sink, const char* label, const char* value) {
  // Build "Label:" in a small stack buffer — max label ~20 bytes, colon, NUL.
  char labelColon[96];
  const size_t labelLen = strlen(label);
  size_t copyLen = labelLen < sizeof(labelColon) - 2 ? labelLen : sizeof(labelColon) - 2;
  memcpy(labelColon, label, copyLen);
  labelColon[copyLen] = ':';
  labelColon[copyLen + 1] = '\0';
  const size_t labelColonLen = copyLen + 1;

  MdBlockMeta meta;
  meta.kind = MdBlockMeta::Kind::Paragraph;
  sink.onBlockStart(meta);

  // Emit "Label:" words (no style)
  emitWords(sink, labelColon, labelColonLen, 0, false);

  // Emit value words (no style, first word not attached — space after label colon)
  const size_t valueLen = strlen(value);
  if (valueLen > 0) {
    emitWords(sink, value, valueLen, 0, false);
  }

  sink.onBlockEnd();
}

// ---------------------------------------------------------------------------
// FrontmatterHeader::emit
// ---------------------------------------------------------------------------

void FrontmatterHeader::emit(MarkdownContentSink& sink, const RecipeMetadata& meta,
                             const FrontmatterLabels& labels) {
  if (!meta.hasAny()) return;

  // Title: H1 block with bold words (mirrors how MarkdownStreamParser bolds heading words).
  if (meta.title[0] != '\0') {
    MdBlockMeta headingMeta;
    headingMeta.kind = MdBlockMeta::Kind::Heading;
    headingMeta.headingLevel = 1;
    sink.onBlockStart(headingMeta);
    emitWords(sink, meta.title, strlen(meta.title), MdStyle::Bold, false);
    sink.onBlockEnd();
  }

  // Servings line (if present)
  if (meta.servings[0] != '\0') {
    emitLabelValueLine(sink, labels.servings, meta.servings);
  }

  // Prep time line (if present)
  if (meta.prep_time[0] != '\0') {
    emitLabelValueLine(sink, labels.prepTime, meta.prep_time);
  }

  // Cook time line (if present)
  if (meta.cook_time[0] != '\0') {
    emitLabelValueLine(sink, labels.cookTime, meta.cook_time);
  }

  // Total time line (if present)
  if (meta.total_time[0] != '\0') {
    emitLabelValueLine(sink, labels.totalTime, meta.total_time);
  }

  // Tags line (if any tags present)
  if (meta.tagCount > 0) {
    // Build "Tags:" label colon
    char labelColon[96];
    const size_t labelLen = strlen(labels.tags);
    size_t copyLen = labelLen < sizeof(labelColon) - 2 ? labelLen : sizeof(labelColon) - 2;
    memcpy(labelColon, labels.tags, copyLen);
    labelColon[copyLen] = ':';
    labelColon[copyLen + 1] = '\0';
    const size_t labelColonLen = copyLen + 1;

    MdBlockMeta tagMeta;
    tagMeta.kind = MdBlockMeta::Kind::Paragraph;
    sink.onBlockStart(tagMeta);

    // Emit "Tags:" words
    emitWords(sink, labelColon, labelColonLen, 0, false);

    // Emit each tag: all except the last get a comma appended.
    // We build "tagtext," in a small stack buffer (max tag is 23 bytes + comma + NUL = 25).
    char tagBuf[26];
    for (uint8_t t = 0; t < meta.tagCount; ++t) {
      const char* tag = meta.tags[t];
      const size_t tagLen = strlen(tag);
      const bool isLast = (t == meta.tagCount - 1);

      if (!isLast) {
        // Attach comma to tag: "tagtext,"
        size_t copyLen2 = tagLen < sizeof(tagBuf) - 2 ? tagLen : sizeof(tagBuf) - 2;
        memcpy(tagBuf, tag, copyLen2);
        tagBuf[copyLen2] = ',';
        tagBuf[copyLen2 + 1] = '\0';
        sink.onWord(tagBuf, copyLen2 + 1, 0, false);
      } else {
        // Last tag: no comma
        sink.onWord(tag, tagLen, 0, false);
      }
    }

    sink.onBlockEnd();
  }

  // Horizontal rule separating header from body
  sink.onHorizontalRule();
}

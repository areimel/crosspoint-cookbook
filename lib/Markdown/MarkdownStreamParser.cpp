#include "MarkdownStreamParser.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include "md4c.h"

// ---------------------------------------------------------------------------
// Frontmatter stripping
// ---------------------------------------------------------------------------

size_t MarkdownStreamParser::frontmatterEndOffset(const char* text, size_t size) {
  // Must start with exactly "---" followed by \n or \r\n
  if (size < 4) return 0;
  if (text[0] != '-' || text[1] != '-' || text[2] != '-') return 0;

  // Check for newline after opening "---"
  size_t pos = 3;
  if (pos < size && text[pos] == '\r') ++pos;
  if (pos >= size || text[pos] != '\n') return 0;
  ++pos; // skip \n

  // Scan for closing "---" line, within 2048 bytes total from start
  const size_t limit = size < 2048 ? size : 2048;

  while (pos < limit) {
    // Check if current line is exactly "---"
    if (pos + 3 <= limit &&
        text[pos] == '-' && text[pos + 1] == '-' && text[pos + 2] == '-') {
      size_t after = pos + 3;
      // Must be end-of-line or end-of-file
      if (after >= size) {
        // "---" at end, no trailing newline — valid close; body is empty
        return after;
      }
      if (text[after] == '\r') ++after;
      if (after < size && text[after] == '\n') {
        ++after;
        return after; // offset of first byte after the closing ---\n
      }
      // Not a clean "---" line (has extra chars); keep scanning
    }
    // Skip to end of line
    while (pos < limit && text[pos] != '\n') ++pos;
    if (pos < limit) ++pos; // skip the \n
  }

  // No closing "---" found within limit
  return 0;
}

// ---------------------------------------------------------------------------
// Parser context — lives on stack inside MarkdownStreamParser::parse()
// ---------------------------------------------------------------------------

static constexpr int MAX_LIST_DEPTH = 8;
static constexpr size_t WORD_BUF_CAP = 200;

struct ListLevel {
  bool ordered;
  unsigned nextOrdinal;
  bool tight;
};

// State machine for each LI: tracks how many content blocks we've opened
enum class LiState : uint8_t {
  None,    // not inside an LI
  Pending, // inside LI, no content block opened yet (prefix not yet consumed)
  First,   // first content block opened (prefix consumed)
  Further, // 2nd+ content block inside same LI
};

struct ParseContext {
  MarkdownContentSink* sink = nullptr;

  // List stack
  ListLevel listStack[MAX_LIST_DEPTH] = {};
  uint8_t listSize = 0;

  // Quote depth
  uint8_t quoteDepth = 0;

  // Heading state
  uint8_t headingLevel = 0; // 0 = not in heading

  // Emphasis depth counters
  int strongDepth = 0;
  int emDepth = 0;
  int delDepth = 0;
  int uDepth = 0;

  // Suppression (images, tables, raw HTML blocks)
  int suppressDepth = 0;

  // Code block flag (for verbatim text handling)
  bool inCodeBlock = false;

  // Word buffer
  char wordBuf[WORD_BUF_CAP + 1] = {};
  size_t wordLen = 0;
  uint8_t wordStyleBits = 0;  // style bits when word started
  bool wordPendingAttach = false;

  // Block state
  bool blockOpen = false;
  MdBlockMeta currentMeta = {};

  // LI state
  LiState liState = LiState::None;
  char pendingPrefix[8] = {};
  uint8_t currentListDepth = 0;

  // -----------------------------------------------------------------------
  // Helpers
  // -----------------------------------------------------------------------

  uint8_t currentStyleBits() const {
    uint8_t bits = 0;
    if (strongDepth > 0 || headingLevel > 0) bits |= MdStyle::Bold;
    if (emDepth > 0) bits |= MdStyle::Italic;
    if (delDepth > 0) bits |= MdStyle::Strike;
    if (uDepth > 0) bits |= MdStyle::Underline;
    return bits;
  }

  void flushWord() {
    if (wordLen == 0 || suppressDepth > 0) {
      wordLen = 0;
      wordPendingAttach = false; // separator flush: next word is not attached
      return;
    }
    if (!blockOpen) {
      // Synthesize a block for tight list items (text directly under LI)
      openSynthesizedLiBlock();
    }
    sink->onWord(wordBuf, wordLen, wordStyleBits, wordPendingAttach);
    wordLen = 0;
    wordPendingAttach = false;
  }

  // Flush without clearing attach flag (used for span boundary mid-word splits)
  void flushWordKeepAttach(bool nextAttach) {
    if (wordLen == 0 || suppressDepth > 0) {
      wordLen = 0;
      wordPendingAttach = nextAttach;
      return;
    }
    if (!blockOpen) {
      openSynthesizedLiBlock();
    }
    sink->onWord(wordBuf, wordLen, wordStyleBits, wordPendingAttach);
    wordLen = 0;
    wordPendingAttach = nextAttach;
  }

  // Accumulate a character into the word buffer, flushing when full
  void accumChar(char c, uint8_t styleBits) {
    if (suppressDepth > 0) return;
    if (wordLen == 0) {
      wordStyleBits = styleBits; // capture style at word start
    } else if (styleBits != wordStyleBits) {
      // Style changed mid-word — flush partial, next fragment attaches
      flushWordKeepAttach(true);
      wordStyleBits = styleBits;
    }
    if (wordLen >= WORD_BUF_CAP) {
      // Buffer full — flush and start a new attached fragment
      flushWordKeepAttach(true);
      wordStyleBits = styleBits;
    }
    wordBuf[wordLen++] = c;
    wordBuf[wordLen] = '\0';
  }

  void processText(const char* text, MD_SIZE size) {
    if (suppressDepth > 0) return;
    uint8_t style = currentStyleBits();
    for (MD_SIZE i = 0; i < size; ++i) {
      char c = text[i];
      if (c == ' ' || c == '\t') {
        flushWord();
      } else {
        accumChar(c, style);
      }
    }
  }

  // Open a block for tight-list text (synthesized LI block)
  void openSynthesizedLiBlock() {
    if (blockOpen || liState != LiState::Pending) return;
    MdBlockMeta meta;
    meta.kind = MdBlockMeta::Kind::ListItem;
    meta.listDepth = currentListDepth;
    meta.quoteDepth = quoteDepth;
    meta.looseListItem = false;
    meta.liContinuation = false;
    memcpy(meta.prefix, pendingPrefix, sizeof(meta.prefix));
    pendingPrefix[0] = '\0';
    liState = LiState::First;
    blockOpen = true;
    currentMeta = meta;
    sink->onBlockStart(meta);
  }

  void closeBlock() {
    // Tight LI: text may be buffered with no block open yet — synthesize it.
    if (!blockOpen) {
      if (wordLen > 0 && suppressDepth == 0 && liState == LiState::Pending) {
        openSynthesizedLiBlock(); // sets blockOpen = true
        // fall through to flush + close
      } else {
        return;
      }
    }
    flushWord();
    sink->onBlockEnd();
    blockOpen = false;
  }

  // Called on MD_BLOCK_LI enter to compute prefix and reset state
  void enterLi(const MD_BLOCK_LI_DETAIL* detail) {
    liState = LiState::Pending;
    pendingPrefix[0] = '\0';

    if (detail->is_task) {
      char mark = detail->task_mark;
      if (mark == ' ') {
        memcpy(pendingPrefix, "[ ]", 4);
      } else {
        memcpy(pendingPrefix, "[x]", 4);
      }
    } else if (listSize > 0 && listStack[listSize - 1].ordered) {
      unsigned ord = listStack[listSize - 1].nextOrdinal++;
      snprintf(pendingPrefix, sizeof(pendingPrefix), "%u.", ord);
    } else {
      // Bullet: U+2022 = \xE2\x80\xA2
      pendingPrefix[0] = '\xE2';
      pendingPrefix[1] = '\x80';
      pendingPrefix[2] = '\xA2';
      pendingPrefix[3] = '\0';
    }
  }
};

// ---------------------------------------------------------------------------
// Entity decoding
// ---------------------------------------------------------------------------

// Encode a Unicode code point to UTF-8. Returns number of bytes written.
static int encodeUtf8(uint32_t cp, char* out) {
  if (cp < 0x80) {
    out[0] = (char)cp;
    return 1;
  } else if (cp < 0x800) {
    out[0] = (char)(0xC0 | (cp >> 6));
    out[1] = (char)(0x80 | (cp & 0x3F));
    return 2;
  } else if (cp < 0x10000) {
    out[0] = (char)(0xE0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    return 3;
  } else if (cp <= 0x10FFFF) {
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
  }
  return 0;
}

struct NamedEntity {
  const char* name;
  uint32_t codepoint;
};

static constexpr NamedEntity kNamedEntities[] = {
    {"amp", '&'},
    {"lt", '<'},
    {"gt", '>'},
    {"quot", '"'},
    {"apos", '\''},
    {"nbsp", 0xA0},
};
static constexpr int kNamedEntityCount = (int)(sizeof(kNamedEntities) / sizeof(kNamedEntities[0]));

// Returns true if entity decoded, writing UTF-8 to buf (max 4 bytes + NUL) and setting len.
// text is the raw entity including & and ; e.g. "&amp;" or "&#233;" or "&#x41;"
static bool decodeEntity(const char* text, MD_SIZE size, char* buf, int* outLen) {
  if (size < 3 || text[0] != '&' || text[size - 1] != ';') return false;

  const char* inner = text + 1;
  MD_SIZE innerLen = size - 2;

  if (innerLen > 0 && inner[0] == '#') {
    // Numeric entity
    uint32_t cp = 0;
    if (innerLen > 1 && (inner[1] == 'x' || inner[1] == 'X')) {
      // Hex
      const char* hex = inner + 2;
      MD_SIZE hexLen = innerLen - 2;
      if (hexLen == 0) return false;
      for (MD_SIZE i = 0; i < hexLen; ++i) {
        char c = hex[i];
        int digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        cp = cp * 16 + (uint32_t)digit;
        if (cp > 0x10FFFF) return false;
      }
    } else {
      // Decimal
      const char* dec = inner + 1;
      MD_SIZE decLen = innerLen - 1;
      if (decLen == 0) return false;
      for (MD_SIZE i = 0; i < decLen; ++i) {
        char c = dec[i];
        if (c < '0' || c > '9') return false;
        cp = cp * 10 + (uint32_t)(c - '0');
        if (cp > 0x10FFFF) return false;
      }
    }
    *outLen = encodeUtf8(cp, buf);
    buf[*outLen] = '\0';
    return *outLen > 0;
  } else {
    // Named entity — only our small list
    for (int i = 0; i < kNamedEntityCount; ++i) {
      size_t nameLen = strlen(kNamedEntities[i].name);
      if (nameLen == innerLen && memcmp(kNamedEntities[i].name, inner, nameLen) == 0) {
        *outLen = encodeUtf8(kNamedEntities[i].codepoint, buf);
        buf[*outLen] = '\0';
        return true;
      }
    }
    return false;
  }
}

// ---------------------------------------------------------------------------
// MD4C callbacks — static trampolines
// ---------------------------------------------------------------------------

static int cb_enter_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
  auto* ctx = static_cast<ParseContext*>(userdata);

  switch (type) {
    case MD_BLOCK_DOC:
      break;

    case MD_BLOCK_QUOTE:
      ctx->quoteDepth++;
      break;

    case MD_BLOCK_UL: {
      auto* d = static_cast<MD_BLOCK_UL_DETAIL*>(detail);
      // If there's an outer tight-LI with buffered text, flush it now before
      // the sub-list overwrites the LI context.
      if (ctx->suppressDepth == 0 && ctx->liState == LiState::Pending && ctx->wordLen > 0) {
        ctx->openSynthesizedLiBlock();
        ctx->flushWord();
        // Leave blockOpen=true; the LI leave callback will close it.
      }
      // Always write to the clamped slot so depth >MAX_LIST_DEPTH never reads stale state.
      {
        uint8_t slot = ctx->listSize < MAX_LIST_DEPTH ? ctx->listSize : MAX_LIST_DEPTH - 1;
        ListLevel& lv = ctx->listStack[slot];
        lv.ordered = false;
        lv.nextOrdinal = 1;
        lv.tight = (d->is_tight != 0);
      }
      ctx->listSize++;
      if (ctx->listSize > MAX_LIST_DEPTH) ctx->listSize = MAX_LIST_DEPTH;
      break;
    }

    case MD_BLOCK_OL: {
      auto* d = static_cast<MD_BLOCK_OL_DETAIL*>(detail);
      // Same flush as UL above.
      if (ctx->suppressDepth == 0 && ctx->liState == LiState::Pending && ctx->wordLen > 0) {
        ctx->openSynthesizedLiBlock();
        ctx->flushWord();
      }
      // Always write to the clamped slot so depth >MAX_LIST_DEPTH never reads stale state.
      {
        uint8_t slot = ctx->listSize < MAX_LIST_DEPTH ? ctx->listSize : MAX_LIST_DEPTH - 1;
        ListLevel& lv = ctx->listStack[slot];
        lv.ordered = true;
        lv.nextOrdinal = d->start;
        lv.tight = (d->is_tight != 0);
      }
      ctx->listSize++;
      if (ctx->listSize > MAX_LIST_DEPTH) ctx->listSize = MAX_LIST_DEPTH;
      break;
    }

    case MD_BLOCK_LI: {
      auto* d = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
      // Close any currently open block (e.g. the previous LI's content block).
      // This also handles nested lists where an inner LI follows an outer open block.
      if (ctx->suppressDepth == 0) ctx->closeBlock();
      // depth = number of list levels currently open
      ctx->currentListDepth = ctx->listSize > 8 ? 8 : ctx->listSize;
      ctx->enterLi(d);
      break;
    }

    case MD_BLOCK_HR: {
      if (ctx->suppressDepth > 0) break;
      ctx->closeBlock();
      ctx->sink->onHorizontalRule();
      break;
    }

    case MD_BLOCK_H: {
      auto* d = static_cast<MD_BLOCK_H_DETAIL*>(detail);
      if (ctx->suppressDepth > 0) break;
      ctx->closeBlock();
      MdBlockMeta meta;
      meta.kind = MdBlockMeta::Kind::Heading;
      meta.headingLevel = (d->level > 3) ? 3 : (uint8_t)d->level;
      meta.quoteDepth = ctx->quoteDepth;
      ctx->headingLevel = meta.headingLevel;
      ctx->blockOpen = true;
      ctx->currentMeta = meta;
      ctx->sink->onBlockStart(meta);
      break;
    }

    case MD_BLOCK_CODE: {
      if (ctx->suppressDepth > 0) break;
      ctx->closeBlock();
      MdBlockMeta meta;
      meta.kind = MdBlockMeta::Kind::CodeBlock;
      meta.quoteDepth = ctx->quoteDepth;
      ctx->inCodeBlock = true;
      ctx->blockOpen = true;
      ctx->currentMeta = meta;
      ctx->sink->onBlockStart(meta);
      break;
    }

    case MD_BLOCK_HTML:
    case MD_BLOCK_TABLE:
      ctx->suppressDepth++;
      break;

    case MD_BLOCK_P: {
      if (ctx->suppressDepth > 0) break;
      ctx->closeBlock();

      if (ctx->liState == LiState::Pending) {
        // First paragraph in a loose LI — consumes the prefix
        MdBlockMeta meta;
        meta.kind = MdBlockMeta::Kind::ListItem;
        meta.listDepth = ctx->currentListDepth;
        meta.quoteDepth = ctx->quoteDepth;
        meta.looseListItem = true;
        meta.liContinuation = false;
        memcpy(meta.prefix, ctx->pendingPrefix, sizeof(meta.prefix));
        ctx->pendingPrefix[0] = '\0';
        ctx->liState = LiState::First;
        ctx->blockOpen = true;
        ctx->currentMeta = meta;
        ctx->sink->onBlockStart(meta);
      } else if (ctx->liState == LiState::First || ctx->liState == LiState::Further) {
        // Subsequent paragraph in same LI — continuation
        MdBlockMeta meta;
        meta.kind = MdBlockMeta::Kind::ListItem;
        meta.listDepth = ctx->currentListDepth;
        meta.quoteDepth = ctx->quoteDepth;
        meta.looseListItem = true;
        meta.liContinuation = true;
        // prefix is empty for continuation
        ctx->liState = LiState::Further;
        ctx->blockOpen = true;
        ctx->currentMeta = meta;
        ctx->sink->onBlockStart(meta);
      } else {
        // Normal paragraph
        MdBlockMeta meta;
        meta.quoteDepth = ctx->quoteDepth;
        ctx->blockOpen = true;
        ctx->currentMeta = meta;
        ctx->sink->onBlockStart(meta);
      }
      break;
    }

    // Table sub-blocks: already suppressed by TABLE
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_TR:
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
      break;

    default:
      break;
  }

  return 0;
}

static int cb_leave_block(MD_BLOCKTYPE type, void* /*detail*/, void* userdata) {
  auto* ctx = static_cast<ParseContext*>(userdata);

  switch (type) {
    case MD_BLOCK_DOC:
      ctx->closeBlock();
      break;

    case MD_BLOCK_QUOTE:
      if (ctx->quoteDepth > 0) ctx->quoteDepth--;
      break;

    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
      if (ctx->listSize > 0) ctx->listSize--;
      break;

    case MD_BLOCK_LI:
      ctx->closeBlock();  // must run before resetting liState (tight-list synthesis)
      ctx->liState = LiState::None;
      break;

    case MD_BLOCK_HR:
      break;

    case MD_BLOCK_H:
      ctx->closeBlock();
      ctx->headingLevel = 0;
      break;

    case MD_BLOCK_CODE:
      if (ctx->suppressDepth == 0) {
        ctx->inCodeBlock = false;
        ctx->closeBlock();
      }
      break;

    case MD_BLOCK_HTML:
    case MD_BLOCK_TABLE:
      if (ctx->suppressDepth > 0) ctx->suppressDepth--;
      break;

    case MD_BLOCK_P:
      if (ctx->suppressDepth == 0) {
        ctx->closeBlock();
      }
      break;

    default:
      break;
  }

  return 0;
}

static int cb_enter_span(MD_SPANTYPE type, void* /*detail*/, void* userdata) {
  auto* ctx = static_cast<ParseContext*>(userdata);

  switch (type) {
    case MD_SPAN_STRONG:
      // Flush partial word before style change
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      ctx->strongDepth++;
      break;

    case MD_SPAN_EM:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      ctx->emDepth++;
      break;

    case MD_SPAN_DEL:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      ctx->delDepth++;
      break;

    case MD_SPAN_U:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      ctx->uDepth++;
      break;

    case MD_SPAN_IMG:
      ctx->suppressDepth++;
      break;

    case MD_SPAN_A:
    case MD_SPAN_CODE:
    default:
      break;
  }

  return 0;
}

static int cb_leave_span(MD_SPANTYPE type, void* /*detail*/, void* userdata) {
  auto* ctx = static_cast<ParseContext*>(userdata);

  switch (type) {
    case MD_SPAN_STRONG:
      // Flush partial word before style changes back
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      if (ctx->strongDepth > 0) ctx->strongDepth--;
      break;

    case MD_SPAN_EM:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      if (ctx->emDepth > 0) ctx->emDepth--;
      break;

    case MD_SPAN_DEL:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      if (ctx->delDepth > 0) ctx->delDepth--;
      break;

    case MD_SPAN_U:
      if (ctx->wordLen > 0 && ctx->suppressDepth == 0) {
        ctx->flushWordKeepAttach(true);
      }
      if (ctx->uDepth > 0) ctx->uDepth--;
      break;

    case MD_SPAN_IMG:
      if (ctx->suppressDepth > 0) ctx->suppressDepth--;
      break;

    case MD_SPAN_A:
    case MD_SPAN_CODE:
    default:
      break;
  }

  return 0;
}

static int cb_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
  auto* ctx = static_cast<ParseContext*>(userdata);

  if (ctx->suppressDepth > 0) return 0;

  switch (type) {
    case MD_TEXT_NULLCHAR:
      break;

    case MD_TEXT_BR:
      ctx->flushWord();
      if (ctx->blockOpen) {
        ctx->sink->onHardBreak();
      }
      break;

    case MD_TEXT_SOFTBR:
      ctx->flushWord();
      // soft break = word separator, no attach
      break;

    case MD_TEXT_HTML:
      // Inline raw HTML — discard
      break;

    case MD_TEXT_ENTITY: {
      char decoded[5] = {};
      int len = 0;
      if (decodeEntity(text, size, decoded, &len) && len > 0) {
        // Feed decoded bytes as text
        uint8_t style = ctx->currentStyleBits();
        for (int i = 0; i < len; ++i) {
          ctx->accumChar(decoded[i], style);
        }
      } else {
        // Unknown named entity — pass through verbatim
        ctx->processText(text, size);
      }
      break;
    }

    case MD_TEXT_CODE: {
      // Code block or inline code: treat as plain text
      // For code blocks, preserve line structure via onHardBreak per newline
      if (ctx->inCodeBlock) {
        uint8_t style = ctx->currentStyleBits();
        for (MD_SIZE i = 0; i < size; ++i) {
          char c = text[i];
          if (c == '\n') {
            ctx->flushWord();
            if (ctx->blockOpen) {
              ctx->sink->onHardBreak();
            }
          } else if (c == ' ' || c == '\t') {
            ctx->flushWord();
          } else {
            ctx->accumChar(c, style);
          }
        }
      } else {
        // Inline code span — plain text
        ctx->processText(text, size);
      }
      break;
    }

    case MD_TEXT_NORMAL:
    default:
      ctx->processText(text, size);
      break;
  }

  return 0;
}

// ---------------------------------------------------------------------------
// MarkdownStreamParser::parse
// ---------------------------------------------------------------------------

bool MarkdownStreamParser::parse(const char* text, size_t size, MarkdownContentSink& sink) {
  // ParseContext is ~341 bytes — too large for the ESP32-C3 task stack (256-byte local rule).
  // Allocate on the heap using nothrow new; Memory.h is host-clean (no Arduino headers).
  std::unique_ptr<ParseContext> ctxPtr(new (std::nothrow) ParseContext());
  if (!ctxPtr) {
    return false; // OOM — caller handles graceful fallback
  }
  ParseContext& ctx = *ctxPtr;
  ctx.sink = &sink;

  MD_PARSER parser = {};
  parser.abi_version = 0;
  parser.flags = MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH | MD_FLAG_TABLES;
  parser.enter_block = cb_enter_block;
  parser.leave_block = cb_leave_block;
  parser.enter_span = cb_enter_span;
  parser.leave_span = cb_leave_span;
  parser.text = cb_text;
  parser.debug_log = nullptr;
  parser.syntax = nullptr;

  int result = md_parse(text, (MD_SIZE)size, &parser, &ctx);
  return result == 0;
}

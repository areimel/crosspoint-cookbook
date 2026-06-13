#include "FrontmatterParser.h"

#include <cctype>
#include <cstring>

// ---------------------------------------------------------------------------
// RecipeMetadata::hasAny / clear
// ---------------------------------------------------------------------------

bool RecipeMetadata::hasAny() const {
  return title[0] != '\0' || servings[0] != '\0' || prep_time[0] != '\0' ||
         cook_time[0] != '\0' || total_time[0] != '\0' || tagCount > 0;
}

// Zero all fields using memset. Avoids constructing a ~401-byte temporary on
// the stack that `*this = RecipeMetadata{}` would create (ESP32-C3 rule: <256B locals).
void RecipeMetadata::clear() { memset(this, 0, sizeof(*this)); }

// ---------------------------------------------------------------------------
// UTF-8 helpers
// ---------------------------------------------------------------------------

// Returns the number of bytes of the last complete UTF-8 sequence that fits
// within [buf, buf+len). If len==0, returns 0. Used when truncating a value
// that may end mid-sequence.
static size_t utf8SafeLen(const char* buf, size_t len) {
  if (len == 0) return 0;

  // Walk backwards from the last byte to find a sequence start byte.
  // UTF-8 sequence start bytes: 0x00–0x7F (1-byte), 0xC0–0xDF (2-byte),
  // 0xE0–0xEF (3-byte), 0xF0–0xF7 (4-byte).
  // Continuation bytes: 0x80–0xBF.
  size_t end = len;
  // Find the start of the last (possibly incomplete) sequence.
  size_t seq = end;
  while (seq > 0 && (buf[seq - 1] & 0xC0) == 0x80) {
    --seq;  // continuation byte — walk back
  }
  if (seq == 0) return 0;  // all continuation bytes — degenerate

  // Determine expected length of the sequence starting at seq-1.
  unsigned char lead = (unsigned char)buf[seq - 1];
  int seqLen;
  if (lead < 0x80) {
    seqLen = 1;
  } else if (lead < 0xE0) {
    seqLen = 2;
  } else if (lead < 0xF0) {
    seqLen = 3;
  } else {
    seqLen = 4;
  }

  // Check whether the sequence starting at (seq-1) is complete within [0..end).
  size_t seqStart = seq - 1;
  if (seqStart + (size_t)seqLen <= end) {
    // Complete — include it.
    return end;
  }
  // Incomplete — exclude it.
  return seqStart;
}

// ---------------------------------------------------------------------------
// Line-reading helpers
// ---------------------------------------------------------------------------

// Reads the next line from [text+pos, text+limit). Writes a pointer to the
// line start into *lineStart and its length (excluding \n/\r\n) into *lineLen.
// Advances *pos to the start of the next line. Returns false when pos >= limit.
static bool nextLine(const char* text, size_t* pos, size_t limit, const char** lineStart,
                     size_t* lineLen) {
  if (*pos >= limit) return false;
  *lineStart = text + *pos;
  size_t start = *pos;
  // Scan to end of line.
  while (*pos < limit && text[*pos] != '\n') ++(*pos);
  size_t end = *pos;  // points at '\n' or limit
  if (*pos < limit) ++(*pos);  // consume '\n'
  // Strip trailing '\r' (CRLF support).
  if (end > start && text[end - 1] == '\r') --end;
  *lineLen = end - start;
  return true;
}

// Returns true iff [s, s+len) equals exactly "---".
static bool isExactDashes(const char* s, size_t len) {
  return len == 3 && s[0] == '-' && s[1] == '-' && s[2] == '-';
}

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------

// Trims leading and trailing ASCII whitespace from [s, s+len).
// Sets *outStart to the first non-space byte and *outLen to the trimmed length.
static void trimWhitespace(const char* s, size_t len, const char** outStart, size_t* outLen) {
  size_t i = 0;
  while (i < len && (s[i] == ' ' || s[i] == '\t')) ++i;
  size_t j = len;
  while (j > i && (s[j - 1] == ' ' || s[j - 1] == '\t')) --j;
  *outStart = s + i;
  *outLen = j - i;
}

// Copies at most (cap-1) UTF-8-safe bytes from [src, src+srcLen) into dst[cap].
// Always NUL-terminates dst.
static void copyTruncate(char* dst, size_t cap, const char* src, size_t srcLen) {
  if (cap == 0) return;
  size_t copy = srcLen < cap - 1 ? srcLen : cap - 1;
  // Back off to a safe UTF-8 boundary to avoid torn multibyte sequences.
  copy = utf8SafeLen(src, copy);
  memcpy(dst, src, copy);
  dst[copy] = '\0';
}

// Lowercase a single ASCII character (leaves non-ASCII bytes untouched).
static char asciiToLower(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// ---------------------------------------------------------------------------
// FrontmatterParser::parse
// ---------------------------------------------------------------------------

size_t FrontmatterParser::parse(const char* text, size_t size, RecipeMetadata& meta) {
  // Enforce scan cap identical to MarkdownStreamParser::frontmatterEndOffset.
  const size_t limit = size < MAX_SCAN ? size : MAX_SCAN;

  // Clear meta now so that every failure path can simply `return 0` without
  // leaving stale data. The contract is: returns 0 => meta is empty (all
  // fields zero). This avoids a ~401-byte RecipeMetadata scratch local, which
  // would exceed the ESP32-C3 <256-byte stack budget.
  meta.clear();

  // ---- Opening line: must be exactly "---" at byte 0 --------------------
  const char* lineStart;
  size_t lineLen;
  size_t pos = 0;
  if (!nextLine(text, &pos, limit, &lineStart, &lineLen)) return 0;
  if (!isExactDashes(lineStart, lineLen)) { meta.clear(); return 0; }
  // pos now points past the opening ---[\r]\n.

  // ---- Content lines: up to MAX_LINES; terminated by closing "---" ----
  //
  // Blank lines inside the block are treated as content lines that simply
  // don't parse as key:value — they are skipped but count toward the cap.
  // This is the simplest correct behaviour: it prevents the line cap from
  // being defeated by padding blank lines between real key:value pairs.
  //
  // Duplicate keys: last one wins. This is the simplest merge strategy and
  // consistent with how most YAML loaders behave on duplicate keys.

  int lineCount = 0;

  while (true) {
    if (pos >= limit) { meta.clear(); return 0; }  // limit reached without closing ---

    const char* lStart;
    size_t lLen;
    if (!nextLine(text, &pos, limit, &lStart, &lLen)) { meta.clear(); return 0; }

    // Closing "---"?
    if (isExactDashes(lStart, lLen)) {
      // Success: meta has been populated incrementally; return the offset.
      // pos now points just past the closing ---[\r]\n (or end of file).
      return pos;
    }

    // Count this line toward the cap (blank or otherwise).
    ++lineCount;
    if (lineCount > MAX_LINES) { meta.clear(); return 0; }  // too many lines before closing ---

    // Try to parse as "key: value".
    // Find the first ':'.
    const char* colon = nullptr;
    for (size_t k = 0; k < lLen; ++k) {
      if (lStart[k] == ':') {
        colon = lStart + k;
        break;
      }
    }
    if (colon == nullptr) continue;  // no ':' — silently skip (per PRD 4.3)

    // Key: everything before the colon, trimmed and lowercased.
    const char* rawKey;
    size_t rawKeyLen;
    trimWhitespace(lStart, (size_t)(colon - lStart), &rawKey, &rawKeyLen);

    // Lowercase the key into a small stack buffer (keys are short ASCII).
    // keyBuf[64] = 64 bytes; total locals in this scope are well under 256 B.
    char keyBuf[64] = {};
    size_t kLen = rawKeyLen < sizeof(keyBuf) - 1 ? rawKeyLen : sizeof(keyBuf) - 1;
    for (size_t k = 0; k < kLen; ++k) keyBuf[k] = asciiToLower(rawKey[k]);
    keyBuf[kLen] = '\0';

    // Value: everything after the colon, trimmed.
    size_t afterColon = (size_t)(colon - lStart) + 1;  // skip ':'
    const char* rawVal;
    size_t rawValLen;
    trimWhitespace(lStart + afterColon, lLen - afterColon, &rawVal, &rawValLen);

    // Dispatch on known keys — write directly into meta.
    if (strcmp(keyBuf, "title") == 0) {
      copyTruncate(meta.title, sizeof(meta.title), rawVal, rawValLen);
    } else if (strcmp(keyBuf, "servings") == 0) {
      copyTruncate(meta.servings, sizeof(meta.servings), rawVal, rawValLen);
    } else if (strcmp(keyBuf, "prep_time") == 0) {
      copyTruncate(meta.prep_time, sizeof(meta.prep_time), rawVal, rawValLen);
    } else if (strcmp(keyBuf, "cook_time") == 0) {
      copyTruncate(meta.cook_time, sizeof(meta.cook_time), rawVal, rawValLen);
    } else if (strcmp(keyBuf, "total_time") == 0) {
      copyTruncate(meta.total_time, sizeof(meta.total_time), rawVal, rawValLen);
    } else if (strcmp(keyBuf, "tags") == 0) {
      // Comma-separated list: max 6 tags, each trimmed and capped at 23+NUL.
      // Empty tags after trim are skipped. Extras beyond 6 are silently dropped.
      meta.tagCount = 0;
      const char* tp = rawVal;
      const char* tEnd = rawVal + rawValLen;
      while (tp < tEnd && meta.tagCount < 6) {
        // Find next comma.
        const char* comma = tp;
        while (comma < tEnd && *comma != ',') ++comma;

        const char* tagStart;
        size_t tagLen;
        trimWhitespace(tp, (size_t)(comma - tp), &tagStart, &tagLen);

        if (tagLen > 0) {
          copyTruncate(meta.tags[meta.tagCount], sizeof(meta.tags[0]), tagStart, tagLen);
          meta.tagCount++;
        }
        // Advance past the comma.
        tp = (comma < tEnd) ? comma + 1 : tEnd;
      }
      // Remaining tags beyond 6 are silently dropped (loop condition above).
    }
    // Unknown keys are silently skipped.
  }
}

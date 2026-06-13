#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "FrontmatterParser.h"
#include "MarkdownStreamParser.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Returns a pre-filled sentinel RecipeMetadata. Used to confirm that parse()
// clears meta on failure (new contract: returns 0 => meta is empty).
static RecipeMetadata sentinelMeta() {
  RecipeMetadata m;
  // Fill every byte with a non-zero sentinel value.
  memset(m.title, 0xAB, sizeof(m.title));
  m.title[sizeof(m.title) - 1] = '\0';  // keep valid C-string
  memset(m.servings, 0xAB, sizeof(m.servings));
  m.servings[sizeof(m.servings) - 1] = '\0';
  memset(m.prep_time, 0xAB, sizeof(m.prep_time));
  m.prep_time[sizeof(m.prep_time) - 1] = '\0';
  memset(m.cook_time, 0xAB, sizeof(m.cook_time));
  m.cook_time[sizeof(m.cook_time) - 1] = '\0';
  memset(m.total_time, 0xAB, sizeof(m.total_time));
  m.total_time[sizeof(m.total_time) - 1] = '\0';
  // Fill all tag slots with sentinel bytes so we detect partial writes.
  for (size_t i = 0; i < 6; ++i) {
    memset(m.tags[i], 0xAB, sizeof(m.tags[i]));
    m.tags[i][sizeof(m.tags[i]) - 1] = '\0';
  }
  m.tagCount = 7;  // invalid sentinel (>6)
  return m;
}

// After parse() returns 0, meta must be fully cleared (new "empty on failure"
// contract replaces the old "untouched on failure" contract).
static bool metaIsEmpty(const RecipeMetadata& m) {
  // Check a representative sample of fields — if clear() ran, all are zero.
  if (m.title[0] != '\0') return false;
  if (m.servings[0] != '\0') return false;
  if (m.prep_time[0] != '\0') return false;
  if (m.cook_time[0] != '\0') return false;
  if (m.total_time[0] != '\0') return false;
  if (m.tagCount != 0) return false;
  // Also verify every tag slot is fully zeroed.
  for (size_t i = 0; i < 6; ++i) {
    for (size_t j = 0; j < sizeof(m.tags[i]); ++j) {
      if (m.tags[i][j] != '\0') return false;
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// Test 1: EXAMPLE.md canonical frontmatter
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, ExampleMdCanonical) {
  // Frontmatter block exactly as it appears in EXAMPLE.md at repo root.
  const char* fm =
      "---\n"
      "title: Rustic Herb & Garlic Skillet Chicken\n"
      "servings: 4\n"
      "prep_time: 15 minutes\n"
      "cook_time: 35 minutes\n"
      "total_time: 50 minutes\n"
      "tags: chicken, weeknight dinner, one-pan, italian-inspired\n"
      "---\n"
      "\n"
      "# Rustic Herb & Garlic Skillet Chicken\n";

  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  // Offset must be > 0 and must point past the closing ---\n, to the empty
  // line that separates the frontmatter from the body.
  ASSERT_GT(off, 0u) << "Should detect frontmatter";
  EXPECT_EQ(memcmp(fm + off, "\n", 1), 0)
      << "Offset should land on the blank line after closing ---, off=" << off;

  // Field values.
  EXPECT_STREQ(meta.title, "Rustic Herb & Garlic Skillet Chicken");
  EXPECT_STREQ(meta.servings, "4");
  EXPECT_STREQ(meta.prep_time, "15 minutes");
  EXPECT_STREQ(meta.cook_time, "35 minutes");
  EXPECT_STREQ(meta.total_time, "50 minutes");

  // Tags: 4 tags from the comma-separated list.
  EXPECT_EQ(meta.tagCount, 4u);
  if (meta.tagCount >= 4) {
    EXPECT_STREQ(meta.tags[0], "chicken");
    EXPECT_STREQ(meta.tags[1], "weeknight dinner");
    EXPECT_STREQ(meta.tags[2], "one-pan");
    EXPECT_STREQ(meta.tags[3], "italian-inspired");
  }

  EXPECT_TRUE(meta.hasAny());
}

// ---------------------------------------------------------------------------
// Test 2: Valid minimal — title only
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, MinimalTitleOnly) {
  const char* fm = "---\ntitle: Simple Soup\n---\n# Body\n";
  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  ASSERT_GT(off, 0u);
  EXPECT_STREQ(meta.title, "Simple Soup");
  EXPECT_EQ(meta.servings[0], '\0') << "servings should be empty";
  EXPECT_EQ(meta.prep_time[0], '\0');
  EXPECT_EQ(meta.cook_time[0], '\0');
  EXPECT_EQ(meta.total_time[0], '\0');
  EXPECT_EQ(meta.tagCount, 0u);
  EXPECT_TRUE(meta.hasAny());
}

// ---------------------------------------------------------------------------
// Test 3: No frontmatter (plain markdown) — returns 0, meta cleared
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, NoFrontmatter) {
  const char* md = "# Just a heading\n\nSome paragraph text.\n";
  RecipeMetadata meta = sentinelMeta();
  size_t off = FrontmatterParser::parse(md, strlen(md), meta);

  EXPECT_EQ(off, 0u) << "Plain markdown must return 0";
  EXPECT_TRUE(metaIsEmpty(meta)) << "meta must be empty (cleared) on failure";
}

// ---------------------------------------------------------------------------
// Test 4: Missing closing ---
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, MissingClosingDashes) {
  const char* fm = "---\ntitle: Open Block\nno terminator follows\n";
  RecipeMetadata meta = sentinelMeta();
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  EXPECT_EQ(off, 0u);
  EXPECT_TRUE(metaIsEmpty(meta)) << "meta must be empty (cleared) on failure";
}

// ---------------------------------------------------------------------------
// Test 5: Opening line variants that must be rejected
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, OpeningLineVariantsRejected) {
  // Four dashes: "----"
  {
    const char* fm = "----\ntitle: x\n---\nbody";
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse(fm, strlen(fm), meta), 0u)
        << "---- must not open frontmatter";
    EXPECT_TRUE(metaIsEmpty(meta));
  }

  // Trailing space: "--- "
  {
    const char* fm = "--- \ntitle: x\n---\nbody";
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse(fm, strlen(fm), meta), 0u)
        << "\"--- \" must not open frontmatter";
    EXPECT_TRUE(metaIsEmpty(meta));
  }

  // Leading blank line
  {
    const char* fm = "\n---\ntitle: x\n---\nbody";
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse(fm, strlen(fm), meta), 0u)
        << "Leading blank line must not open frontmatter";
    EXPECT_TRUE(metaIsEmpty(meta));
  }

  // BOM (UTF-8 BOM = 0xEF 0xBB 0xBF) at byte 0: treated as body, not frontmatter.
  // The parser does not handle BOM stripping; the entire file including the BOM
  // is treated as body content.
  {
    const char* fm = "\xEF\xBB\xBF---\ntitle: x\n---\nbody";
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse(fm, strlen(fm), meta), 0u)
        << "BOM-prefixed file must not open frontmatter";
    EXPECT_TRUE(metaIsEmpty(meta));
  }
}

// ---------------------------------------------------------------------------
// Test 6: Unknown keys skipped; recognized keys around them still parsed
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, UnknownKeysSkipped) {
  const char* fm =
      "---\n"
      "author: Alice\n"         // unknown — skipped
      "title: My Stew\n"        // recognized
      "cuisine: French\n"       // unknown — skipped
      "servings: 6\n"           // recognized
      "prep time: 30 minutes\n" // space instead of underscore — must NOT populate prep_time
      "---\n";
  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  ASSERT_GT(off, 0u);
  EXPECT_STREQ(meta.title, "My Stew");
  EXPECT_STREQ(meta.servings, "6");
  EXPECT_EQ(meta.prep_time[0], '\0')
      << "\"prep time\" (space) must not populate prep_time (underscore key)";
}

// ---------------------------------------------------------------------------
// Test 7: More than 32 content lines before terminator — malformed
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, TooManyLines) {
  // Build a block with 33 key:value lines before the closing ---.
  std::string fm = "---\n";
  for (int i = 0; i < 33; ++i) {
    fm += "key";
    fm += std::to_string(i);
    fm += ": value\n";
  }
  fm += "---\n";

  RecipeMetadata meta = sentinelMeta();
  size_t off = FrontmatterParser::parse(fm.c_str(), fm.size(), meta);

  EXPECT_EQ(off, 0u) << "More than 32 lines before terminator must return 0";
  EXPECT_TRUE(metaIsEmpty(meta)) << "meta must be empty (cleared) on failure";
}

// ---------------------------------------------------------------------------
// Test 8: Tag clamping and per-tag truncation
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, TagClamping) {
  // 8 tags — only first 6 kept.
  {
    const char* fm =
        "---\n"
        "tags: a, b, c, d, e, f, g, h\n"
        "---\n";
    RecipeMetadata meta = {};
    size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);
    ASSERT_GT(off, 0u);
    EXPECT_EQ(meta.tagCount, 6u) << "Only 6 tags kept";
    EXPECT_STREQ(meta.tags[0], "a");
    EXPECT_STREQ(meta.tags[5], "f");
    // g and h are dropped.
  }

  // Per-tag truncation: tag cap is 23 chars + NUL (24 total).
  {
    // 24 ASCII 'x' chars — must be truncated to 23.
    const char* fm = "---\ntags: xxxxxxxxxxxxxxxxxxxxxxxx\n---\n";
    //                              1234567890123456789012345678901 = 24 x chars... wait
    // Let's count: "xxxxxxxxxxxxxxxxxxxxxxxx" = 24 chars
    RecipeMetadata meta = {};
    size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);
    ASSERT_GT(off, 0u);
    EXPECT_EQ(meta.tagCount, 1u);
    // Tag must be capped at 23 chars.
    EXPECT_EQ(strlen(meta.tags[0]), 23u) << "Tag must be truncated to 23 chars";
  }

  // UTF-8 tag truncation: 22 ASCII chars + 'é' (2 bytes = U+00E9 = \xC3\xA9).
  // Total = 24 bytes, cap = 23 bytes. The 'é' starts at byte 22 and would
  // need 2 bytes (22+23 = positions 22 and 23, indices 22..23 are bytes 22,23
  // of the tag value — but the buffer is only 24 bytes total including NUL,
  // so max data bytes = 23). 22 ASCII + 2 bytes of é = 24 bytes > 23, so
  // the é must be backed off entirely: stored length = 22 ASCII chars.
  {
    // Construct: 22 'a' chars + é (U+00E9 = \xC3\xA9).
    std::string tagVal(22, 'a');
    tagVal += "\xC3\xA9";  // é in UTF-8
    std::string fm = "---\ntags: " + tagVal + "\n---\n";

    RecipeMetadata meta = {};
    size_t off = FrontmatterParser::parse(fm.c_str(), fm.size(), meta);
    ASSERT_GT(off, 0u);
    EXPECT_EQ(meta.tagCount, 1u);
    // The full tag is 24 bytes (22 ASCII + 2-byte é).
    // Cap is 23 bytes → the é (2 bytes) would be torn at the cap → back off
    // to 22 bytes (the last complete sequence).
    EXPECT_EQ(strlen(meta.tags[0]), 22u)
        << "UTF-8 torn sequence must be backed off: stored length should be 22";
    // The stored bytes must all be 'a' (no torn sequence).
    for (size_t i = 0; i < strlen(meta.tags[0]); ++i) {
      EXPECT_EQ(meta.tags[0][i], 'a') << "Tag byte at " << i << " should be 'a'";
    }
  }
}

// ---------------------------------------------------------------------------
// Test 9: Whitespace trimming — key and value
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, WhitespaceTrimming) {
  const char* fm = "---\n  title :   Spaced Out  \n---\n";
  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  ASSERT_GT(off, 0u);
  EXPECT_STREQ(meta.title, "Spaced Out")
      << "Leading/trailing whitespace on key and value must be trimmed";
}

// ---------------------------------------------------------------------------
// Test 10: Value truncation — 200-char title
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, ValueTruncation) {
  // 200 ASCII 'A' chars → must be truncated to 127 (cap = 128 including NUL).
  std::string longTitle(200, 'A');
  std::string fm = "---\ntitle: " + longTitle + "\n---\n";

  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm.c_str(), fm.size(), meta);

  ASSERT_GT(off, 0u);
  EXPECT_EQ(strlen(meta.title), 127u) << "Title must be truncated to 127 chars";
  // No overflow: the 128th byte must be NUL.
  EXPECT_EQ(meta.title[127], '\0');

  // UTF-8-safe: 126 ASCII 'B' chars + 'é' (2 bytes = U+00E9 = \xC3\xA9).
  // Total = 128 bytes, cap = 127 bytes.
  // The é starts at byte 126 and would need bytes 126–127, but max stored
  // is 127 (128 - 1 for NUL). The é would cross the cap at byte 127 → back
  // off to 126 bytes.
  {
    std::string titleVal(126, 'B');
    titleVal += "\xC3\xA9";  // é
    std::string fm2 = "---\ntitle: " + titleVal + "\n---\n";

    RecipeMetadata meta2 = {};
    size_t off2 = FrontmatterParser::parse(fm2.c_str(), fm2.size(), meta2);
    ASSERT_GT(off2, 0u);
    EXPECT_EQ(strlen(meta2.title), 126u)
        << "UTF-8-torn title must back off to 126 bytes";
  }
}

// ---------------------------------------------------------------------------
// Test 11: Empty file / only "---" / empty block
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, EmptyAndMinimalBlocks) {
  // Empty file.
  {
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse("", 0, meta), 0u);
    EXPECT_TRUE(metaIsEmpty(meta)) << "Empty file: meta must be cleared on failure";
  }

  // Only "---\n" with no closing delimiter — malformed.
  {
    const char* fm = "---\n";
    RecipeMetadata meta = sentinelMeta();
    EXPECT_EQ(FrontmatterParser::parse(fm, strlen(fm), meta), 0u);
    EXPECT_TRUE(metaIsEmpty(meta)) << "No closing ---: meta must be cleared on failure";
  }

  // "---\n---\n" — empty block: valid, hasAny() false, offset past it.
  {
    const char* fm = "---\n---\n";
    RecipeMetadata meta = {};
    size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);
    ASSERT_GT(off, 0u) << "Empty block is valid frontmatter";
    EXPECT_EQ(off, strlen(fm)) << "Offset should be at end of file";
    EXPECT_FALSE(meta.hasAny()) << "Empty block: hasAny() must be false";
  }
}

// ---------------------------------------------------------------------------
// Test 12: CRLF end-to-end
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, CRLFSupport) {
  const char* fm = "---\r\ntitle: CRLF Recipe\r\nservings: 2\r\n---\r\nbody\r\n";
  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  ASSERT_GT(off, 0u);
  EXPECT_STREQ(meta.title, "CRLF Recipe");
  EXPECT_STREQ(meta.servings, "2");
  // Offset must point at "body".
  EXPECT_EQ(memcmp(fm + off, "body", 4), 0)
      << "Offset must land on body start, off=" << off;
}

// ---------------------------------------------------------------------------
// Test 13: Duplicate key — last one wins
// ---------------------------------------------------------------------------
TEST(FrontmatterParser, DuplicateKeyLastWins) {
  const char* fm =
      "---\n"
      "title: First Title\n"
      "title: Second Title\n"
      "---\n";
  RecipeMetadata meta = {};
  size_t off = FrontmatterParser::parse(fm, strlen(fm), meta);

  ASSERT_GT(off, 0u);
  EXPECT_STREQ(meta.title, "Second Title")
      << "Duplicate key: last value must win";
}

// ---------------------------------------------------------------------------
// Test 14: Consistency with MarkdownStreamParser::frontmatterEndOffset
// ---------------------------------------------------------------------------
// Both functions must return the same body-start offset for identical input.
// This test covers four representative inputs, exercising the common path,
// missing terminator, and not-at-byte-0 (leading blank line) variants.

TEST(FrontmatterParser, ConsistencyWithStreamParser) {
  struct Case {
    const char* label;
    const char* text;
  };

  // Inline EXAMPLE.md prologue (frontmatter + first heading).
  const char* examplePrologue =
      "---\n"
      "title: Rustic Herb & Garlic Skillet Chicken\n"
      "servings: 4\n"
      "prep_time: 15 minutes\n"
      "cook_time: 35 minutes\n"
      "total_time: 50 minutes\n"
      "tags: chicken, weeknight dinner, one-pan, italian-inspired\n"
      "---\n"
      "\n"
      "# Body\n";

  const char* validMinimal = "---\ntitle: Soup\n---\nbody";
  const char* missingTerminator = "---\ntitle: x\n";
  const char* notAtByte0 = "\n---\ntitle: x\n---\nbody";
  // EOF immediately after the closing "---" with no trailing newline.
  // Both parsers must agree: this is valid frontmatter, body starts at size.
  const char* eofNoNewline = "---\ntitle: x\n---";

  Case cases[] = {
      {"example prologue", examplePrologue},
      {"valid minimal", validMinimal},
      {"missing terminator", missingTerminator},
      {"not at byte 0", notAtByte0},
      {"EOF without trailing newline", eofNoNewline},
  };

  for (auto& c : cases) {
    size_t sz = strlen(c.text);

    RecipeMetadata meta = {};
    size_t fpOff = FrontmatterParser::parse(c.text, sz, meta);
    size_t spOff = MarkdownStreamParser::frontmatterEndOffset(c.text, sz);

    EXPECT_EQ(fpOff, spOff) << "Offset mismatch for case: " << c.label
                             << " (FrontmatterParser=" << fpOff
                             << ", MarkdownStreamParser=" << spOff << ")";
  }
}

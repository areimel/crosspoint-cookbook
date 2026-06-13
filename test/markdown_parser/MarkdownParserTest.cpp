#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

#include "MarkdownEvents.h"
#include "MarkdownStreamParser.h"

// ---------------------------------------------------------------------------
// RecordingSink — flattens events to a readable token list
// ---------------------------------------------------------------------------
//
// Token format:
//   "B kind=p"              paragraph block start
//   "B kind=h1"             heading (level 1)
//   "B kind=li depth=1 prefix=•"         list item first para
//   "B kind=li depth=1 loose prefix=•"   loose list item
//   "B kind=li depth=1 loose cont"       continuation (liContinuation)
//   "B kind=li depth=2 prefix=•"
//   "B kind=code"           code block
//   "W <text> <styles>"     word; styles = combination of b/i/s/u or "" for none
//   "W <text> a"            word, attach-to-previous (no style)
//   "W <text> ba"           bold + attached
//   "HB"                    hard break
//   "E"                     block end
//   "HR"                    horizontal rule

class RecordingSink : public MarkdownContentSink {
 public:
  std::vector<std::string> events;

  void onBlockStart(const MdBlockMeta& meta) override {
    char buf[128];
    const char* kindStr = "?";
    switch (meta.kind) {
      case MdBlockMeta::Kind::Paragraph:
        kindStr = "p";
        break;
      case MdBlockMeta::Kind::Heading:
        kindStr = nullptr;
        break;
      case MdBlockMeta::Kind::ListItem:
        kindStr = "li";
        break;
      case MdBlockMeta::Kind::CodeBlock:
        kindStr = "code";
        break;
    }

    if (meta.kind == MdBlockMeta::Kind::Heading) {
      snprintf(buf, sizeof(buf), "B kind=h%d", meta.headingLevel);
    } else if (meta.kind == MdBlockMeta::Kind::ListItem) {
      std::string s = "B kind=li";
      s += " depth=" + std::to_string(meta.listDepth);
      if (meta.looseListItem) s += " loose";
      if (meta.liContinuation) {
        s += " cont";
      } else {
        s += " prefix=";
        s += meta.prefix;
      }
      if (meta.quoteDepth > 0) {
        s += " q=" + std::to_string(meta.quoteDepth);
      }
      events.push_back(s);
      return;
    } else {
      if (meta.quoteDepth > 0) {
        snprintf(buf, sizeof(buf), "B kind=%s q=%d", kindStr, meta.quoteDepth);
      } else {
        snprintf(buf, sizeof(buf), "B kind=%s", kindStr);
      }
    }
    events.push_back(std::string(buf));
  }

  void onWord(const char* word, size_t len, uint8_t styleBits, bool attachToPrevious) override {
    std::string s = "W ";
    s.append(word, len);
    s += " ";
    // Style chars
    bool hasStyle = false;
    if (styleBits & MdStyle::Bold) {
      s += "b";
      hasStyle = true;
    }
    if (styleBits & MdStyle::Italic) {
      s += "i";
      hasStyle = true;
    }
    if (styleBits & MdStyle::Strike) {
      s += "s";
      hasStyle = true;
    }
    if (styleBits & MdStyle::Underline) {
      s += "u";
      hasStyle = true;
    }
    if (attachToPrevious) {
      s += "a";
      hasStyle = true;
    }
    if (!hasStyle) s += "-";
    events.push_back(s);
  }

  void onHardBreak() override { events.push_back("HB"); }

  void onBlockEnd() override { events.push_back("E"); }

  void onHorizontalRule() override { events.push_back("HR"); }
};

// Helper: run parser and return events
static std::vector<std::string> parse(const char* md) {
  RecordingSink sink;
  MarkdownStreamParser parser;
  bool ok = parser.parse(md, strlen(md), sink);
  (void)ok;
  return sink.events;
}

static bool hasEvent(const std::vector<std::string>& evts, const std::string& tok) {
  for (auto& e : evts) {
    if (e == tok) return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Test 1: Tight UL
// ---------------------------------------------------------------------------
TEST(MarkdownParser, TightUL) {
  auto evts = parse("- a\n- b");
  // Expect two list item blocks with bullet prefix, no loose flag
  EXPECT_TRUE(hasEvent(evts, "B kind=li depth=1 prefix=\xE2\x80\xA2")) << "Missing first bullet";

  // Count list item start events
  int liCount = 0;
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos) liCount++;
  }
  EXPECT_EQ(liCount, 2);

  // Should NOT have "loose" in any event
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos) {
      EXPECT_EQ(e.find("loose"), std::string::npos) << "Should not have loose: " << e;
    }
  }
}

// ---------------------------------------------------------------------------
// Test 2: Loose UL
// ---------------------------------------------------------------------------
TEST(MarkdownParser, LooseUL) {
  auto evts = parse("- a\n\n- b");
  // Both items should have looseListItem=true
  int looseCount = 0;
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos && e.find("loose") != std::string::npos &&
        e.find("cont") == std::string::npos) {
      looseCount++;
    }
  }
  EXPECT_EQ(looseCount, 2) << "Both items should be loose";

  // Prefixes should appear (not continuation)
  EXPECT_TRUE(hasEvent(evts, "B kind=li depth=1 loose prefix=\xE2\x80\xA2"));
}

// ---------------------------------------------------------------------------
// Test 3: Multi-paragraph list item
// ---------------------------------------------------------------------------
TEST(MarkdownParser, MultiParaListItem) {
  // Use loose list to force separate paragraphs in same LI
  auto evts = parse("- a\n\n  cont");

  // Find a continuation block
  bool foundCont = false;
  bool foundFirst = false;
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos) {
      if (e.find("cont") != std::string::npos) {
        foundCont = true;
        EXPECT_EQ(e.find("prefix"), std::string::npos) << "Continuation should have no prefix field";
      } else if (e.find("prefix") != std::string::npos) {
        foundFirst = true;
      }
    }
  }
  EXPECT_TRUE(foundFirst) << "Should have first item with prefix";
  EXPECT_TRUE(foundCont) << "Should have continuation block";

  // Continuation depth should also be 1
  for (auto& e : evts) {
    // Only look at block-start events (not word events that contain "cont" as text)
    if (e.find("B kind=li") == 0 && e.find("cont") != std::string::npos) {
      EXPECT_NE(e.find("depth=1"), std::string::npos) << "Continuation block should have depth=1: " << e;
    }
  }
}

// ---------------------------------------------------------------------------
// Test 4: Nested lists depths 1/2/3
// ---------------------------------------------------------------------------
TEST(MarkdownParser, NestedListDepths) {
  const char* md = "- a\n  - b\n    1. c\n";
  auto evts = parse(md);

  bool foundDepth1 = false, foundDepth2 = false, foundDepth3 = false;
  bool foundBullet1 = false, foundBullet2 = false, foundOrdinal = false;
  for (auto& e : evts) {
    if (e.find("B kind=li") == std::string::npos) continue;
    if (e.find("depth=1") != std::string::npos) {
      foundDepth1 = true;
      if (e.find("prefix=\xE2\x80\xA2") != std::string::npos) foundBullet1 = true;
    }
    if (e.find("depth=2") != std::string::npos) {
      foundDepth2 = true;
      if (e.find("prefix=\xE2\x80\xA2") != std::string::npos) foundBullet2 = true;
    }
    if (e.find("depth=3") != std::string::npos) {
      foundDepth3 = true;
      if (e.find("prefix=1.") != std::string::npos) foundOrdinal = true;
    }
  }
  EXPECT_TRUE(foundDepth1);
  EXPECT_TRUE(foundDepth2);
  EXPECT_TRUE(foundDepth3);
  EXPECT_TRUE(foundBullet1);
  EXPECT_TRUE(foundBullet2);
  EXPECT_TRUE(foundOrdinal);
}

// ---------------------------------------------------------------------------
// Test 5: OL starting number
// ---------------------------------------------------------------------------
TEST(MarkdownParser, OLStartNumber) {
  auto evts = parse("3. x\n4. y\n");
  EXPECT_TRUE(hasEvent(evts, "B kind=li depth=1 prefix=3."));
  EXPECT_TRUE(hasEvent(evts, "B kind=li depth=1 prefix=4."));
}

// ---------------------------------------------------------------------------
// Test 6: Task items
// ---------------------------------------------------------------------------
TEST(MarkdownParser, TaskItems) {
  auto evts = parse("- [ ] a\n- [x] b\n- [X] c\n");
  EXPECT_TRUE(hasEvent(evts, "B kind=li depth=1 prefix=[ ]"));

  int xCount = 0;
  for (auto& e : evts) {
    if (e == "B kind=li depth=1 prefix=[x]") xCount++;
  }
  EXPECT_EQ(xCount, 2) << "Both [x] and [X] should map to [x]";
}

// ---------------------------------------------------------------------------
// Test 7: Emphasis nesting
// ---------------------------------------------------------------------------
TEST(MarkdownParser, EmphasisNesting) {
  {
    // ***both*** — bold+italic
    auto evts = parse("***both***");
    bool foundBoldItalic = false;
    for (auto& e : evts) {
      if (e.find("W ") == 0 && e.find("bi") != std::string::npos) {
        foundBoldItalic = true;
      }
    }
    EXPECT_TRUE(foundBoldItalic) << "***both*** should have bold+italic word";
  }

  {
    // **b *bi* b2** — outer bold, inner bold+italic
    auto evts = parse("**b *bi* b2**");
    bool foundBold = false, foundBoldItalic = false;
    for (auto& e : evts) {
      if (e == "W b b") foundBold = true;
      if (e.find("W bi") != std::string::npos && e.find("bi") != std::string::npos) {
        // "bi" in style position
        if (e == "W bi bi" || e == "W bi bia") foundBoldItalic = true;
      }
      if (e == "W bi bi") foundBoldItalic = true;
    }
    EXPECT_TRUE(foundBold) << "b should be just bold";
    EXPECT_TRUE(foundBoldItalic) << "bi should be bold+italic";
  }
}

// ---------------------------------------------------------------------------
// Test 8: Mid-word spans
// ---------------------------------------------------------------------------
TEST(MarkdownParser, MidWordSpans) {
  // ab**cd**ef
  // Expected: W ab - / W cd ba / W ef a
  auto evts = parse("ab**cd**ef");

  // Find the word events
  std::vector<std::string> wordEvts;
  for (auto& e : evts) {
    if (e.find("W ") == 0) wordEvts.push_back(e);
  }

  ASSERT_GE(wordEvts.size(), 3u) << "Should have 3 word fragments";
  // First: ab, no style, not attached
  EXPECT_EQ(wordEvts[0], "W ab -");
  // Second: cd, bold, attached
  EXPECT_EQ(wordEvts[1], "W cd ba");
  // Third: ef, not bold (span closed before this fragment), attached to cd
  EXPECT_EQ(wordEvts[2], "W ef a");
}

// ---------------------------------------------------------------------------
// Test 9: Strikethrough
// ---------------------------------------------------------------------------
TEST(MarkdownParser, Strikethrough) {
  auto evts = parse("~~gone~~");
  bool foundStrike = false;
  for (auto& e : evts) {
    if (e.find("W gone") == 0 && e.find("s") != std::string::npos) {
      foundStrike = true;
    }
  }
  EXPECT_TRUE(foundStrike) << "~~gone~~ should produce word with Strike bit";
}

// ---------------------------------------------------------------------------
// Test 10: Headings
// ---------------------------------------------------------------------------
TEST(MarkdownParser, Headings) {
  {
    auto evts = parse("# A");
    EXPECT_TRUE(hasEvent(evts, "B kind=h1"));
    bool foundBoldA = false;
    for (auto& e : evts) {
      if (e == "W A b") foundBoldA = true;
    }
    EXPECT_TRUE(foundBoldA) << "Heading words should be bold";
  }

  {
    // #### D — level 4 clamped to 3
    auto evts = parse("#### D");
    EXPECT_TRUE(hasEvent(evts, "B kind=h3")) << "H4 should be clamped to H3";
    bool foundBold = false;
    for (auto& e : evts) {
      if (e == "W D b") foundBold = true;
    }
    EXPECT_TRUE(foundBold);
  }
}

// ---------------------------------------------------------------------------
// Test 11: HR ordering
// ---------------------------------------------------------------------------
TEST(MarkdownParser, HROrdering) {
  auto evts = parse("a\n\n---\n\nb");
  // Expected order: B, W a, E, HR, B, W b, E
  auto it = evts.begin();

  // Find B (paragraph)
  while (it != evts.end() && it->find("B kind=p") == std::string::npos) ++it;
  ASSERT_NE(it, evts.end()) << "Should have first paragraph";
  ++it;
  // Should be word "a"
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(*it, "W a -");
  ++it;
  // Should be E
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(*it, "E");
  ++it;
  // Should be HR
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(*it, "HR");
  ++it;
  // Should be B
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(it->find("B kind=p"), 0u);
  ++it;
  // Should be word "b"
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(*it, "W b -");
  ++it;
  // Should be E
  ASSERT_NE(it, evts.end());
  EXPECT_EQ(*it, "E");
}

// ---------------------------------------------------------------------------
// Test 12: Blockquotes
// ---------------------------------------------------------------------------
TEST(MarkdownParser, Blockquotes) {
  auto evts = parse("> q *i*\n>> deep\n");

  // Find quoteDepth=1 block
  bool foundQ1 = false, foundQ2 = false;
  for (auto& e : evts) {
    if (e.find("q=1") != std::string::npos) foundQ1 = true;
    if (e.find("q=2") != std::string::npos) foundQ2 = true;
  }
  EXPECT_TRUE(foundQ1) << "Should have quoteDepth=1 content";
  EXPECT_TRUE(foundQ2) << "Should have quoteDepth=2 content";

  // Italic word 'i' should NOT have auto-italic from quote — only italic from *...*
  bool foundItalicI = false;
  for (auto& e : evts) {
    if ((e == "W i i" || e == "W i ia") && foundQ1) foundItalicI = true;
    if (e == "W i i" || e == "W i ia") foundItalicI = true;
  }
  EXPECT_TRUE(foundItalicI) << "i should have italic from em span only";

  // 'q' should not have italic
  for (auto& e : evts) {
    if (e.find("W q") == 0) {
      EXPECT_EQ(e.find("i"), std::string::npos) << "q should not be auto-italic from quote";
    }
  }
}

// ---------------------------------------------------------------------------
// Test 13: Quote + list compose
// ---------------------------------------------------------------------------
TEST(MarkdownParser, QuoteAndListCompose) {
  auto evts = parse("> - item\n");

  bool foundQuoteList = false;
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos && e.find("depth=1") != std::string::npos &&
        e.find("q=1") != std::string::npos) {
      foundQuoteList = true;
    }
  }
  EXPECT_TRUE(foundQuoteList) << "Should have a list item with both depth=1 and q=1";
}

// ---------------------------------------------------------------------------
// Test 14: Hard vs soft break
// ---------------------------------------------------------------------------
TEST(MarkdownParser, HardVsSoftBreak) {
  {
    // Two trailing spaces before newline = hard break
    auto evts = parse("a  \nb");
    bool foundHB = hasEvent(evts, "HB");
    EXPECT_TRUE(foundHB) << "Two trailing spaces should produce HardBreak";
  }

  {
    // Plain newline = soft break = word separator, second word not attached
    auto evts = parse("a\nb");
    bool foundHB = hasEvent(evts, "HB");
    EXPECT_FALSE(foundHB) << "Plain newline should not produce HardBreak";

    // Both words should be present and b should not be attached
    bool foundA = false, foundB = false;
    for (auto& e : evts) {
      if (e == "W a -") foundA = true;
      if (e == "W b -") foundB = true;
    }
    EXPECT_TRUE(foundA);
    EXPECT_TRUE(foundB);
  }
}

// ---------------------------------------------------------------------------
// Test 15: Link and image suppression
// ---------------------------------------------------------------------------
TEST(MarkdownParser, LinkAndImageSuppression) {
  auto evts = parse("[t](u) ![alt](i)");

  // Link text "t" should pass through
  bool foundT = false;
  for (auto& e : evts) {
    if (e.find("W t") == 0) foundT = true;
  }
  EXPECT_TRUE(foundT) << "Link text should be emitted";

  // Image alt text "alt" should be suppressed
  bool foundAlt = false;
  for (auto& e : evts) {
    if (e.find("W alt") == 0) foundAlt = true;
  }
  EXPECT_FALSE(foundAlt) << "Image alt text should be suppressed";
}

// ---------------------------------------------------------------------------
// Test 16: Table and raw HTML block suppression
// ---------------------------------------------------------------------------
TEST(MarkdownParser, TableAndHtmlBlockSuppression) {
  // Raw HTML block: all content must be suppressed
  {
    const char* html = "<div>\nhello\n</div>\n";
    auto evts = parse(html);

    for (auto& e : evts) {
      EXPECT_EQ(e.find("W "), std::string::npos) << "HTML block should produce no words: " << e;
    }
  }

  // Pipe table between two paragraphs: table content must be fully suppressed;
  // only the surrounding paragraph words must appear.
  {
    const char* md =
        "before\n"
        "\n"
        "| a | b |\n"
        "|---|---|\n"
        "| c | d |\n"
        "\n"
        "after\n";
    auto evts = parse(md);

    // "before" and "after" must be present
    bool foundBefore = false, foundAfter = false;
    for (auto& e : evts) {
      if (e.find("W before") == 0) foundBefore = true;
      if (e.find("W after") == 0) foundAfter = true;
    }
    EXPECT_TRUE(foundBefore) << "Paragraph before table should be emitted";
    EXPECT_TRUE(foundAfter) << "Paragraph after table should be emitted";

    // None of the table cell words (a, b, c, d) nor any pipe character
    // should appear in the event stream.  Only "before" and "after" are allowed.
    for (auto& e : evts) {
      if (e.find("W ") != 0) continue;  // only word events
      bool allowed = (e.find("W before") == 0) || (e.find("W after") == 0);
      EXPECT_TRUE(allowed) << "Unexpected word from table content: " << e;
    }
  }
}

// ---------------------------------------------------------------------------
// Test 17: Empty input
// ---------------------------------------------------------------------------
TEST(MarkdownParser, EmptyInput) {
  RecordingSink sink;
  MarkdownStreamParser parser;
  bool ok = parser.parse("", 0, sink);
  EXPECT_TRUE(ok);
  EXPECT_TRUE(sink.events.empty());
}

// ---------------------------------------------------------------------------
// Test 18: frontmatterEndOffset — valid cases
// ---------------------------------------------------------------------------
TEST(MarkdownParser, FrontmatterEndOffsetValid) {
  {
    const char* fm = "---\ntitle: x\n---\nbody";
    size_t sz = strlen(fm);
    size_t off = MarkdownStreamParser::frontmatterEndOffset(fm, sz);
    // "body" starts immediately after the closing ---\n
    // ---\n (4) + title: x\n (9) + ---\n (4) = 17
    EXPECT_GT(off, 0u) << "Should detect frontmatter";
    EXPECT_EQ(memcmp(fm + off, "body", 4), 0) << "Offset should point to body, off=" << off;
  }

  {
    // CRLF variant
    const char* fm = "---\r\ntitle: x\r\n---\r\nbody";
    size_t sz = strlen(fm);
    size_t off = MarkdownStreamParser::frontmatterEndOffset(fm, sz);
    EXPECT_GT(off, 0u) << "CRLF frontmatter should be recognized";
    EXPECT_EQ(memcmp(fm + off, "body", 4), 0);
  }
}

// ---------------------------------------------------------------------------
// Test 19: frontmatterEndOffset — malformed cases
// ---------------------------------------------------------------------------
TEST(MarkdownParser, FrontmatterEndOffsetMalformed) {
  {
    // No closing ---
    const char* fm = "---\ntitle: x\n";
    EXPECT_EQ(MarkdownStreamParser::frontmatterEndOffset(fm, strlen(fm)), 0u);
  }

  {
    // Not at byte 0 (leading blank line)
    const char* fm = "\n---\ntitle: x\n---\nbody";
    EXPECT_EQ(MarkdownStreamParser::frontmatterEndOffset(fm, strlen(fm)), 0u);
  }

  {
    // Closing beyond 2048 bytes
    std::string big = "---\n";
    big += std::string(2048, 'x');  // More than 2048 bytes of content
    big += "\n---\nbody";
    EXPECT_EQ(MarkdownStreamParser::frontmatterEndOffset(big.c_str(), big.size()), 0u);
  }
}

// ---------------------------------------------------------------------------
// Test 20: Frontmatter-only file
// ---------------------------------------------------------------------------
TEST(MarkdownParser, FrontmatterOnly) {
  const char* fm = "---\ntitle: x\n---\n";
  size_t sz = strlen(fm);
  size_t off = MarkdownStreamParser::frontmatterEndOffset(fm, sz);
  EXPECT_EQ(off, sz) << "Offset should equal file size for frontmatter-only";

  // Parsing the body (empty string) should produce zero events
  RecordingSink sink;
  MarkdownStreamParser parser;
  bool ok = parser.parse(fm + off, sz - off, sink);
  EXPECT_TRUE(ok);
  EXPECT_TRUE(sink.events.empty());
}

// ---------------------------------------------------------------------------
// Test 21: Entity decoding
// ---------------------------------------------------------------------------
TEST(MarkdownParser, EntityDecoding) {
  auto evts = parse("a &amp; b &#233; &#x41;");

  // Should have words: a, &, b, é, A
  bool foundAmp = false, foundE = false, foundA_cap = false;
  for (auto& e : evts) {
    if (e == "W & -") foundAmp = true;
    // é = U+00E9 = \xC3\xA9 in UTF-8
    if (e == "W \xC3\xA9 -") foundE = true;
    if (e == "W A -") foundA_cap = true;
  }
  EXPECT_TRUE(foundAmp) << "&amp; should decode to &";
  EXPECT_TRUE(foundE) << "&#233; should decode to é (U+00E9)";
  EXPECT_TRUE(foundA_cap) << "&#x41; should decode to A";
}

// ---------------------------------------------------------------------------
// Test 22: Lazy continuation
// ---------------------------------------------------------------------------
TEST(MarkdownParser, LazyContinuation) {
  // "- item\ncontinued" — continuation joins the same LI block (not a new block)
  auto evts = parse("- item\ncontinued");

  // Should have only one list item block start
  int liCount = 0;
  for (auto& e : evts) {
    if (e.find("B kind=li") != std::string::npos) liCount++;
  }
  EXPECT_EQ(liCount, 1) << "Lazy continuation should be part of same LI block";

  // Both words should appear
  bool foundItem = false, foundContinued = false;
  for (auto& e : evts) {
    if (e.find("W item") == 0) foundItem = true;
    if (e.find("W continued") == 0) foundContinued = true;
  }
  EXPECT_TRUE(foundItem);
  EXPECT_TRUE(foundContinued);
}

// ---------------------------------------------------------------------------
// Test 23: List depth >8 clamping (BUG 2 regression)
// ---------------------------------------------------------------------------
TEST(MarkdownParser, ListDepthClamp) {
  // Build a 9-level nested unordered list.
  // Each level adds two spaces of indentation.
  const char* md =
      "- l1\n"
      "  - l2\n"
      "    - l3\n"
      "      - l4\n"
      "        - l5\n"
      "          - l6\n"
      "            - l7\n"
      "              - l8\n"
      "                - l9\n";

  auto evts = parse(md);

  // Must have at least one event — parser must not crash.
  ASSERT_FALSE(evts.empty()) << "Parser should produce output for deeply nested list";

  // Find the deepest list item (the one with the highest depth= value).
  int maxDepth = 0;
  std::string deepestEvent;
  for (auto& e : evts) {
    if (e.find("B kind=li") == std::string::npos) continue;
    auto pos = e.find("depth=");
    if (pos == std::string::npos) continue;
    int d = std::stoi(e.substr(pos + 6));
    if (d > maxDepth) {
      maxDepth = d;
      deepestEvent = e;
    }
  }

  // Depth must be clamped to MAX_LIST_DEPTH (8).
  EXPECT_EQ(maxDepth, 8) << "Depth should be clamped at 8, deepest event: " << deepestEvent;

  // The deepest item must have a sane bullet prefix (not an ordinal, not garbage).
  EXPECT_NE(deepestEvent.find("prefix=\xE2\x80\xA2"), std::string::npos)
      << "Deepest item should have bullet prefix: " << deepestEvent;
}

// ---------------------------------------------------------------------------
// Test 24: frontmatterEndOffset — additional malformed cases (TEST 3)
// ---------------------------------------------------------------------------
TEST(MarkdownParser, FrontmatterEndOffsetAdditionalMalformed) {
  {
    // Four dashes "----" at the start — must NOT be treated as frontmatter opener.
    const char* fm = "----\ntitle: x\n---\nbody";
    EXPECT_EQ(MarkdownStreamParser::frontmatterEndOffset(fm, strlen(fm)), 0u)
        << "---- (four dashes) should not open frontmatter";
  }

  {
    // "--- " (three dashes followed by a trailing space then newline) — must NOT match.
    const char* fm = "--- \ntitle: x\n---\nbody";
    EXPECT_EQ(MarkdownStreamParser::frontmatterEndOffset(fm, strlen(fm)), 0u)
        << "\"--- \" (trailing space) should not open frontmatter";
  }
}

// ---------------------------------------------------------------------------
// Test 25: Pending-attach reset on separator flush (BUG 1 regression)
// ---------------------------------------------------------------------------
TEST(MarkdownParser, PendingAttachResetOnSeparator) {
  {
    // "*a* b" — after the EM span closes, a space separates the words.
    // Word "b" must NOT be attached to "a".
    auto evts = parse("*a* b");

    std::vector<std::string> wordEvts;
    for (auto& e : evts) {
      if (e.find("W ") == 0) wordEvts.push_back(e);
    }

    // Should have two word events: "a" (italic) and "b" (plain, not attached).
    ASSERT_GE(wordEvts.size(), 2u) << "Should have words a and b";

    // Find "b" — it must not have the 'a' (attach) suffix.
    bool foundB = false;
    for (auto& w : wordEvts) {
      if (w.find("W b") == 0) {
        foundB = true;
        EXPECT_EQ(w, "W b -") << "Word 'b' after space should NOT be attached: " << w;
      }
    }
    EXPECT_TRUE(foundB) << "Word 'b' should be present";
  }

  {
    // "*a*b" — no space, the EM span closes mid-word.
    // Word "b" (the non-italic fragment of the same token) MUST be attached.
    auto evts = parse("*a*b");

    std::vector<std::string> wordEvts;
    for (auto& e : evts) {
      if (e.find("W ") == 0) wordEvts.push_back(e);
    }

    // Should have two fragments: "a" (italic) and "b" (plain, attached).
    ASSERT_GE(wordEvts.size(), 2u) << "Should have fragments a and b";

    bool foundBAttached = false;
    for (auto& w : wordEvts) {
      if (w.find("W b") == 0) {
        foundBAttached = true;
        EXPECT_EQ(w, "W b a") << "Fragment 'b' after inline span close should be attached: " << w;
      }
    }
    EXPECT_TRUE(foundBAttached) << "Fragment 'b' should be present and attached";
  }
}

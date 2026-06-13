#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "FrontmatterHeader.h"
#include "FrontmatterParser.h"
#include "MarkdownEvents.h"

// ---------------------------------------------------------------------------
// RecordingSink — reuses the same token format as MarkdownParserTest.cpp
// ---------------------------------------------------------------------------
//
// Token format (same as MarkdownParserTest):
//   "B kind=p"      paragraph
//   "B kind=h1"     heading level 1
//   "W <text> <styles>"  word (b=bold, i=italic, a=attach, - = no style)
//   "E"             block end
//   "HR"            horizontal rule

class RecordingSink : public MarkdownContentSink {
 public:
  std::vector<std::string> events;

  void onBlockStart(const MdBlockMeta& meta) override {
    char buf[64];
    if (meta.kind == MdBlockMeta::Kind::Heading) {
      snprintf(buf, sizeof(buf), "B kind=h%d", meta.headingLevel);
    } else if (meta.kind == MdBlockMeta::Kind::Paragraph) {
      snprintf(buf, sizeof(buf), "B kind=p");
    } else {
      snprintf(buf, sizeof(buf), "B kind=?");
    }
    events.push_back(std::string(buf));
  }

  void onWord(const char* word, size_t len, uint8_t styleBits, bool attachToPrevious) override {
    std::string s = "W ";
    s.append(word, len);
    s += " ";
    bool hasStyle = false;
    if (styleBits & MdStyle::Bold) {
      s += "b";
      hasStyle = true;
    }
    if (styleBits & MdStyle::Italic) {
      s += "i";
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

static FrontmatterLabels defaultLabels() {
  return FrontmatterLabels{"Servings", "Prep time", "Cook time", "Total time", "Tags"};
}

// ---------------------------------------------------------------------------
// Test 1: Full metadata — event sequence in order
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, FullMetadata) {
  RecipeMetadata meta = {};
  const char* fm =
      "---\n"
      "title: Herb Chicken\n"
      "servings: 4\n"
      "prep_time: 15 minutes\n"
      "cook_time: 35 minutes\n"
      "total_time: 50 minutes\n"
      "tags: chicken, herbs\n"
      "---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // Title block first: H1 block
  ASSERT_FALSE(sink.events.empty());
  EXPECT_EQ(sink.events[0], "B kind=h1") << "First event must be H1 block start";

  // Find title words (should be bold)
  bool foundHerbBold = false, foundChickenBold = false;
  for (auto& e : sink.events) {
    if (e == "W Herb b") foundHerbBold = true;
    if (e == "W Chicken b") foundChickenBold = true;
  }
  EXPECT_TRUE(foundHerbBold) << "Title word 'Herb' must be bold";
  EXPECT_TRUE(foundChickenBold) << "Title word 'Chicken' must be bold";

  // The last event must be HR
  EXPECT_EQ(sink.events.back(), "HR") << "Last event must be HR";

  // Should have a servings paragraph
  bool foundServingsLabel = false;
  for (auto& e : sink.events) {
    if (e.find("W Servings:") == 0) foundServingsLabel = true;
  }
  EXPECT_TRUE(foundServingsLabel) << "Should have 'Servings:' word";

  // Should have a tags paragraph
  bool foundTagsLabel = false;
  for (auto& e : sink.events) {
    if (e.find("W Tags:") == 0) foundTagsLabel = true;
  }
  EXPECT_TRUE(foundTagsLabel) << "Should have 'Tags:' word";

  // Tags: "chicken," with comma attached, "herbs" without comma
  bool foundChickenComma = false, foundHerbsPlain = false;
  for (auto& e : sink.events) {
    if (e == "W chicken, -") foundChickenComma = true;
    if (e == "W herbs -") foundHerbsPlain = true;
  }
  EXPECT_TRUE(foundChickenComma) << "'chicken,' (with comma) should be emitted as one word";
  EXPECT_TRUE(foundHerbsPlain) << "Last tag 'herbs' should have no comma";
}

// ---------------------------------------------------------------------------
// Test 2: Paragraph line order — servings before prep before cook before total
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, ParagraphLineOrder) {
  RecipeMetadata meta = {};
  const char* fm =
      "---\n"
      "title: Soup\n"
      "servings: 2\n"
      "prep_time: 10 min\n"
      "cook_time: 20 min\n"
      "total_time: 30 min\n"
      "---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // Collect the positions of "Servings:", "Prep", "Cook", "Total", "HR"
  int servPos = -1, prepPos = -1, cookPos = -1, totalPos = -1, hrPos = -1;
  for (int i = 0; i < (int)sink.events.size(); ++i) {
    const auto& e = sink.events[i];
    if (e.find("W Servings:") == 0 && servPos < 0) servPos = i;
    if (e.find("W Prep") == 0 && prepPos < 0) prepPos = i;
    if (e.find("W Cook") == 0 && cookPos < 0) cookPos = i;
    if (e.find("W Total") == 0 && totalPos < 0) totalPos = i;
    if (e == "HR") hrPos = i;
  }

  EXPECT_GT(servPos, 0) << "Servings label must be present";
  EXPECT_GT(prepPos, servPos) << "Prep time must follow servings";
  EXPECT_GT(cookPos, prepPos) << "Cook time must follow prep time";
  EXPECT_GT(totalPos, cookPos) << "Total time must follow cook time";
  EXPECT_GT(hrPos, totalPos) << "HR must be last";
}

// ---------------------------------------------------------------------------
// Test 3: Partial metadata — title only → title + HR, no empty lines
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, TitleOnly) {
  RecipeMetadata meta = {};
  const char* fm = "---\ntitle: Simple Soup\n---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // Must have an H1 block start, title words, an E, then HR
  ASSERT_FALSE(sink.events.empty());
  EXPECT_EQ(sink.events.front(), "B kind=h1");
  EXPECT_EQ(sink.events.back(), "HR");

  // No paragraph blocks (no servings/prep/cook/total/tags)
  for (auto& e : sink.events) {
    EXPECT_NE(e, "B kind=p") << "No paragraph blocks when only title is present";
  }
}

// ---------------------------------------------------------------------------
// Test 4: Tags only — tags line + HR, no title block
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, TagsOnly) {
  RecipeMetadata meta = {};
  const char* fm = "---\ntags: quick, easy\n---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // No H1 block
  for (auto& e : sink.events) {
    EXPECT_NE(e, "B kind=h1") << "No H1 block when title is absent";
  }

  // Must have a paragraph block (for tags)
  bool foundPara = false;
  for (auto& e : sink.events) {
    if (e == "B kind=p") foundPara = true;
  }
  EXPECT_TRUE(foundPara) << "Tags line must produce a paragraph block";

  // Must end with HR
  EXPECT_EQ(sink.events.back(), "HR");

  // Both tags present: "quick," then "easy"
  bool foundQuickComma = false, foundEasy = false;
  for (auto& e : sink.events) {
    if (e == "W quick, -") foundQuickComma = true;
    if (e == "W easy -") foundEasy = true;
  }
  EXPECT_TRUE(foundQuickComma) << "'quick,' should have comma attached";
  EXPECT_TRUE(foundEasy) << "Last tag 'easy' without comma";
}

// ---------------------------------------------------------------------------
// Test 5: Empty meta — zero events emitted
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, EmptyMeta) {
  RecipeMetadata meta = {};  // all fields zeroed = hasAny() false
  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());
  EXPECT_TRUE(sink.events.empty()) << "Empty meta must produce zero events";
}

// ---------------------------------------------------------------------------
// Test 6: Long title tokenization — each word emitted separately as bold
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, LongTitleTokenization) {
  RecipeMetadata meta = {};
  // Build title near the 127-char cap: "Word0 Word1 ... WordN"
  const char* fm = "---\ntitle: Roasted Garlic And Herb Chicken With Lemon Butter Sauce\n---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // Count bold word events inside the H1 block (between "B kind=h1" and first "E")
  bool inH1 = false;
  int boldWordCount = 0;
  for (auto& e : sink.events) {
    if (e == "B kind=h1") {
      inH1 = true;
      continue;
    }
    if (inH1 && e == "E") {
      inH1 = false;
      break;
    }
    if (inH1 && e.find("W ") == 0 && e.find(" b") != std::string::npos) {
      boldWordCount++;
    }
  }
  // Title has 10 words: "Roasted Garlic And Herb Chicken With Lemon Butter Sauce" (9 words)
  // Actually: "Roasted Garlic And Herb Chicken With Lemon Butter Sauce" = 9 words
  EXPECT_GE(boldWordCount, 9) << "All title words must be emitted as bold";
}

// ---------------------------------------------------------------------------
// Test 7: Label with spaces — multi-word label tokenized into multiple words
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, LabelWithSpaces) {
  RecipeMetadata meta = {};
  const char* fm = "---\nprep_time: 10 minutes\n---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  // Use a multi-word label to check tokenization
  FrontmatterLabels labels{"Servings", "Prep time", "Cook time", "Total time", "Tags"};
  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, labels);

  // "Prep time:" should be tokenized into "Prep" and "time:" as two separate words
  bool foundPrep = false, foundTimeColon = false;
  for (auto& e : sink.events) {
    if (e == "W Prep -") foundPrep = true;
    if (e == "W time: -") foundTimeColon = true;
  }
  EXPECT_TRUE(foundPrep) << "'Prep' should be a separate word token";
  EXPECT_TRUE(foundTimeColon) << "'time:' (last word with colon) should be a separate word token";
}

// ---------------------------------------------------------------------------
// Test 8: Single tag — no comma appended
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, SingleTag) {
  RecipeMetadata meta = {};
  const char* fm = "---\ntags: vegan\n---\n";
  FrontmatterParser::parse(fm, strlen(fm), meta);

  RecordingSink sink;
  FrontmatterHeader::emit(sink, meta, defaultLabels());

  // "vegan" must have no comma
  bool foundVeganPlain = false, foundVeganComma = false;
  for (auto& e : sink.events) {
    if (e == "W vegan -") foundVeganPlain = true;
    if (e.find("W vegan,") == 0) foundVeganComma = true;
  }
  EXPECT_TRUE(foundVeganPlain) << "Single tag 'vegan' must have no comma";
  EXPECT_FALSE(foundVeganComma) << "Single tag must not have a comma appended";
}

// ---------------------------------------------------------------------------
// Test 9: HR is always the final event when hasAny() is true
// ---------------------------------------------------------------------------
TEST(FrontmatterHeader, HRAlwaysLast) {
  // Servings only (no title, no tags)
  {
    RecipeMetadata meta = {};
    const char* fm = "---\nservings: 6\n---\n";
    FrontmatterParser::parse(fm, strlen(fm), meta);

    RecordingSink sink;
    FrontmatterHeader::emit(sink, meta, defaultLabels());

    ASSERT_FALSE(sink.events.empty());
    EXPECT_EQ(sink.events.back(), "HR") << "HR must always be the final event";
  }
}

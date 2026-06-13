#pragma once
#include "FrontmatterParser.h"

class MarkdownContentSink;

// Localized labels for the metadata header (caller passes tr() results;
// keeps this layer free of the firmware i18n dependency for host tests).
struct FrontmatterLabels {
  const char* servings;   // e.g. "Servings"
  const char* prepTime;   // e.g. "Prep time"
  const char* cookTime;   // e.g. "Cook time"
  const char* totalTime;  // e.g. "Total time"
  const char* tags;       // e.g. "Tags"
};

class FrontmatterHeader {
 public:
  // Emits the page-1 metadata header as synthesized sink events (PRD FR-10):
  // title (bold, centered, heading-1 styling), then one line each for
  // servings/prep/cook/total (only fields that are non-empty), then a tags
  // line, then a horizontal rule. Emits nothing when !meta.hasAny().
  static void emit(MarkdownContentSink& sink, const RecipeMetadata& meta, const FrontmatterLabels& labels);
};

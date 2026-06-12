#pragma once

#include <Markdown.h>
#include <MarkdownPagesCache.h>

#include <memory>

#include "activities/Activity.h"

class MarkdownReaderActivity final : public Activity {
  std::unique_ptr<Markdown> md;
  std::unique_ptr<MarkdownPagesCache> pagesCache;

  int currentPage = 0;
  int totalPages = 0;
  int pagesUntilFullRefresh = 0;
  int pageTurnCounter = 0;  // for debounced progress save (every 16 turns)

  // Cached settings — different values require a cache rebuild
  int cachedFontId = 0;
  float cachedLineCompression = 1.0f;

  // Oriented viewport margins (bezel + screenMargin)
  int marginTop = 0;
  int marginRight = 0;
  int marginBottom = 0;
  int marginLeft = 0;

  // Viewport dimensions (screen minus margins)
  int viewportW = 0;
  int viewportH = 0;

  bool initialized = false;

  // Set true when a page fails to deserialize; loop() replaces us with TxtReaderActivity
  bool fallbackToTxtPending = false;

  // PageSink callback context (used during buildPagesCache)
  struct PageSinkCtx {
    MarkdownPagesCache* cache;
    uint16_t pageCount;
  };

  bool initializeReader();
  bool buildPagesCache(const MarkdownPagesCache::CacheKey& key);
  void renderPage();
  void saveProgress() const;
  void loadProgress();

 public:
  explicit MarkdownReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                  std::unique_ptr<Markdown> md)
      : Activity("MdReader", renderer, mappedInput), md(std::move(md)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  bool isReaderActivity() const override { return true; }

  // Wired to SETTINGS.cookingModeKeepAwake in Phase 3 (cooking mode)
  bool preventAutoSleep() override { return false; }

  ScreenshotInfo getScreenshotInfo() const override;
};

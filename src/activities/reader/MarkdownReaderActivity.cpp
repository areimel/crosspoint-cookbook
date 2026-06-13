#include "MarkdownReaderActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <FrontmatterHeader.h>
#include <FrontmatterParser.h>
#include <Markdown.h>
#include <MarkdownLayoutSink.h>
#include <MarkdownMetaCache.h>
#include <MarkdownPagesCache.h>
#include <MarkdownStreamParser.h>
#include <Memory.h>
#include <Serialization.h>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "ReaderUtils.h"
#include "RecentBooksStore.h"
#include "Txt.h"
#include "TxtReaderActivity.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

// ---------------------------------------------------------------------------
// onEnter / onExit
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::onEnter() {
  Activity::onEnter();

  if (!md) {
    return;
  }

  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);

  md->setupCacheDir();

  // Track current file as last opened and add to recents (mirrors TxtReaderActivity)
  APP_STATE.openEpubPath = md->getPath();
  APP_STATE.saveToFile();
  addToRecentBooks();

  requestUpdate();
}

void MarkdownReaderActivity::onExit() {
  Activity::onExit();

  if (initialized) saveProgress();

  // Reset orientation back to Portrait for the rest of the UI (mirrors TxtReaderActivity)
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  pagesCache.reset();
  md.reset();

  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();
}

// ---------------------------------------------------------------------------
// render / initializeReader / buildPagesCache
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::render(RenderLock&&) {
  if (!md) {
    return;
  }

  if (!initialized) {
    if (!initializeReader()) {
      // initializeReader sets fallbackToTxtPending on certain failures;
      // other failures (OOM, etc.) just return and we stay uninitialized.
      return;
    }
  }

  renderPage();
}

bool MarkdownReaderActivity::initializeReader() {
  // Compute oriented viewport (matches TxtReaderActivity lines 104-118 exactly)
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
  const uint8_t sm = SETTINGS.screenMargin;
  marginTop += sm;
  marginLeft += sm;
  marginRight += sm;
  marginBottom += std::max(sm, static_cast<uint8_t>(UITheme::getStatusBarHeight()));

  viewportW = renderer.getScreenWidth() - marginLeft - marginRight;
  viewportH = renderer.getScreenHeight() - marginTop - marginBottom;

  cachedFontId = SETTINGS.getReaderFontId();
  cachedLineCompression = SETTINGS.getReaderLineCompression();

  const size_t sourceSize = md->getFileSize();

  // Read up to CRC_WINDOW bytes for the cache key CRC (heap — stack budget is 256 bytes)
  const size_t crcBytes = std::min(MarkdownPagesCache::CRC_WINDOW, sourceSize);
  uint32_t sourceCrc32 = 0;
  if (crcBytes > 0) {
    auto crcBuf = makeUniqueNoThrow<uint8_t[]>(crcBytes);
    if (!crcBuf) {
      LOG_ERR("MRA", "OOM: CRC buffer (%zu bytes)", crcBytes);
      return false;
    }
    if (!md->readContent(crcBuf.get(), 0, crcBytes)) {
      LOG_ERR("MRA", "Failed to read CRC bytes");
      return false;
    }
    sourceCrc32 = MarkdownPagesCache::crc32(crcBuf.get(), crcBytes);
  }

  const MarkdownPagesCache::CacheKey key{
      static_cast<int32_t>(cachedFontId),
      cachedLineCompression,
      SETTINGS.extraParagraphSpacing,
      SETTINGS.paragraphAlignment,
      static_cast<uint16_t>(viewportW),
      static_cast<uint16_t>(viewportH),
      SETTINGS.screenMargin,
      static_cast<uint32_t>(sourceSize),
      sourceCrc32,
      SETTINGS.language,
  };

  pagesCache = makeUniqueNoThrow<MarkdownPagesCache>(md->getCachePath());
  if (!pagesCache) {
    LOG_ERR("MRA", "OOM: MarkdownPagesCache");
    return false;
  }

  if (!pagesCache->tryLoad(key)) {
    LOG_DBG("MRA", "Cache miss — building pages cache");
    GUI.drawPopup(renderer, tr(STR_INDEXING));
    renderer.displayBuffer();

    if (!buildPagesCache(key)) {
      LOG_ERR("MRA", "Failed to build pages cache — falling back to TxtReader");
      fallbackToTxtPending = true;
      return false;
    }
  }

  totalPages = pagesCache->getPageCount();
  LOG_DBG("MRA", "Pages cache ready: %d pages", totalPages);

  loadProgress();

  if (currentPage < 0) currentPage = 0;
  if (totalPages > 0 && currentPage >= totalPages) currentPage = totalPages - 1;

  initialized = true;
  return true;
}

bool MarkdownReaderActivity::buildPagesCache(const MarkdownPagesCache::CacheKey& key) {
  const size_t sourceSize = md->getFileSize();

  // Read the entire file into a heap buffer (+1 for NUL terminator required by MD4C)
  auto sourceBuf = makeUniqueNoThrow<char[]>(sourceSize + 1);
  if (!sourceBuf) {
    LOG_ERR("MRA", "OOM: source buffer (%zu bytes)", sourceSize + 1);
    return false;
  }

  if (!md->readContent(reinterpret_cast<uint8_t*>(sourceBuf.get()), 0, sourceSize)) {
    LOG_ERR("MRA", "Failed to read source file");
    return false;
  }
  sourceBuf[sourceSize] = '\0';

  // Prime SD-card font advance table with all four styles (markdown has bold/italic/bold-italic)
  if (renderer.isSdCardFont(cachedFontId)) {
    renderer.ensureSdCardFontReady(cachedFontId, sourceBuf.get(), /*styleMask=*/0x0F);
  }

  // Parse frontmatter into a heap-allocated RecipeMetadata (~310 bytes — exceeds
  // 256-byte stack budget, per CLAUDE.md Resource Protocol rule 1).
  auto meta = makeUniqueNoThrow<RecipeMetadata>();
  if (!meta) {
    LOG_ERR("MRA", "OOM: RecipeMetadata");
    return false;
  }
  const size_t bodyOffset = FrontmatterParser::parse(sourceBuf.get(), sourceSize, *meta);
  const char* body = sourceBuf.get() + bodyOffset;
  const size_t bodySize = sourceSize - bodyOffset;

  if (!pagesCache->beginBuild(key)) {
    LOG_ERR("MRA", "Failed to begin cache build");
    return false;
  }

  // PageSink callback — static to avoid std::function overhead (CLAUDE.md)
  PageSinkCtx ctx{pagesCache.get(), 0};
  PageSink sink{
      &ctx,
      [](void* vctx, std::unique_ptr<Page> page) -> bool {
        auto* c = static_cast<PageSinkCtx*>(vctx);
        // Yield to FreeRTOS every 8 pages to avoid watchdog timeout
        if (c->pageCount > 0 && (c->pageCount % 8) == 0) {
          vTaskDelay(1);
        }
        const bool ok = c->cache->addPage(std::move(page));
        if (ok) c->pageCount++;
        return ok;
      },
  };

  MarkdownLayoutSink layoutSink(renderer, cachedFontId, cachedLineCompression, SETTINGS.extraParagraphSpacing != 0,
                                SETTINGS.paragraphAlignment, static_cast<uint16_t>(viewportW),
                                static_cast<uint16_t>(viewportH), sink);

  // Emit metadata header block before the body (PRD FR-10).
  // The header text is baked into pages.bin with the current language — the
  // language field in CacheKey ensures a language change triggers a rebuild.
  if (meta->hasAny()) {
    FrontmatterLabels labels{tr(STR_SERVINGS), tr(STR_PREP_TIME), tr(STR_COOK_TIME), tr(STR_TOTAL_TIME),
                             tr(STR_TAGS)};
    FrontmatterHeader::emit(layoutSink, *meta, labels);
  }

  MarkdownStreamParser parser;
  const bool parseOk = parser.parse(body, bodySize, layoutSink) && layoutSink.finish() && !layoutSink.failed();
  if (!parseOk) {
    pagesCache->abortBuild();
    LOG_ERR("MRA", "Markdown pagination failed");
    return false;
  }
  if (!pagesCache->finalizeBuild()) {
    LOG_ERR("MRA", "Cache finalization failed");  // finalizeBuild cleaned up internally
    return false;
  }

  // Persist metadata to meta.bin after a successful finalize (FR-19).
  // A write failure is non-fatal: the page cache is already complete.
  if (!MarkdownMetaCache::write(md->getCachePath(), *meta)) {
    LOG_ERR("MRA", "meta.bin write failed (non-fatal)");
  }

  return true;
}

// ---------------------------------------------------------------------------
// renderPage
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::renderPage() {
  if (!pagesCache) {
    return;
  }

  if (totalPages == 0) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_EMPTY_FILE), true,
                              EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  // Bounds check
  if (currentPage < 0) currentPage = 0;
  if (currentPage >= totalPages) currentPage = totalPages - 1;

  auto page = pagesCache->loadPage(static_cast<uint16_t>(currentPage));
  if (!page) {
    LOG_ERR("MRA", "loadPage(%d) failed - clearing corrupt cache", currentPage);
    pagesCache.reset();
    Storage.remove((md->getCachePath() + "/pages.bin").c_str());
    fallbackToTxtPending = true;
    return;
  }

  renderer.clearScreen();

  // Font prewarm: scan pass (mirrors TxtReaderActivity lines 397-411)
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  page->render(renderer, cachedFontId, marginLeft, marginTop);  // scan pass
  scope.endScanAndPrewarm();

  // BW render pass
  page->render(renderer, cachedFontId, marginLeft, marginTop);

  // Status bar
  const float progress = totalPages > 0 ? (currentPage + 1) * 100.0f / totalPages : 0.0f;
  std::string title;
  if (SETTINGS.statusBarTitle != CrossPointSettings::STATUS_BAR_TITLE::HIDE_TITLE) {
    title = md->getTitle();
  }
  GUI.drawStatusBar(renderer, progress, currentPage + 1, totalPages, title);

  ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);

  if (SETTINGS.textAntiAliasing) {
    ReaderUtils::renderAntiAliased(renderer, [&]() { page->render(renderer, cachedFontId, marginLeft, marginTop); });
  }
  // scope destructor clears font cache via FontCacheManager
}

// ---------------------------------------------------------------------------
// loop
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::loop() {
  // Trigger TxtReader fallback if a page deserialization failed
  if (fallbackToTxtPending) {
    fallbackToTxtPending = false;
    LOG_DBG("MRA", "Falling back to TxtReaderActivity");
    auto txt = makeUniqueNoThrow<Txt>(md->getPath(), "/.crosspoint");
    if (txt && txt->load()) {
      auto next = makeUniqueNoThrow<TxtReaderActivity>(renderer, mappedInput, std::move(txt));
      if (!next) {
        LOG_ERR("MRA", "OOM: TxtReaderActivity fallback");
        onGoHome();
        return;
      }
      activityManager.replaceActivity(std::move(next));
    } else {
      onGoHome();
    }
    return;
  }

  // Long press BACK (1s+) goes to file browser at the file's directory
  if (mappedInput.isPressed(MappedInputManager::Button::Back) && mappedInput.getHeldTime() >= ReaderUtils::GO_HOME_MS) {
    activityManager.goToFileBrowser(md ? md->getPath() : "");
    return;
  }

  // Short press BACK goes directly to home
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::GO_HOME_MS) {
    onGoHome();
    return;
  }

  const auto [prevTriggered, nextTriggered, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
  if (!prevTriggered && !nextTriggered) {
    return;
  }

  if (prevTriggered && currentPage > 0) {
    currentPage--;
    requestUpdate();
  } else if (nextTriggered) {
    if (currentPage < totalPages - 1) {
      currentPage++;
      requestUpdate();
    } else {
      onGoHome();
      return;
    }
  }

  // Debounced progress save: every 16 page turns (NFR-11)
  pageTurnCounter++;
  if (pageTurnCounter >= 16) {
    pageTurnCounter = 0;
    saveProgress();
  }
}

// ---------------------------------------------------------------------------
// Progress save / load (4-byte format, matches TxtReaderActivity exactly)
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::saveProgress() const {
  if (!md) return;
  HalFile f;
  if (Storage.openFileForWrite("MRA", md->getCachePath() + "/progress.bin", f)) {
    uint8_t data[4];
    data[0] = currentPage & 0xFF;
    data[1] = (currentPage >> 8) & 0xFF;
    data[2] = 0;
    data[3] = 0;
    f.write(data, 4);
  }
}

void MarkdownReaderActivity::loadProgress() {
  if (!md) return;
  HalFile f;
  if (Storage.openFileForRead("MRA", md->getCachePath() + "/progress.bin", f)) {
    uint8_t data[4];
    if (f.read(data, 4) == 4) {
      currentPage = data[0] + (data[1] << 8);
      if (totalPages > 0 && currentPage >= totalPages) currentPage = totalPages - 1;
      if (currentPage < 0) currentPage = 0;
      LOG_DBG("MRA", "Loaded progress: page %d/%d", currentPage, totalPages);
    }
  }
}

// ---------------------------------------------------------------------------
// addToRecentBooks — reads frontmatter from the first MAX_SCAN bytes and
// registers the recipe with its title + servings/time summary (FR-13/14/15).
// Falls back to the raw filename stem on any allocation failure.
// ---------------------------------------------------------------------------

void MarkdownReaderActivity::addToRecentBooks() {
  const auto& filePath = md->getPath();

  // Filename stem used as fallback title (keep consistent with TxtReaderActivity)
  const auto fileName = filePath.substr(filePath.rfind('/') + 1);

  const size_t fileSize = md->getFileSize();
  const size_t scanBytes = std::min(FrontmatterParser::MAX_SCAN, fileSize);

  // Heap-allocate the scan buffer (stack budget is 256 bytes — CLAUDE.md Rule 1)
  auto buf = makeUniqueNoThrow<char[]>(scanBytes);
  if (!buf) {
    LOG_ERR("MRA", "OOM: addToRecentBooks scan buffer (%zu bytes)", scanBytes);
    RECENT_BOOKS.addBook(filePath, fileName, "", "");
    return;
  }

  // Heap-allocate RecipeMetadata (~401 bytes — exceeds 256-byte stack budget)
  auto meta = makeUniqueNoThrow<RecipeMetadata>();
  if (!meta) {
    LOG_ERR("MRA", "OOM: addToRecentBooks RecipeMetadata");
    RECENT_BOOKS.addBook(filePath, fileName, "", "");
    return;
  }

  if (scanBytes > 0 && !md->readContent(reinterpret_cast<uint8_t*>(buf.get()), 0, scanBytes)) {
    LOG_ERR("MRA", "addToRecentBooks: readContent failed");
    RECENT_BOOKS.addBook(filePath, fileName, "", "");
    return;
  }

  // Parse frontmatter. Scanning only the first MAX_SCAN bytes is correct: the
  // parser's own cap means any frontmatter block that extends past MAX_SCAN is
  // treated as malformed and cleared, which is the desired behaviour.
  FrontmatterParser::parse(buf.get(), scanBytes, *meta);

  // Title: use frontmatter title when present; fall back to filename stem.
  const char* title = (meta->title[0] != '\0') ? meta->title : fileName.c_str();

  // Summary ("author" slot in RecentBooksStore): "<servings> · <total_time>",
  // either field alone, or empty. Fixed buffers — no std::string (CLAUDE.md Rule 4).
  char summary[32 + 3 + 32 + 1] = {};
  const bool hasServings = meta->servings[0] != '\0';
  const bool hasTime = meta->total_time[0] != '\0';
  if (hasServings && hasTime) {
    snprintf(summary, sizeof(summary), "%s \xC2\xB7 %s", meta->servings, meta->total_time);
  } else if (hasServings) {
    snprintf(summary, sizeof(summary), "%s", meta->servings);
  } else if (hasTime) {
    snprintf(summary, sizeof(summary), "%s", meta->total_time);
  }

  RECENT_BOOKS.addBook(filePath, title, summary, "");
}

// ---------------------------------------------------------------------------
// ScreenshotInfo (mirrors TxtReaderActivity, reuses ReaderType::Txt)
// ---------------------------------------------------------------------------

ScreenshotInfo MarkdownReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Txt;  // no Markdown enum yet; Txt is the closest
  if (md) {
    const std::string t = md->getTitle();
    snprintf(info.title, sizeof(info.title), "%s", t.c_str());
  }
  info.currentPage = currentPage + 1;
  info.totalPages = totalPages;
  info.progressPercent = totalPages > 0 ? static_cast<int>((currentPage + 1) * 100.0f / totalPages + 0.5f) : 0;
  if (info.progressPercent > 100) info.progressPercent = 100;
  return info;
}

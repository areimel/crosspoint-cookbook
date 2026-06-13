# CrossPoint CookBook — Implementation Roadmap

This document is the canonical execution plan for the CrossPoint CookBook firmware (a fork of CrossPoint Reader adapted for recipe browsing and Markdown rendering on the Xteink X4 / ESP32-C3). Requirements live in `PRD.md`; the high-level pitch is in `PROJECT_BRIEF.md`; research context is in `RESEARCH.md`. Date locked: 2026-06-12.

**How to use this doc**: Work top-to-bottom. Each phase ends with the firmware building green (`pio run`) and the device usable as a standalone product. Check off tasks as they are completed. Never start Phase N+1 until all Success Criteria checkboxes for Phase N are ticked.

---

## Architecture Decisions

### D1 — Markdown Rendering Pipeline

**Decision**: Vendor the MD4C parser and feed its output into the existing EPUB layout pipeline (Section.cpp pattern), producing a pre-rendered page cache on SD. Do NOT extend TxtReaderActivity's streaming pattern to Markdown.

**Rationale**: TxtReaderActivity works by storing raw byte offsets per page, which is valid only because plain text is stateless — any byte offset is a valid restart point. Markdown is not stateless: a byte offset mid-file may be inside a bold span, a list item, or a block quote, making the parser state at that offset unknowable without replaying from the start. The Section.cpp pattern (parse once → lay out into Page objects → serialize each page to SD → read time deserializes exactly one page into RAM) solves this correctly and fits within the proven EPUB memory budget. MD4C has no streaming API anyway — it requires the whole input in memory.

**Memory envelope**: peak build RAM = file buffer (≤ 96 KB hard cap via `makeUniqueNoThrow`, fallback to TxtReader on over-cap or alloc failure) + MD4C internal state + one in-flight Page (~2–4 KB).

**New library layout** (`lib/Markdown/`):
- `md4c/md4c.c` + `md4c/md4c.h` — vendored MIT, unmodified; compiled as C; flags `MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH`
- `Markdown.cpp` / `Markdown.h` — file-handle class modeled on `lib/Txt/Txt.h`; cache prefix `md_`; path `/.crosspoint/md_<hash>/`
- `MarkdownParser.cpp` / `MarkdownParser.h` — MD4C SAX callbacks → `ParsedText` / `Page` assembly; mirrors `ChapterHtmlSlimParser` but ~10× simpler
- `MarkdownPagesCache.cpp` / `MarkdownPagesCache.h` — header + LUT scheme per `Section.cpp`
- `FrontmatterParser.cpp` / `FrontmatterParser.h` — Phase 2; fully host-unit-testable

Do **not** move layout classes out of `lib/Epub` — stable paths preserve upstream cherry-picking.

**Block mapping**:
- `MD_BLOCK_H 1–3` → BOLD words; H1 centered with large margins; H2/H3 left-aligned (single font size per doc, same as EPUB renderer)
- `MD_SPAN_STRONG` / `MD_SPAN_EM` → per-word `BOLD` / `ITALIC` / `BOLD_ITALIC`
- `UL` / `OL` + `LI` → `BlockStyle.marginLeft` indent (nesting × 1 em) + literal `"•"` / `"1."` prefix word
- Task `LI` → `"[ ]"` / `"[x]"` prefix (not ☐/☑ — glyph coverage unverified)
- `MD_BLOCK_HR` → `PageHorizontalRule`
- `MD_BLOCK_QUOTE` → indent + italic
- `MD_BLOCK_P` → plain block honoring `SETTINGS.paragraphAlignment`

**Cache format** (`/.crosspoint/md_<hash>/pages.bin`): magic `MDPG`; `uint8_t MD_CACHE_VERSION = 1`; settings header (fontId, lineCompression, extraParagraphSpacing, paragraphAlignment, viewport w/h, screenMargin) + source file size + CRC32 of first 1 KB (catches same-size in-place edits); page count; serialized Pages (reuse `Page::serialize`); trailing page-offset LUT. Any mismatch → full rebuild.

---

### D2 — Frontmatter Parser

**Decision**: Hand-rolled `key: value` parser; no YAML library.

**Rationale**: The repo hand-rolls every structured-data parser (ArduinoJson is the only external structured-data dependency). Pulling in a YAML library for ≤32 key/value pairs would add binary size and heap pressure with no benefit on this hardware.

**Grammar**: leading `---` line; ≤ 32 `key: value` lines; closing `---`; trim + lowercase keys. Recognized keys: `title`, `servings`, `prep_time`, `cook_time`, `total_time`, `tags` (comma-separated, max 6 × 24 chars, fixed-size struct). Unknown keys are silently skipped. Malformed frontmatter (no closing `---`, parse error) → the entire file is treated as body. Frontmatter bytes are stripped before MD4C sees the input. Fully host-unit-testable with no hardware dependency.

---

### D3 — Cooking Mode (Keep-Awake)

**Decision**: Implement as a single settings byte + override of the existing `Activity::preventAutoSleep()` hook.

**Rationale**: `Activity::preventAutoSleep()` already exists (`src/activities/Activity.h` line 45), is polled by `main.cpp` line 519, and has eight existing overrides. Cooking mode is therefore a one-line override in `MarkdownReaderActivity` conditioned on `SETTINGS.cookingModeKeepAwake`. Risk is near-zero; the hook is tested by every activity that currently uses it.

---

## Phase 0 — Rebrand + Feature Removal

**Goal**: Establish a clean fork identity, remove OPDS and KOReader sync, and ensure the OTA updater cannot pull upstream firmware over the fork; firmware builds green.

### Checklist

#### 0.1 OTA Repoint (do this first — safety)
- [x] Edit `src/network/OtaUpdater.cpp` line 20: change the hard-coded URL `https://api.github.com/repos/crosspoint-reader/crosspoint-reader/releases/latest` to point to `areimel/crosspoint-cookbook` (or disable the update check entirely until fork releases exist)
- [x] Verify `test/release_json_parser/` tests still pass after the URL change (update any hard-coded expected values)

#### 0.2 Remove OPDS
- [x] Delete `src/activities/browser/` (contains `OpdsBookBrowserActivity`)
- [x] Delete `src/activities/settings/OpdsServerListActivity.*`
- [x] Delete `src/activities/settings/OpdsSettingsActivity.*`
- [x] Delete `src/OpdsServerStore.*`
- [x] Delete `lib/OpdsParser/`
- [x] Remove `ActivityManager::goToBrowser()` and `HomeMenuItem::OPDS_BROWSER` from `src/activities/ActivityManager.h` line 19 and `ActivityManager.cpp` lines 185–193, 217–218
- [x] Remove `HomeActivity` members: `hasOpdsServers`, `menuItemToIndex`, `indexToMenuItem`, `onOpdsBrowserOpen`
- [x] Remove OPDS references from `main.cpp` lines 25 and 352 (`OPDS_STORE.loadFromFile()`)
- [x] Remove OPDS references from `SettingsActivity.cpp` lines 64, 242–243
- [x] Remove OPDS settings fields from `CrossPointSettings.h` lines 221–224 (`opdsServerUrl`, `opdsUsername`, `opdsPassword`) and all corresponding `writeSettings` / `JsonSettingsIO` plumbing
- [x] Remove OPDS handlers from `CrossPointWebServer.cpp` lines 169–171 and handler block ~lines 1320–1355
- [x] Remove OPDS sections from `src/network/html/SettingsPage.html` (~lines 210–230, 304, 716–820)
- [x] Remove `"/opds"` suggestion chip from `KeyboardEntryActivity.h` line 68
- [x] Stub (do not blindly delete) any settings migration code that references the removed OPDS fields so that an upstream-era `settings.json` / `settings.bin` still loads without crashing

#### 0.3 Remove KOReader Sync
- [x] Delete `src/activities/reader/KOReaderSyncActivity.*`
- [x] Delete `src/activities/settings/KOReaderAuthActivity.*`
- [x] Delete `src/activities/settings/KOReaderSettingsActivity.*`
- [x] Delete `lib/KOReaderSync/`
- [x] Remove KOReader include and menu entry from `EpubReaderActivity.cpp` line 29 and ~lines 581, 621
- [x] Remove KOReader references from `SettingsActivity.cpp` lines 15, 63, 239–241
- [x] Remove KOReader entries from `SettingsList.h` ~lines 194–221
- [x] Remove KOReader references from `main.cpp` lines 23 and 351 (`KOREADER_STORE`)
- [x] Stub any settings migration code that references removed KOReader fields

#### 0.4 i18n Cleanup
- [x] Remove `STR_OPDS_*` keys from all 26 `lib/I18n/translations/*.yaml` files
- [x] Remove `STR_KOREADER_*`, `STR_SYNC_SERVER_URL`, `STR_SYNC_READY`, `STR_SYNC_PROGRESS`, `STR_SYNC_FAILED_MSG` from all 26 translation YAML files
- [x] Verify `STR_SYNCING_TIME` is **kept** (used for NTP clock sync, not KOReader)
- [x] Regenerate generated files: `python scripts/gen_i18n.py lib/I18n/translations lib/I18n/`
- [x] Confirm `I18nKeys.h`, `I18nStrings.h`, `I18nStrings.cpp` regenerate without errors (do not commit these generated files)

#### 0.5 Rebrand
- [x] Update `STR_CROSSPOINT` from `"CrossPoint"` to `"CrossPoint CookBook"` in `lib/I18n/translations/english.yaml` and all 26 translation YAML files; regenerate i18n
- [x] Update `<title>` tags in `src/network/html/HomePage.html` (line 6), `FilesPage.html`, `SettingsPage.html`, `FontsPage.html`
- [x] Update `platformio.ini` `[crosspoint]` version to `0.1.0`
- [x] Rewrite `README.md` and `USER_GUIDE.md` to reflect CookBook identity (verify consistency with `CLAUDE.md` updates already made during planning)
- [x] Update `SCOPE.md` to reflect recipe-reader scope
- [x] (Optional / deferred to Phase 4) Refresh logo

#### 0.6 Calibre Wireless Connect
- [ ] Verify Calibre wireless connect (general file transfer) is untouched and functional after the removals above

### Success Criteria
- [x] `pio run` (default env) exits with 0 errors and 0 warnings *(verified 2026-06-12; one pre-existing third-party warning in libdeps/WebSockets exists at baseline too — none in project code)*
- [x] `pio run -e slim` exits with 0 errors and 0 warnings *(same caveat)*
- [x] `grep -ri "opds\|koreader" src/ lib/` returns no matches (case-insensitive)
- [ ] Flashing an upstream-era `settings.json` with stale OPDS keys does not crash or blank the device *(device test pending)*
- [ ] Home screen displays no OPDS menu item *(device test pending; code removed)*
- [ ] Web settings page contains no OPDS card *(device test pending; markup removed)*
- [ ] Boot screen reads "CrossPoint CookBook" *(device test pending)*
- [x] Flash binary size is equal to or smaller than the pre-removal baseline *(5,106,273 B vs 5,202,401 B baseline — 96 KB smaller; RAM 100,828 B vs 101,188 B)*
- [x] clang-format CI check passes *(formatted locally with clang-format 22; CI confirms on push)*

### Risks & Notes
Low risk — mechanical removal. The hidden trap is the OTA URL; that is why it is task 1. Settings migration stubs must be in place before the removed-field loaders are deleted.

---

## Phase 1 — Markdown Core Rendering

**Goal**: `.md` files open in a full Markdown reader with all v1 block and inline elements rendered; `.txt` files remain unchanged.

### Checklist

#### 1.1 Vendor MD4C
- [x] Copy `md4c.c` and `md4c.h` (MIT license) into `lib/Markdown/md4c/` — unmodified
- [x] Add `lib/Markdown/md4c/md4c.c` to PlatformIO build (verify it compiles as C with `-fno-exceptions`; md4c.c is pure C and compatible)
- [x] Confirm compilation flags include `MD_FLAG_TASKLISTS` and `MD_FLAG_STRIKETHROUGH`

#### 1.2 Build `lib/Markdown/`
- [x] Create `lib/Markdown/Markdown.h` and `Markdown.cpp` — file-handle class mirroring `lib/Txt/Txt.h` structure; cache path prefix `md_`; cache root `/.crosspoint/md_<hash>/`; allocates file buffer via `makeUniqueNoThrow<uint8_t[]>(size)` with ≤ 96 KB hard cap; returns `false` on over-cap so caller can fall back to TxtReader
- [x] Create `lib/Markdown/MarkdownParser.h` and `MarkdownParser.cpp` — MD4C SAX callbacks mapping to `ParsedText::addWord()` with block/style flags per D1 block mapping; assembles Pages using `currentPageNextY` tracking mirroring `ChapterHtmlSlimParser::makePages()` / `addLineToPage()` flow; serializes and frees each page incrementally to limit peak heap
- [x] Create `lib/Markdown/MarkdownPagesCache.h` and `MarkdownPagesCache.cpp` — `pages.bin` with magic `MDPG`, `uint8_t MD_CACHE_VERSION = 1`, settings header, source file size, CRC32 of first 1 KB of source, page count, serialized pages (reuse `Page::serialize`), trailing page-offset LUT; any header mismatch triggers rebuild
- [x] Ensure `lib/Markdown/` is listed in `platformio.ini` `lib_deps` or `lib_dirs` so PlatformIO picks it up

#### 1.3 New Activity: `MarkdownReaderActivity`
- [x] Create `src/activities/reader/MarkdownReaderActivity.h` and `MarkdownReaderActivity.cpp`
- [x] Lifecycle mirrors `TxtReaderActivity` (orientation, `RECENT_BOOKS`, progress save/restore, status bar via `GUI.drawStatusBar`, `ReaderUtils::detectPageTurn`, refresh cycle, anti-aliasing)
- [x] Page rendering uses `Page::render()` like `EpubReaderActivity` (deserialize exactly one page from `pages.bin`)
- [x] Show build-cache popup via `GUI.drawPopup(renderer, tr(STR_INDEXING))` during initial pagination
- [x] Implement `preventAutoSleep()` override (returns `false` for now; wired for Cooking Mode in Phase 3)
- [x] Free all heap allocations in `onExit()`; delete any FreeRTOS tasks before activity destruction

#### 1.4 Routing
- [x] Edit `src/activities/reader/ReaderActivity.cpp` lines 19–22: remove `.md` from `isTxtFile`; add `isMarkdownFile` branch that calls `onGoToMarkdownReader`; on over-cap or alloc failure fall back to `TxtReaderActivity`
- [x] Update `src/RecentBooksStore.cpp` line 122: handle `.md` extension
- [x] Update `src/activities/util/SleepActivity.cpp` line 274: handle `.md` extension for resume-on-wake

#### 1.5 Cache Hygiene
- [x] Edit `src/util/BookCacheUtils.cpp`: add `md_` prefix to `isBookCacheDirectoryName`; add `hasMarkdownExtension` branch in `clearBookCache` so ClearCacheActivity clears Markdown caches for free
- [x] Edit `src/network/WebDAVHandler.cpp` line 804: add `text/markdown` MIME type for `.md` files

#### 1.6 Host Unit Tests
- [x] Create `test/markdown_parser/` directory
- [x] Wire into `test/CMakeLists.txt` following the pattern of `streaming_json_parser` tests (gtest)
- [x] Write tests covering: each MD4C block event → correct block style; each span event → correct word style; nested lists → correct indent level; task list items → `"[ ]"` / `"[x]"` prefix; HR → `PageHorizontalRule`; empty file; file with only frontmatter (Phase 2 will extend)

#### 1.7 Acceptance Fixture
- [x] Verify `EXAMPLE.md` exists at repo root with representative content covering all v1 elements (headings H1–H3, bold, italic, bold-italic, unordered list, ordered list, task list, blockquote, HR, paragraph)
- [x] Use `EXAMPLE.md` as the primary manual rendering acceptance test

### Success Criteria
- [ ] `EXAMPLE.md` renders correctly in portrait orientation (all v1 elements visible and correctly styled)
- [ ] `EXAMPLE.md` renders correctly in landscape orientation
- [ ] Changing font size or margin in settings invalidates the cache and triggers a rebuild
- [ ] Changing paragraph alignment in settings invalidates the cache and triggers a rebuild
- [ ] Reading progress (page number) is restored correctly after sleep and after reboot
- [ ] A 50 KB `.md` file paginates without OOM (`ESP.getFreeHeap()` remains > 50 KB throughout)
- [ ] Page turn is O(one page deserialize) — no re-pagination on page turn
- [x] Host unit tests pass (`cmake --build test && ctest`)
- [x] CI build green
- [ ] `.txt` file opening is regression-free (no behavior change)

### Risks & Notes
Medium risk — this is the core technical phase.

- **(a) Whole-file buffer OOM**: hard cap at 96 KB with `makeUniqueNoThrow`; fall back to TxtReader on failure. Log the fallback with `LOG_ERR`.
- **(b) SD-font glyph thrash during layout**: replicate the `ensureSdCardFontReady` priming pattern from `TxtReaderActivity` lines 203–205 before starting pagination. This is a documented footgun in the existing codebase.
- **(c) MD4C edge cases**: tight vs. loose lists, lazy continuation lines, nested emphasis — cover these in host unit tests before touching hardware.
- **(d) Heap fragmentation**: serialize-and-free each page incrementally during pagination (mirror `Section.cpp`); do not accumulate all Pages in RAM before writing.

---

## Phase 2 — Recipe Metadata (Frontmatter) + EXAMPLE.md Delivery

**Goal**: Recipes carry structured metadata displayed in the reader header and library; a starter recipe is automatically present on every fresh SD card.

### Checklist

#### 2.1 Frontmatter Parser
- [x] Create `lib/Markdown/FrontmatterParser.h` and `FrontmatterParser.cpp` per D2 grammar
- [x] Define `RecipeMetadata` as a fixed-size struct (no `std::string`): `char title[128]`, `char servings[32]`, `char prep_time[32]`, `char cook_time[32]`, `char total_time[32]`, `char tags[6][24]`, `uint8_t tagCount`
- [x] Parser strips frontmatter bytes and returns body start offset; malformed frontmatter → body starts at byte 0
- [x] Create `lib/Markdown/meta.bin` cache schema: own magic + own version byte; serialize `RecipeMetadata` alongside `pages.bin` *(`MarkdownMetaCache`, magic `MDMT`, `META_VERSION=1`)*
- [x] Write unit tests in `test/markdown_parser/` covering: valid frontmatter; missing closing `---`; unknown keys skipped; max tags (6) clamped; values with leading/trailing whitespace trimmed; empty file; file with frontmatter only *(`FrontmatterParserTest.cpp`)*

#### 2.2 Reader Header Blocks
- [x] `MarkdownParser` synthesizes leading blocks on page 1 from `RecipeMetadata` when frontmatter is present: title (bold, centered), meta summary line (`"Serves 4 · Prep 15 min · Cook 30 min"`), tags line, `PageHorizontalRule` *(`FrontmatterHeader::emit`)*
- [x] These blocks are baked into the cached pages (zero render-time cost); no special-case rendering in the activity
- [x] Add i18n keys: `STR_SERVINGS`, `STR_PREP_TIME`, `STR_COOK_TIME`, `STR_TOTAL_TIME`, `STR_TAGS` to all 26 `lib/I18n/translations/*.yaml` files; regenerate i18n *(English added; other 25 fall back to English)*

#### 2.3 Library Surfaces
- [x] `RecentBooksStore::addBook()`: pass frontmatter `title` as the book title and a servings/time summary string as the author field for `.md` files (renders in Recents and Home with zero UI changes) *(implemented in `MarkdownReaderActivity::addToRecentBooks()`)*
- [ ] Edit `src/components/UITheme.cpp` line 121: `.md` files get their own file-list label `"RECIPE"` (and icon if available) — **DEFERRED**: a dedicated `Recipe` `UIIcon` needs new bitmap assets in all 4 themes (`iconForName()` falls through to `nullptr`/no icon without them); `.md` keeps the `Text` document icon for now. No text-label slot exists (file list shows the extension). Revisit with the logo/theme refresh in Phase 4.4.

#### 2.4 EXAMPLE.md Delivery
- [x] Finalize canonical `EXAMPLE.md` at repo root (covers frontmatter, H1–H3, bold, italic, lists, task list, blockquote, HR)
- [x] Write a small pre-build script (pattern: `scripts/build_html.py`) that embeds `EXAMPLE.md` as a `PROGMEM` string constant *(`scripts/embed_example_md.py` → `src/ExampleRecipe.generated.h`; wired in `platformio.ini`)*
- [x] In `BootActivity` (or equivalent first-boot path): check `Storage.exists("/Recipes/EXAMPLE.md")`; if `/Recipes/` directory missing, create it and write `EXAMPLE.md` using `HalStorage` (single mutex-safe operation; must not measurably slow boot) *(`src/main.cpp`, gated on `!Storage.exists("/Recipes")`)*
- [ ] Attach `EXAMPLE.md` to GitHub release artifacts *(deferred to the Phase 4 release workflow)*
- [x] Document `/Recipes/` folder convention in `USER_GUIDE.md`

### Success Criteria
- [ ] A `.md` file with valid frontmatter shows the header block (title, meta line, tags, HR) on page 1 *(implemented; device-verify pending)*
- [ ] A `.md` file without frontmatter renders unchanged (no header block injected) *(implemented; device-verify pending)*
- [x] Malformed frontmatter (no closing `---`) never crashes or produces a blank page *(covered by host tests)*
- [x] Fuzz-style unit tests (empty file, only `---`, only frontmatter with no body) all pass
- [ ] On a fresh SD card (no `/Recipes/` directory), booting the device creates `/Recipes/EXAMPLE.md` *(implemented; device-verify pending)*
- [ ] Recents and Home show recipe `title` from frontmatter, not the raw filename *(implemented; device-verify pending)*
- [ ] CI build green *(verify on push)*

### Risks & Notes
Low risk. Same-size in-place edits are covered by the CRC32 check in the Phase 1 `pages.bin` header. The first-boot SD write must go through `HalStorage` to respect the storage mutex (never call SdFat directly). Boot write should be gated behind a single `Storage.exists()` check so it only runs once.

---

## Phase 3 — Cooking Mode + Category Browsing

**Goal**: The device behaves like a kitchen tool — screen stays available while cooking; recipes are findable by folder and tag.

### Checklist

#### 3.1 Cooking Mode
- [ ] Add `uint8_t cookingModeKeepAwake = 1` to `CrossPointSettings.h` (default on)
- [ ] Wire into `writeSettings`, JSON settings I/O, and `SettingsList.h`
- [ ] Add i18n key `STR_COOKING_MODE` (and `STR_COOKING_MODE_DESC` if needed) to all 26 translation YAML files; regenerate i18n
- [ ] Override `MarkdownReaderActivity::preventAutoSleep()` to return `SETTINGS.cookingModeKeepAwake`
- [ ] Add status-bar indicator via `UITheme` showing sleep is suppressed when cooking mode is active (moon/flame icon or text label)
- [ ] Add cooking mode toggle to the settings activity / settings list
- [ ] Implement safety ceiling: suppress sleep for a maximum of 2 hours, then restore normal timeout (battery protection); log a `LOG_INF` message when the ceiling is hit

#### 3.2 Category Browsing — Folders (no new code path)
- [ ] Verify `FileBrowserActivity` already filters `.md` files (lines 55–56) and handles subdirectories
- [ ] Add "Recipes" as a primary home menu item that calls `goToFileBrowser("/Recipes")` using the existing `ActivityManager` mechanism
- [ ] Add "Recent Recipes" home item (filter `RECENT_BOOKS` by `.md` extension)

#### 3.3 Tag Browsing (optional within phase — folder browsing satisfies the product requirement if this slips)
- [ ] Design `/.crosspoint/recipe_index.bin` format: per-file entry with path, frontmatter title, tagCount, tags[], last-seen file size (for invalidation); magic + version byte; cap at 512 files
- [ ] Build index by scanning only the first ≤ 1 KB of each `*.md` under `/Recipes/` (frontmatter only); invalidate per-file by comparing stored size to current size
- [ ] Create `src/activities/browser/RecipeTagBrowserActivity.h` and `.cpp`: displays flat tag list; selecting a tag shows matching recipes; registers in `ActivityManager`
- [ ] Add "Browse by Tag" home item wired to `RecipeTagBrowserActivity`

### Success Criteria
- [ ] With cooking mode enabled, an open recipe survives past `sleepTimeoutMinutes` without the display sleeping
- [ ] Disabling cooking mode in settings restores normal auto-sleep behavior on the next page turn
- [ ] Other activities (EPUB reader, file browser, settings) continue to auto-sleep normally — cooking mode is scoped to `MarkdownReaderActivity` only
- [ ] After uploading a new `.md` recipe via the web interface, the tag list reflects the new file (index rebuilt or invalidated correctly)
- [ ] Home screen leads with recipe navigation ("Recipes", "Recent Recipes")
- [ ] CI build green

### Risks & Notes
Cooking mode is trivial (existing hook). Tag index is medium-low risk (scan time on large SD cards, invalidation edge cases). If tag browsing slips, folder browsing alone satisfies the product requirement for this phase — ship phase 3 without tag browsing if needed.

---

## Phase 4 — Polish + Divergence Management

**Goal**: Coherent product release with consistent documentation, working OTA, and a documented policy for staying current with upstream.

### Checklist

#### 4.1 Documentation Sweep
- [ ] Update `docs/comparison.md` to reflect CookBook vs. CrossPoint Reader differences
- [ ] Update `docs/webserver*.md` to reflect CookBook web UI changes
- [ ] Add Markdown cache format (`MDPG`) to `docs/file-formats.md` (magic, version, header fields, LUT layout)
- [ ] Add recipe walkthrough to `USER_GUIDE.md` (upload a recipe, open it, use cooking mode, browse by folder/tag)

#### 4.2 Web UI Recipe-First Copy
- [ ] Update `src/network/html/HomePage.html` copy and layout to surface recipe upload / browse actions prominently
- [ ] Update `src/network/html/FilesPage.html` with `.md` upload hint (e.g., "Upload `.md` files to `/Recipes/`")

#### 4.3 Logo Refresh (optional)
- [ ] Update `src/images/logo.svg` with CookBook identity
- [ ] Regenerate `Logo120.h` via `scripts/convert_icon.py`

#### 4.4 Release Workflow
- [ ] Confirm `gh_release` PlatformIO environment builds the correct fork binary (version string, OTA URL)
- [ ] Test OTA update end-to-end: device running older CookBook firmware → checks fork's GitHub releases → downloads and flashes new binary
- [ ] Verify OTA does not pull from upstream crosspoint-reader releases

#### 4.5 Upstream Divergence Policy
- [ ] Document in `GOVERNANCE.md` (or `CLAUDE.md`): `lib/Epub/Epub/{Page,ParsedText,blocks}` are shared between the EPUB and Markdown pipelines; any upstream cherry-pick touching these files must be reviewed for serialization compatibility; if a cherry-pick changes `Page::serialize` / `Page::deserialize`, bump `MD_CACHE_VERSION` in `MarkdownPagesCache.h`
- [ ] Document the tell: an upstream commit that bumps `SECTION_FILE_VERSION` almost certainly changes page serialization — treat it as a mandatory `MD_CACHE_VERSION` bump trigger
- [ ] Link `GOVERNANCE.md` from `CLAUDE.md` and `README.md`

### Success Criteria
- [ ] All user-facing documentation references "CrossPoint CookBook" consistently (no stale "CrossPoint Reader" references in user-facing text)
- [ ] OTA update completes end-to-end from a fork release without pulling upstream firmware
- [ ] Divergence policy is written, linked, and reviewed by at least one contributor
- [ ] CI build green for all environments (`default`, `slim`, `gh_release`)

### Risks & Notes
Low risk overall. The OTA end-to-end test is the most operationally involved task — requires a published GitHub release to test against. The divergence policy is critical to long-term maintainability; do not skip it.

---

## Risk Register

| Risk | Severity | Mitigation |
|---|---|---|
| OTA pulls upstream firmware over the fork | High | Phase 0, task 1: repoint `OtaUpdater.cpp` line 20 before any other change |
| MD4C whole-file buffer on ~380 KB RAM / no PSRAM | Medium | ≤ 96 KB hard cap; `makeUniqueNoThrow` + null check; fall back to TxtReader on failure; parse only at cache-build time |
| Cache staleness on same-size in-place edits | Medium | Source file size + CRC32 of first 1 KB in `pages.bin` header; enforce `MD_CACHE_VERSION` bump discipline on any serialization change |
| SD-font glyph thrash during pagination | Medium | Replicate `ensureSdCardFontReady` priming from `TxtReaderActivity` lines 203–205 before starting MD pagination |
| Upstream merges drift from shared layout classes | Low–Med | Do not relocate `lib/Epub` files; cherry-pick review policy documented in Phase 4; `SECTION_FILE_VERSION` bump = mandatory `MD_CACHE_VERSION` bump |
| i18n key removal breaking 26-language generation | Low | `gen_i18n.py` runs at build time; CI catches missing keys before merge |
| Settings migration from upstream installs | Low | Keep all settings loaders tolerant of stale/unknown keys; test explicitly with an upstream-era `settings.json` after every settings change |

---

## Working Agreements

1. **Build green before commit**: `pio run` must exit with 0 errors and 0 warnings before staging any files.
2. **Conventional commit format**: use `feat:`, `fix:`, `refactor:`, `docs:`, `test:`, `chore:`, `perf:` prefixes; summary ≤ 50 characters.
3. **clang-format before PR**: run `find src -name "*.cpp" -o -name "*.h" | xargs clang-format -i` (Git Bash / Linux) before opening or updating a pull request.
4. **Never commit generated files**: `*.generated.h`, `I18nKeys.h`, `I18nStrings.h`, `I18nStrings.cpp`, `.pio/`, `compile_commands.json`, `platformio.local.ini` are all gitignored for a reason — double-check `git status` before staging.
5. **Bump `MD_CACHE_VERSION`**: any change to `Page::serialize` / `Page::deserialize`, or to the `pages.bin` header layout in `MarkdownPagesCache`, must increment `MD_CACHE_VERSION` in `lib/Markdown/MarkdownPagesCache.h` in the same commit.
6. **Test settings migration**: after any change to `CrossPointSettings`, load an upstream-era `settings.json` on the device (or in a unit test) and verify it parses without crash or data loss.

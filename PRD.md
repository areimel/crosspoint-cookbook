# CrossPoint CookBook — Product Requirements Document

**Project**: CrossPoint CookBook (fork of CrossPoint Reader)
**Hardware**: Xteink X4 (ESP32-C3, 4.26" 800×480 e-ink, ~380KB usable RAM, no PSRAM, SD card, WiFi, physical buttons)
**Retail Price**: $69
**Date**: 2026-06-12
**Status**: Approved for Development
**Target Version**: 0.1.0

---

## 1. Overview & Goals

### 1.1 Product Summary

CrossPoint CookBook is a firmware fork of CrossPoint Reader that transforms the Xteink X4 e-ink device into a dedicated kitchen recipe reader. The X4's e-ink display is ideal for the kitchen: glare-free, readable at arm's length, low power draw, and immune to smudges affecting the image. CrossPoint CookBook retains the core reading engine and hardware support of CrossPoint Reader but reorients the user experience around Markdown and plain-text recipe files, removing features that are irrelevant to cooking (OPDS catalog browsing, KOReader sync) and adding features that matter in the kitchen (cooking mode that suppresses sleep, recipe metadata display, organized recipe library).

The firmware diverges freely from upstream CrossPoint Reader. Upstream merges become manual cherry-picks. Version numbering resets to 0.1.0.

### 1.2 Goals

- **G-1**: Provide a first-class Markdown recipe reading experience on the X4, including headers, lists, bold/italic emphasis, blockquotes, horizontal rules, and task-style checkboxes rendered statically.
- **G-2**: Make getting recipes onto the device effortless via the existing web upload interface (crosspoint.local) or direct SD card file drop into `/Recipes/`.
- **G-3**: Support recipe organization by folder (categories) with frontmatter metadata (title, servings, prep/cook time, tags) surfaced in the library and at the top of each recipe.
- **G-4**: Keep the screen on while cooking via a dedicated cooking mode that overrides the sleep timeout.
- **G-5**: Retain EPUB and plain-text reading as secondary, de-emphasized but fully functional capabilities.
- **G-6**: Ship a fully rebranded device (boot screen, web UI, documentation) that does not reference CrossPoint Reader or its upstream services.

### 1.3 Non-Goals

- CrossPoint CookBook is **not** a recipe database or network scraper. It does not fetch recipes from the internet.
- It is **not** a smart cooking assistant. No timers, unit conversion math, or scaling calculations in v1.
- It is **not** a social or cloud-synced platform. No accounts, no sharing, no KOReader/OPDS integration.
- It is **not** an image viewer for embedded recipe photos (images in Markdown are ignored in v1).
- It does **not** support interactive checkbox state (tapping an ingredient to mark it off) in v1; checkboxes render as static `[ ]`/`[x]` text.

---

## 2. Target Users & Personas

### Persona A — The Digital Recipe Collector (Primary)

**Name**: Maya, 34, home cook  
**Context**: Maya saves recipes from cooking blogs as Markdown or text files. She currently reads them on her phone propped against the backsplash — greasy fingerprints, screen timeouts, and glare are constant annoyances. She wants a dedicated reading surface that stays on while she cooks and is easy to wipe down.  
**Needs**: Reliable screen-on cooking mode; easy file transfer from laptop; clean display of ingredients and steps; organized library when she has 200+ recipes.  
**Success**: She opens a recipe, sets the X4 on the counter, and pages through steps with a knuckle tap on the side buttons without the screen sleeping.

### Persona B — The X4 Tinkerer (Secondary)

**Name**: Raj, 28, hobbyist electronics enthusiast  
**Context**: Raj already owns an X4 running CrossPoint Reader for books. He wants a separate firmware build for kitchen use and is comfortable flashing firmware and editing Markdown files. He will contribute bug reports and possibly code.  
**Needs**: Correct Markdown rendering, cache invalidation he can reason about, a clear way to disable the OTA updater URL so it points to his own fork's releases.  
**Success**: He can flash the firmware, drop a `.md` file on the SD card, and see it render correctly with frontmatter metadata in under 30 seconds.

### Persona C — The Recipient of Curated Recipes (Tertiary)

**Name**: Linda, 62, retired teacher; receives the device as a gift from her daughter  
**Context**: Linda's daughter pre-loads the SD card with family recipes in Markdown. Linda does not use a computer to manage the device. She navigates by physical buttons and expects the device to "just work."  
**Needs**: The `/Recipes/EXAMPLE.md` welcome file shows her how to use it; the library is immediately browsable; the home screen is branded as a recipe reader, not a general e-reader.  
**Success**: She presses the power button, sees a recipe library, opens a family recipe, and pages through it without confusion.

---

## 3. User Stories & Core Flows

### Core Flow

```
Write recipe in any text editor (Markdown or .txt)
    → Transfer via web UI at crosspoint.local  OR  copy to SD /Recipes/
    → Browse library on device (folder categories, frontmatter titles)
    → Open recipe (metadata header block shown, body paginated)
    → Cook with screen always on (cooking mode active)
    → Page through steps with Up/Down physical side buttons
    → Close recipe; progress saved; return to library
```

### User Stories

**US-1 — Open a Markdown recipe**
As a home cook, I want to open a `.md` file from the library so that I can read my recipe on the e-ink display.
*Acceptance*: Selecting any `.md` file in the file browser launches the Markdown reader activity. The recipe renders with correct heading hierarchy, bold/italic, lists, and horizontal rules. First page displays within 3 seconds for a cold (uncached) recipe ≤20KB.

**US-2 — Resume a recipe**
As a cook who was interrupted mid-recipe, I want the device to remember which page I was on so that I can pick up where I left off.
*Acceptance*: Reopening a recipe restores the exact page stored in `progress.bin`. If no progress exists, page 1 is shown.

**US-3 — Cook without screen timeouts**
As a cook with messy hands, I want the screen to stay on while I am reading a recipe so that I do not have to touch the device to wake it.
*Acceptance*: When a `.md` recipe is open and `cookingModeKeepAwake` is ON (default), the sleep timeout never fires. The status bar shows a visual indicator that sleep is suppressed. After 2 hours of zero button input, normal sleep behavior resumes as a battery-safety ceiling.

**US-4 — Transfer a recipe via web UI**
As a home cook, I want to upload a recipe Markdown file from my laptop browser so that I do not need to remove the SD card.
*Acceptance*: Navigating to `crosspoint.local` in a browser, selecting a `.md` file, and uploading it places the file on the SD card. The device accepts `text/markdown` and `text/plain` MIME types. The file is visible in the library after the next directory scan (immediate on next browse).

**US-5 — Drop recipes directly onto the SD card**
As a tinkerer, I want to copy `.md` files to `/Recipes/` on the SD card from my computer so that I can batch-load my entire recipe collection.
*Acceptance*: Any `.md` or `.txt` file placed in `/Recipes/` or any subdirectory thereof is browsable in the device library after reinserting the SD card or navigating the file browser.

**US-6 — See recipe metadata in the library**
As a cook browsing my collection, I want to see each recipe's title (from frontmatter) rather than raw filenames so that I can find the right recipe quickly.
*Acceptance*: In the file list, recipes with a `title:` frontmatter key display the title string; recipes without frontmatter display the filename stem. Servings and total time, if present, are shown as a subtitle line under the title.

**US-7 — See recipe metadata at the top of the recipe**
As a cook who just opened a recipe, I want to see servings and time at a glance so that I can plan without reading the full document.
*Acceptance*: If frontmatter contains `servings`, `prep_time`, `cook_time`, or `total_time`, a metadata header block is rendered on the first page above the recipe body, separated by a horizontal rule.

**US-8 — Browse recipes by folder (category)**
As a cook with many recipes, I want to organize recipes into folders (e.g., `/Recipes/Desserts/`, `/Recipes/Weeknight/`) so that I can browse by category.
*Acceptance*: The file browser renders subdirectories of `/Recipes/` as navigable folders. Folder entries show a folder icon. Entering a folder lists its `.md` and `.txt` files.

**US-9 — First-time experience with EXAMPLE.md**
As a new user receiving the device, I want a sample recipe to be present on the SD card so that I can immediately see the device working.
*Acceptance*: On boot, if `/Recipes/` does not exist, the firmware creates it and writes `/Recipes/EXAMPLE.md` (content embedded in firmware). If `/Recipes/` exists but `EXAMPLE.md` is absent, the firmware does not recreate it (user may have deleted it intentionally).

**US-10 — Re-render recipe after changing display settings**
As a user who changed font size or margins, I want the recipe to re-paginate automatically so that the layout matches my current settings.
*Acceptance*: Changing any render setting (font family, font size, line spacing, margins) invalidates the Markdown cache for all recipes. Reopening a recipe triggers a rebuild, shown via a progress popup, and the new layout is used.

---

## 4. Recipe File Format Specification

### 4.1 Supported File Types

| Extension | Engine | Notes |
|-----------|--------|-------|
| `.md` | Markdown reader (new) | Primary format; v1 element support defined below |
| `.txt` | Existing plain-text reader | Retained unchanged; no frontmatter in v1 |
| `.epub` | Existing EPUB reader | Retained, de-emphasized |

### 4.2 Markdown v1 Element Rendering

| Markdown Element | Rendering Treatment |
|-----------------|---------------------|
| `# H1` | Bold, centered, large top/bottom margins, body font size |
| `## H2` | Bold, left-aligned, medium top/bottom margins, body font size |
| `### H3` | Bold, left-aligned, small top/bottom margins, body font size |
| H4–H6 | Treated as H3 (clamped) |
| `**bold**` / `__bold__` | Bold style applied per-word via existing style flags |
| `*italic*` / `_italic_` | Italic style applied per-word |
| `***bold italic***` | Bold + italic combined |
| `~~strikethrough~~` | Rendered as plain text with MD_FLAG_STRIKETHROUGH enabled (visual strikethrough not guaranteed; degrades to plain) |
| Bullet list `- item` | Left indent via BlockStyle margin; literal `•` prefix word |
| Numbered list `1. item` | Left indent via BlockStyle margin; literal `1.` (etc.) prefix word |
| Nested lists | Additional indent level per nesting depth |
| Blockquote `> text` | Left indent + italic style |
| Horizontal rule `---` | Renders as `PageHorizontalRule` (existing type) |
| Task checkbox `- [ ] item` | Prefix literal `[ ]` text; no interactive state in v1 |
| Task checkbox `- [x] item` | Prefix literal `[x]` text; no interactive state in v1 |
| Paragraph | Standard text block with paragraph spacing |
| Line break (trailing `  `) | Hard line break within paragraph |
| Images `![](...)` | Silently skipped |
| Links `[text](url)` | Link text rendered as plain text; URL discarded |
| Tables | Silently skipped in v1 |
| Code spans `` `code` `` | Rendered as plain text in v1 |
| Fenced code blocks | Rendered as plain text in v1 |
| HTML blocks/spans | Silently skipped |

**Single font size constraint**: All body text, list items, blockquotes, and inline elements render at the user's selected body font size. Headers are the same font size but use bold weight and BlockStyle margin differentiation. This matches the constraint the EPUB renderer operates under.

### 4.3 Frontmatter Grammar (Authoritative)

A recipe file MAY begin with a frontmatter block. The rules are:

1. The file must begin with a line containing **exactly** `---` (three hyphens, no leading/trailing whitespace on that line).
2. The frontmatter body contains up to **32** `key: value` lines.
3. The frontmatter is terminated by a line containing **exactly** `---`.
4. Keys are trimmed of surrounding whitespace and lowercased before matching.
5. Values are trimmed of surrounding whitespace.

**Recognized Keys**:

| Key | Type | Constraints | Example |
|-----|------|-------------|---------|
| `title` | string | Max 128 chars | `title: Classic Beef Stew` |
| `servings` | string | Max 32 chars (free-form) | `servings: 4` |
| `prep_time` | string | Max 32 chars | `prep_time: 20 min` |
| `cook_time` | string | Max 32 chars | `cook_time: 1 hr 30 min` |
| `total_time` | string | Max 32 chars | `total_time: 1 hr 50 min` |
| `tags` | string | Comma-separated; max 6 tags; each tag max 24 chars | `tags: beef, slow-cook, winter` |

**Unknown keys** are silently ignored.

**Error handling**: If frontmatter is malformed (missing closing `---`, no opening `---`, key lines without `:`) or if the opening `---` line is not the very first line of the file, the **entire file** is treated as recipe body with no metadata. The parser never crashes and never produces a blank screen. The firmware is not permitted to abort or produce an empty display on any valid UTF-8 file.

**Implementation constraint**: The frontmatter parser is **hand-rolled** in C++. No YAML library is used. The parser fills a fixed-size `RecipeFrontmatter` struct. Frontmatter bytes are stripped from the source buffer before the Markdown parser sees it.

### 4.4 EXAMPLE.md Fixture

The firmware embeds an `EXAMPLE.md` file that demonstrates all v1 Markdown elements and all frontmatter keys. It is embedded via the pre-build script (same mechanism as existing HTML embedding in `scripts/build_html.py`). Requirements for the fixture content:

- Contains a valid frontmatter block with all six recognized keys populated.
- Contains at least one of each: H1, H2, H3, bold text, italic text, bullet list, numbered list (with nesting), horizontal rule, blockquote, `- [ ]` task item, `- [x]` task item.
- Is a plausible recipe (not lorem ipsum) so the user understands the format.
- Is ≤4KB in size.
- Deployed only if `/Recipes/` does not exist at boot (see FR-17).

---

## 5. Functional Requirements

### 5.1 Markdown Reader Activity

**FR-1**: The firmware SHALL include a new `MarkdownReaderActivity` that accepts a file path to a `.md` file and renders it using the Markdown engine described in section 4.2.

**FR-2**: The Markdown reader SHALL paginate the rendered content using the existing layout class infrastructure (`ParsedText`, `TextBlock`, `Page`, `PageHorizontalRule`, `BlockStyle`) so that each page fits exactly in the current viewport.

**FR-3**: The reader SHALL save the current page number to `progress.bin` in the recipe's cache directory on exit and restore it on reopen.

**FR-4**: The reader SHALL support all four screen orientations. Orientation changes SHALL invalidate the page layout and trigger a rebuild (because viewport dimensions change), consistent with the EPUB reader's behavior.

**FR-5**: The reader SHALL display a status bar consistent with the existing EPUB reader status bar (page number, battery indicator, cooking-mode sleep indicator when active).

**FR-6**: When display settings change (font family, font size, line spacing, paragraph spacing, screen margins), the Markdown cache SHALL be invalidated and the reader SHALL display a progress popup during rebuild, consistent with EPUB cache rebuild UX.

**FR-7**: Page navigation SHALL respond to `Button::PageForward` (next page) and `Button::PageBack` (previous page) using `MappedInputManager` logical buttons, never raw `HalGPIO` indices.

**FR-8**: The reader SHALL fall back to the existing plain-text reader if:
- The Markdown source file exceeds 96KB, OR
- Heap allocation of the source buffer fails.
The fallback SHALL be silent (no error shown to user); the plain-text reader opens the file as-is.

**FR-9**: The Markdown engine SHALL use the vendored MD4C C parser (`https://github.com/mity/md4c`) in `lib/Markdown/` with flags `MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH`. SAX callbacks from MD4C SHALL map rendered elements onto the existing layout classes.

**FR-10**: The reader SHALL display the recipe metadata header block (from parsed frontmatter) as the first rendered block on page 1, if any frontmatter metadata is present. The block SHALL include: title (if present), servings/prep\_time/cook\_time/total\_time (each on its own line, only if present), followed by a `PageHorizontalRule`, followed by the recipe body.

### 5.2 Library & Browsing

**FR-11**: The home/library screen SHALL be rebranded as a recipe library. The primary entry point SHALL present the contents of `/Recipes/` as the default collection.

**FR-12**: The file browser SHALL render subdirectories of `/Recipes/` as navigable folder entries, allowing category-based organization.

**FR-13**: In the file list, `.md` files with a `title:` frontmatter key SHALL display the title string as the primary label. Files without a recognized title SHALL display the filename stem (without extension).

**FR-14**: If `servings` or `total_time` frontmatter is present, the library entry SHALL display a subtitle line (e.g., "4 servings · 1 hr 50 min") beneath the title.

**FR-15**: Recently opened recipes SHALL appear in a "Recent" section on the home screen, displaying frontmatter title if available.

**FR-16**: EPUB files SHALL remain browsable (the EPUB reader is retained), but EPUB files SHALL NOT appear in the `/Recipes/` folder list unless the user has explicitly placed them there. The home screen de-emphasizes EPUB as a secondary format.

### 5.3 Recipe Metadata

**FR-17** (auto-provisioning): On boot, if `/Recipes/` does not exist on the SD card, the firmware SHALL create the directory and write `/Recipes/EXAMPLE.md` from the embedded fixture. If `/Recipes/` exists, the firmware SHALL NOT overwrite or recreate `EXAMPLE.md`.

**FR-18**: Frontmatter SHALL be parsed by a hand-rolled parser filling a `RecipeFrontmatter` fixed-size struct. No YAML library is permitted. Parser behavior SHALL conform exactly to the grammar in section 4.3.

**FR-19**: Parsed frontmatter SHALL be cached in `meta.bin` within `/.crosspoint/md_<hash>/`. `meta.bin` SHALL have its own version byte. Any version mismatch SHALL trigger a silent rebuild of `meta.bin` only (page cache `pages.bin` is unaffected unless render settings also changed).

**FR-20**: Tags from frontmatter SHALL be stored in the cache and made available to the tag-index feature (Phase 3, optional — see PROJECT_PLAN.md §3.3). Until that lands, tags are stored but not surfaced in the UI beyond the library subtitle.

### 5.4 Cooking Mode

**FR-21**: A setting `cookingModeKeepAwake` (boolean, default `true`) SHALL exist in `CrossPointSettings`.

**FR-22**: While a `.md` recipe is open AND `cookingModeKeepAwake` is `true`, the `MarkdownReaderActivity` SHALL override `preventAutoSleep()` (the existing hook in the Activity base class, already polled by the main loop) to suppress the sleep timeout entirely.

**FR-23**: The status bar SHALL display a visual indicator (icon or label, defined during UI implementation) when sleep is suppressed by cooking mode.

**FR-24** (battery-safety ceiling): If zero button input is received for 2 continuous hours while cooking mode is active, the firmware SHALL resume normal sleep behavior. The status bar indicator SHALL be removed when this ceiling is reached.

**FR-25**: Cooking mode SHALL apply only to the `MarkdownReaderActivity`. EPUB and plain-text reading SHALL use the normal sleep timeout regardless of `cookingModeKeepAwake`.

### 5.5 Getting Recipes Onto the Device

**FR-26**: The existing web upload interface at `crosspoint.local` SHALL accept files with MIME types `text/markdown` and `text/plain` in addition to the existing accepted types.

**FR-27**: Uploaded `.md` files SHALL be placed on the SD card in the path selected or defaulted by the web UI. The recommended default destination SHALL be `/Recipes/`.

**FR-28**: The web UI SHALL be rebranded (see FR-34). It SHALL not reference CrossPoint Reader, OPDS, or KOReader in its user-facing text.

**FR-29**: SD card file drop SHALL work without firmware intervention. Any `.md` file copied to `/Recipes/` (or any subdirectory) while the SD card is mounted in a computer is immediately available after the user navigates the library on the device.

**FR-30**: The EXAMPLE.md fixture auto-provisioning (FR-17) is the only firmware-initiated write to the SD card at boot. All other boot operations are read-only with respect to the SD card.

### 5.6 Rebrand & Removal

**FR-31** (rebrand): The boot screen, web UI, device name broadcast (mDNS hostname), and all documentation SHALL use the "CrossPoint CookBook" branding. CrossPoint Reader SHALL NOT be presented as the product identity on any user-facing surface. Attribution to upstream CrossPoint Reader and its contributors SHALL be retained in documentation credits and the LICENSE file, per the MIT license and the project's credits policy (see README.md "Credits and License").

**FR-32** (OPDS removal): The following SHALL be deleted entirely:
- Activities: `OpdsBookBrowserActivity`, `OpdsSettingsActivity`, `OpdsServerListActivity`
- Store: `OpdsServerStore`
- Library: `lib/OpdsParser`
- Settings fields in `CrossPointSettings`: `opdsServerUrl`, `opdsUsername`, `opdsPassword`
- All `STR_OPDS_*` i18n keys from all 26 language YAML files
- OPDS sections from the web UI

**FR-33** (KOReader sync removal): The following SHALL be deleted entirely:
- Activities: `KOReaderSyncActivity`, `KOReaderAuthActivity`, `KOReaderSettingsActivity`
- Library: `lib/KOReaderSync`
- All related menu entries
- All `STR_KOREADER_*` i18n keys and sync-related i18n keys from all 26 language YAML files
- **Exception**: `STR_SYNCING_TIME` (NTP clock sync) SHALL be retained

**FR-34** (settings migration): The settings loader SHALL remain tolerant of stale OPDS and KOReader keys present in existing `settings.json` files. Unknown keys SHALL be silently ignored on load, consistent with current behavior.

**FR-35** (OTA updater): Before any public release of CrossPoint CookBook firmware, the OTA updater URL in `src/network/OtaUpdater.cpp` (currently hard-coded to upstream's GitHub releases endpoint) SHALL be repointed to the CrossPoint CookBook fork's releases endpoint, or disabled. Shipping with the upstream URL is a blocking release defect.

### 5.7 Retained Functionality

**FR-36**: The EPUB reader SHALL continue to function without regression. All existing EPUB rendering, caching, font selection, orientation support, progress save/restore, and pagination behavior is retained.

**FR-37**: The plain-text (`.txt`) reader SHALL continue to function without regression.

**FR-38**: All 26 supported languages and the `tr()` i18n system SHALL be retained. All new user-facing strings added by CrossPoint CookBook SHALL be added to `lib/I18n/translations/english.yaml` (and optionally other languages) following the existing workflow: edit YAML → run `python scripts/gen_i18n.py` → commit YAML only.

**FR-39**: All four screen orientations (Portrait, Inverted Portrait, Landscape CW, Landscape CCW) SHALL be supported by the Markdown reader, with correct layout and button mapping in each orientation.

**FR-40**: The OTA firmware update mechanism SHALL be retained, repointed to the CrossPoint CookBook fork's release endpoint (see FR-35).

**FR-41**: Themes, font selection, line spacing, margin settings, and all other reader display settings SHALL apply to Markdown recipes as they do to EPUB documents.

---

## 6. Non-Functional Requirements

**NFR-1** (RAM ceiling): The Markdown reader SHALL operate within the 380KB usable RAM ceiling of the ESP32-C3. At no point during reading SHALL more than one deserialized page reside in RAM simultaneously. The MD4C source buffer (max 96KB) SHALL be allocated, parsed, and freed before the page cache is used; the buffer SHALL NOT persist during reading.

**NFR-2** (parse cap & fallback): Files exceeding 96KB SHALL not be parsed by the Markdown engine. The fallback to the plain-text reader (FR-8) SHALL be graceful: no crash, no blank screen, no user-visible error message beyond normal plain-text rendering.

**NFR-3** (allocation failure safety): All heap allocations in the Markdown pipeline SHALL use `makeUniqueNoThrow` or `new (std::nothrow)`. Any allocation failure SHALL be checked immediately; on failure, `LOG_ERR` SHALL be emitted and the graceful fallback (FR-8) SHALL activate. Bare `new` is prohibited per the project's heap discipline.

**NFR-4** (cache correctness): The pages cache (`pages.bin`) SHALL be invalidated and rebuilt when ANY of the following change: font family, font size, line spacing, paragraph spacing, screen margins, screen orientation, MD\_CACHE\_VERSION byte, source file size, or CRC32 of the first 1KB of the source file. The last two guards ensure that recipes edited in-place at the same filename are detected as changed even if the file size coincidentally matches.

**NFR-5** (cache format): `pages.bin` SHALL begin with magic bytes `"MDPG"` (4 bytes), followed by a version byte `MD_CACHE_VERSION=1`, followed by a header struct containing: render settings snapshot (font ID, font size, line spacing, alignment, margin values), viewport width, viewport height, source file size (4 bytes), source CRC32 (4 bytes), page count (2 bytes). Pages SHALL be serialized incrementally during build. A page-offset lookup table SHALL be appended at the end to allow O(1) random access to any page during reading.

**NFR-6** (i18n): Every user-facing string introduced by CrossPoint CookBook SHALL use the `tr()` macro with a `STR_*` key defined in `lib/I18n/translations/english.yaml`. Hard-coded UI strings are prohibited. Log messages (`LOG_DBG`/`LOG_ERR`) are exempt.

**NFR-7** (orientation completeness): All four orientations SHALL be explicitly tested for correct layout by verifying switch/case coverage in orientation-aware rendering paths. No layout dimension SHALL be hard-coded as 800 or 480; `renderer.getScreenWidth()` / `renderer.getScreenHeight()` and `renderer.getOrientedViewableTRBL()` SHALL be used.

**NFR-8** (no exceptions / no RTTI): The firmware is compiled with `-fno-exceptions` and `-fno-rtti`. No exception-throwing code, `std::bad_alloc`, or `dynamic_cast` is permitted anywhere in new or modified code.

**NFR-9** (battery / e-ink behavior): E-ink displays draw negligible power when the image is static. The cooking-mode sleep suppression (FR-22–FR-24) is acceptable from a power perspective during active cooking sessions. The 2-hour safety ceiling (FR-24) prevents indefinite battery drain if the device is forgotten on the counter.

**NFR-10** (performance): A page turn SHALL require deserializing exactly one page from the cache file. No full re-parse of the source Markdown SHALL occur during navigation of a cached recipe. Cache build (cold open) SHALL display a progress popup consistent with the EPUB cache build UX, so the user knows the device is working.

**NFR-11** (SPIFFS write throttling): The `cookingModeKeepAwake` setting write SHALL be guarded by a value-change check (write only if the value differs from the stored value), per the project's SPIFFS write throttling discipline. Progress saves (page number) SHALL be written on activity exit, not on every page turn.

**NFR-12** (string safety): `std::string_view` SHALL NOT be passed to C-style APIs (renderer draw calls, `snprintf`, SdFat paths). Any `string_view` crossing a C API boundary SHALL be converted to a null-terminated form via `std::string(view).c_str()` or a stack `char[]` buffer with `snprintf`.

**NFR-13** (SD thread safety): All SD card access in the Markdown pipeline SHALL go through `HalStorage` / `HalFile`. Direct calls to SdFat, `FsBaseFile`, or `SDCardManager` are prohibited.

---

## 7. Out of Scope (v1)

The following features are explicitly deferred. Any implementation that adds RAM pressure without commensurate reading-experience benefit is rejected per the upstream philosophy ("dedicated reading device, features must justify RAM cost"):

- **Interactive checkbox state**: Tapping an ingredient or step to mark it done. Physical buttons make checkbox interaction clunky; deferred pending UX design.
- **Recipe scaling / unit conversion math**: Multiplying ingredient quantities by a serving count. Requires a parser for embedded quantities and adds significant complexity.
- **Embedded images in Markdown**: `![alt](path)` tags. E-ink bitmaps are expensive in RAM; image support requires a separate image pipeline. Silently skipped in v1.
- **Markdown tables**: Complex layout; silently skipped in v1.
- **Links**: URLs are discarded; link text is rendered as plain text.
- **Code blocks / code spans**: Rendered as plain text in v1.
- **Shopping lists**: Generating or exporting a consolidated ingredient list.
- **Network recipe APIs / scrapers**: Fetching recipes from the internet.
- **Audio timers**: No speaker/buzzer on the X4.
- **Frontmatter for `.txt` files**: Plain-text recipes remain plain-text in v1.
- **Tag index UI**: Tags are stored in cache (FR-20) but not surfaced in a browsable tag view until the optional tag-browsing work in Phase 3 (PROJECT_PLAN.md §3.3).
- **Multi-level tag browsing**: Folder-based categories are sufficient for v1.

---

## 8. Phasing Summary

Full implementation sequencing is detailed in `PROJECT_PLAN.md`. At a high level:

**Phase 0 — Rebrand & Cleanup**: Remove OPDS and KOReader code (FR-32, FR-33), repoint OTA URL (FR-35), rebrand boot screen and web UI (FR-31, FR-28), reset version to 0.1.0. No new features; the goal is a clean, shippable base with no dead code.

**Phase 1 — Markdown Core**: Vendor MD4C into `lib/Markdown/`, implement the frontmatter parser, implement `MarkdownReaderActivity` with full pagination, progress save/restore, orientation support, status bar, and the pages cache (`pages.bin`, `meta.bin`). Implement the 96KB fallback path (FR-8). All v1 element types rendered correctly.

**Phase 2 — Metadata & Example Delivery**: Wire frontmatter metadata into the library list (FR-13, FR-14) and recipe header block (FR-10). Implement `EXAMPLE.md` fixture embedding and auto-provisioning (FR-17, FR-9). Add all new `STR_*` i18n keys to English YAML and regenerate.

**Phase 3 — Cooking Mode & Categories**: Implement `cookingModeKeepAwake` setting and `preventAutoSleep()` override (FR-21–FR-25). Implement folder-based category browsing in `/Recipes/` (FR-12). Add cooking-mode status bar indicator. Optionally implement tag-index browsing (FR-20) — folder browsing alone satisfies the category requirement if it slips.

**Phase 4 — Polish & Divergence Management**: Documentation sweep, web UI recipe upload UX improvements (FR-26–FR-28), logo refresh, release workflow + OTA end-to-end verification (FR-35, FR-40), upstream cherry-pick policy, regression testing of EPUB and plain-text readers, CI green across all build environments.

---

## 9. Success Metrics

The v0.1.0 release is considered successful when ALL of the following are verifiable:

| ID | Metric | Verification Method |
|----|--------|---------------------|
| SM-1 | `EXAMPLE.md` renders all v1 element types correctly in all 4 orientations | Manual device test in Portrait, Inverted, Landscape CW, Landscape CCW |
| SM-2 | `.txt` and `.epub` reading is regression-free | Open 3+ representative files of each type; confirm identical behavior to pre-fork baseline |
| SM-3 | A 50KB `.md` recipe paginates without OOM | Open test file, page through all pages; heap never drops below 50KB free |
| SM-4 | Cache rebuilds correctly on settings change | Change font size; confirm rebuild popup; confirm new layout; confirm old cache file replaced |
| SM-5 | Fresh SD card (no `/Recipes/`) gets `/Recipes/EXAMPLE.md` on first boot | Flash firmware to device with blank SD; boot; verify file exists |
| SM-6 | Zero references to OPDS or KOReader in `src/` and `lib/` | `grep -r "opds\|koreader\|KOReader\|OPDS" src/ lib/` returns no matches (case-insensitive) |
| SM-7 | OTA URL does not point to upstream CrossPoint Reader releases | Inspect `src/network/OtaUpdater.cpp`; confirm URL references CrossPoint CookBook fork |
| SM-8 | Cooking mode suppresses sleep for a Markdown recipe | Open `.md` file; wait past normal sleep timeout; confirm screen stays on |
| SM-9 | Cooking mode safety ceiling fires at 2 hours | Automated or manual: simulate 2 hours of inactivity; confirm sleep resumes |
| SM-10 | All new user-facing strings use `tr()` | `grep -rn '"[A-Z]' src/activities/MarkdownReader` finds no bare string literals passed to renderer |

---

## 10. Open Questions

**OQ-1 — Checkbox glyph upgrade path**: Unicode glyphs ☐ (U+2610) and ☑ (U+2611) are more visually clear than ASCII `[ ]`/`[x]`. The built-in UI font's coverage of these code points has not been verified. If coverage is confirmed (or the font is extended), v1.x could upgrade to Unicode glyphs without a breaking change. Decision needed: who verifies glyph coverage, and in which milestone?

**OQ-2 — Interactive ingredient checking UX with physical buttons**: Physical side buttons (Up/Down) are used for page navigation. Front buttons (Confirm, Back, Left, Right) are available. A future interactive checkbox feature would need a UX model that does not conflict with page navigation. Options include: a dedicated "check mode" toggled by a button combo, or a D-pad-style cursor. No decision needed for v1; document here for future-release design.

**OQ-3 — Cooking mode safety ceiling duration**: The 2-hour ceiling (FR-24) is a reasonable default but has not been validated against real cooking session lengths. Braised dishes, stock, and fermentation projects can run 8+ hours. Consider making the ceiling configurable in settings (e.g., 1h / 2h / 4h / disabled), or raising the default. Decision needed before Phase 3 implementation.

**OQ-4 — Frontmatter support for `.txt` files**: Plain `.txt` recipe files are common. A lightweight frontmatter parser for `.txt` would let users add metadata to text recipes without converting them to Markdown. This is explicitly out of scope for v1 but may be a low-effort addition in v1.x given the parser is already written for `.md`. Decision needed for roadmap prioritization.

**OQ-5 — Web UI recipe upload default destination**: The web UI currently allows selecting an upload destination. Should `/Recipes/` be pinned as the only destination for `.md` files, or should users retain the ability to upload to arbitrary SD paths? Pinning simplifies UX for Persona C; arbitrary paths benefit Persona B. Decision needed for Phase 1/2 web UI work.

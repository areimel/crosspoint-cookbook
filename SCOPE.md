# Project Vision & Scope: CrossPoint CookBook

CrossPoint CookBook is a dedicated kitchen recipe reader for the Xteink X4 (ESP32-C3). It is a fork of CrossPoint Reader, diverging freely to serve a single, focused mission.

## 1. Core Mission

To provide a lightweight, high-performance recipe-reading experience that maximises the potential of the X4 in the kitchen. Recipes are the primary document type. The device should do one thing exceptionally well: **display recipes clearly and reliably while cooking**.

Every proposed feature must justify its RAM cost (hard ceiling: ~380 KB) against a concrete benefit to the recipe-reading experience.

## 2. Scope

### In-Scope

*Features that directly serve the recipe-reading mission.*

* **Recipe Formats:** Markdown (`.md`, preferred) and plain text (`.txt`) are the primary formats. EPUB is retained as a secondary format but is not a promoted feature.
* **Recipe Navigation:** `/Recipes/` folder-first browsing on the SD card. Simple, intuitive file and folder navigation.
* **Cooking Mode:** Keep the display awake (`preventAutoSleep()`) while a recipe is open — no screen timeouts mid-cook.
* **Recipe Metadata:** YAML-style frontmatter (`title`, `servings`, `prep_time`, `cook_time`, `total_time`, `tags`) parsed on first open and cached.
* **Markdown Rendering:** H1–H3 headers, bold, italic, bullet lists, numbered lists, horizontal rules, blockquotes, static task checkboxes. No dynamic interaction.
* **Legibility & Typography:** Font family and size selection, line spacing, screen margins, anti-aliasing. E-ink display optimisation.
* **Local File Transfer:** Wi-Fi web server for uploading and downloading recipes. Calibre Wireless for sending files from Calibre.
* **Custom Fonts:** SD card font loading for extended script support.
* **Language Support:** UI internationalisation via the existing i18n system.
* **E-Ink Driver Refinement:** Ghosting management, refresh frequency control.
* **Clock Display:** NTP-synced time display where feasible given the ESP32-C3's internal RTC limitations.

### Out-of-Scope

*Rejected because they compromise stability, consume disproportionate RAM, or fall outside the recipe-reading mission.*

* **OPDS Catalog Browsing:** Removed. Ebook-ecosystem integrations (OPDS servers, catalog browsing and downloading) are permanently out of scope for this fork.
* **KOReader Sync:** Removed. Progress sync with external ebook sync servers is out of scope.
* **Active Connectivity:** No RSS readers, news aggregators, or web browsers. Background Wi-Fi tasks drain the battery and complicate the single-core CPU's execution.
* **Interactive Apps:** No notepads, calculators, or games.
* **Media Playback:** No audio players or audiobooks.
* **Complex Annotation:** No typed notes.
* **PDF Rendering:** Fixed-layout PDFs require image-based rendering — constant panning and zooming produces a poor experience on e-ink.

### In-Scope — Technically Unsupported

*Align with the mission but are impractical on current hardware.*

* **Animated images / GIFs:** Not supported; fall back to `[Image]` placeholder.
* **Very large Markdown files (>96 KB):** Rejected gracefully to bound peak parse-time heap usage.

## 3. Feature Evaluation

New features are evaluated against this question:

> **Does this measurably improve the recipe-reading experience for someone standing in a kitchen, and does it fit within the device's 380 KB RAM budget?**

If the answer is no — or if the feature belongs to the broader ebook-ecosystem world (OPDS, sync protocols, catalog browsing) — it is out of scope for CrossPoint CookBook.

See [PROJECT_BRIEF.md](PROJECT_BRIEF.md), [PRD.md](PRD.md), and [PROJECT_PLAN.md](PROJECT_PLAN.md) for the detailed feature roadmap.

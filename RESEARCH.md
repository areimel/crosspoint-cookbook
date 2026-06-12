# CrossPoint CookBook — Background Research

**Research Conducted**: 2026-06-12

---

## Table of Contents

1. [The CrossPoint Reader Project](#1-the-crosspoint-reader-project)
2. [Xteink Hardware](#2-xteink-hardware)
3. [CrossPoint Forks & Derivative Projects](#3-crosspoint-forks--derivative-projects)
4. [Markdown Rendering on Embedded Devices](#4-markdown-rendering-on-embedded-devices)
5. [Community Context & User Reception](#5-community-context--user-reception)
6. [Implications for CrossPoint CookBook](#6-implications-for-crosspoint-cookbook)
7. [Sources](#7-sources)

---

## 1. The CrossPoint Reader Project

**GitHub**: https://github.com/crosspoint-reader/crosspoint-reader

CrossPoint Reader is an open-source e-reader firmware for ESP32C3-based e-paper readers. The project is community-driven, fully hackable, and free forever, filling gaps left by stock manufacturer firmware.

### Project Stats
- **Stars**: 5,169
- **Forks**: 926
- **Open Issues**: 210
- **Open Pull Requests**: 99
- **Code Composition**: 74.6% C, 22.2% C++

### Latest Release: v1.3.0 (May 15, 2026)
- **Changes**: 145 from 53 contributors (32 newcomers)
- **Core Features**:
  - EPUB 2/3 rendering with embedded styles, images, hyphenation, kerning, and chapter navigation
  - Format support: EPUB, XTC, XTCH, TXT, BMP
  - SD-card custom fonts (.cpfont binary format with on-demand glyph loading)
  - X3 gyroscope tilt page-turn support (QMI8658 IMU)
  - Focus Reading mode (Bionic-Reading-like functionality)
  - Keyboard redesign
  - OPDS overhaul with in-catalog search, pagination, and multi-server support
  - KOSync improvements with xpath paragraph-level mapping
  - Web UI file transfer, WebDAV, Calibre connectivity, and OTA updates
  - 24 UI languages

### Project Leadership & Governance
- **Maintainer**: Dave Allie (acquired the X4 "on a whim")
- **Initial POC**: CidVonHighwind
- **Governance Model**: Contributor guidelines with ideas discussion board prior to development

### Hardware Constraint
- **ESP32-C3 RAM**: ~380KB usable (the primary project constraint)
- Drives aggressive SD-card caching throughout the firmware

### Roadmap
See https://crosspointreader.com/roadmap

- **Phase 0 (In Progress)**: RTL text support, offline dictionaries, bookmarks, transparent sleep screens
- **Phase 1**: Consolidation and footprint reduction
- **Phase 2**: Support for multiple ESP32 devices beyond Xteink; recovery bridge for locked devices
- **Phase 3**: Deeper reading experience (advanced rendering, typography, hyphenation, support for underserved languages)

---

## 2. Xteink Hardware

### Xteink X4
**Product Page**: https://www.xteink.com/products/xteink-x4

- **Display**: 4.26" E-Ink, 800×480 resolution, 220 PPI, SSD1677 family controller
- **Processor**: ESP32-C3 MCU
- **Storage**: microSD support (32GB max)
- **Battery**: 650 mAh (~14 days at 1–3 hours daily usage)
- **Dimensions**: 114 × 69 × 5.9 mm
- **Weight**: 74 g
- **Input**: Physical page-turn buttons
- **Connectivity**: WiFi + Bluetooth
- **Price**: $69 USD
- **Accessories**: MagSafe-compatible magnetic rings

### Xteink X3
**Product Page**: https://www.xteink.com/products/xteink-x3

- **Display**: 3.7" E-Ink, 250 PPI
- **Processor**: ESP32-C3 MCU
- **Dimensions**: ~5.1 mm thin, 58 g
- **Input**: Gyroscope shake-to-page-turn feature
- **Charging**: Magnetic pogo-pin charging
- **Storage**: 16GB internal + microSD support
- **Price**: $79 USD

### Market & Availability
- X3 and X4 are the primary ESP32-C3 models currently available
- No X5 exists
- Rumored Android-based XTEINK S4 expected early 2026
- Sold via xteink.com, Amazon, eBay

---

## 3. CrossPoint Forks & Derivative Projects

The CrossPoint Reader codebase has spawned a vibrant ecosystem of forks and derivatives, demonstrating strong community adoption:

### Major Forks

**CrossPet**
- **GitHub**: https://github.com/trilwu/crosspet
- **Site**: https://trilwu.github.io/crosspet/
- Features: Tamagotchi-style virtual chicken fed by reading milestones; flashcards, weather, Pomodoro timer; 5 mini-games (Chess AI, Caro/Gomoku, Sudoku, Minesweeper, 2048); Vietnamese UI with full diacritics support; 3 font families; lunar calendar integration

**crosspoint-reader-cjk**
- **GitHub**: https://github.com/aBER0724/crosspoint-reader-cjk
- Features: Chinese/Japanese/Korean optimizations; first-line indent handling; CJK word spacing fixes; streaming CSS parser for memory efficiency; UI fonts capped at 20pt due to RAM constraints

**CrossInk**
- **GitHub**: https://github.com/uxjulia/CrossInk
- Features: Improved font rendering, minimal reading stats, Bionic-Reading-like features
- **Derivative**: CrossInk Carousel (book-cover-centric UI variant)

### Other Notable Forks
- **inx**: Tabbed-navigation UI reimagining
- **PlusPoint**: Custom JavaScript applications
- **CPR-vCodex**: Reading-habit tracking
- **ForkDrift-crosspointReader**: General enhancements
- **crosspoint-reader-papers3**: M5Stack Paper S3 port (unmaintained)
- **t5s3-reader**: LilyGo T5 ePaper S3 4.7" port

**Full Fork List**: https://github.com/crosspoint-reader/crosspoint-reader/forks

### Related Alternative: Papyrix Reader
**GitHub**: https://github.com/bigbag/papyrix-reader (not a CrossPoint fork, but related alternative firmware)

- **Formats Supported**: EPUB, FB2, Markdown, TXT
- **Markdown Engine**: MD4C (with SD-card page caching)
- **Typography**: Knuth-Plass line breaking (TeX-quality justification)
- **CJK Support**: Comprehensive Chinese/Japanese/Korean coverage
- **Significance**: Proves both markdown feasibility on Xteink hardware AND the viability of MD4C + SD-card caching pattern

---

## 4. Markdown Rendering on Embedded Devices

### MD4C Parser
**GitHub**: https://github.com/mity/md4c

- **Architecture**: Single source file + header; no dependencies beyond stdlib
- **Interface**: Single `md_parse()` entry point with SAX-like callbacks
- **Compliance**: CommonMark 0.31 standard
- **Performance**: Faster than cmark (the CommonMark reference implementation)
- **Build Compatibility**: Available on Conan; compatible with `-fno-exceptions` flag used in CrossPoint
- **Proven Track Record**: Already deployed in Papyrix Reader on identical Xteink hardware

### Alternative Parsers
- **cmark**: CommonMark reference implementation in C; slower than MD4C for embedded use
- **JavaScript Engines** (Marked, Snarkdown): Unsuitable for C/embedded firmware; Marked ~20–30 KB, Snarkdown ~1 KB — both require interpreter overhead incompatible with ESP32 constraints

### Related Reading
- **Markdown Rendering Comparison**: https://dasroot.net/posts/2026/04/markdown-rendering-engines-commonmark-gfm-pandoc-compared/
- **Full Linux Incompatibility**: KOReader supports markdown but requires full Linux environment — too heavy for ESP32-C3

### Embedded Pattern: Proven by Papyrix
The successful pattern for embedded markdown rendering:
1. **Parse** markdown file with MD4C
2. **Paginate** rendered content to fit display
3. **Cache pages** to SD card (.crosspoint/ structure)
4. **Restore progress** across sessions via progress.bin

This architecture respects the 380 KB RAM ceiling while maintaining responsive pagination.

---

## 5. Community Context & User Reception

### Press & Reviews

**Aftermath.site** (https://aftermath.site/xteink-x4-cheap-hackable-ereader-crosspoint-review/)
- Characterizes X4 + CrossPoint as "the beaten up paperback of eReaders"
- Key appeal: Affordable ($50–70), no touchscreen/backlight, fully hackable
- User sentiment: Enthusiastic Reddit community sharing custom lock screens, calendar displays, Doom ports; "man, I kinda want one" vibe
- Critical finding: Custom firmware (CrossPoint) is **essential to adoption** — stock firmware leaves gaps

**Community Guide**
- **Discord**: Xteink eReader Community (https://www.answeroverflow.com/c/1440809779944624179)
- **Unofficial Guide**: Xteink X4 Complete Community Guide v2

**Additional Coverage**
- v1.3.0 Launch: https://www.svartling.net/2026/05/the-open-source-e-reader-revolution.html
- Community Curated List: https://github.com/asapelkin/awesome-eink

### Strengths Cited by Users
- Portability and low cost
- Hackability (Doom ports, manga readers, calendar displays, custom firmwares)
- Strong community support
- Magnetic attachment (MagSafe)

### Limitations Cited by Users
- No touchscreen or backlighting
- Limited format compatibility in stock firmware (addressed by CrossPoint custom firmware)
- UV sensitivity of white models
- Limited built-in fonts (addressed by v1.3.0 SD card custom fonts)

### Feature Requests & Community Priorities
- Support for more languages
- WebDAV (delivered in v1.3.0)
- CJK optimizations (delivered via community forks like crosspoint-reader-cjk)
- **Markdown support** (delivered ONLY in Papyrix alternative firmware — NOT in CrossPoint Reader itself)

---

## 6. Implications for CrossPoint CookBook

### Markdown Parser Selection
**Decision: MD4C**
- MD4C is the proven, production-tested choice for embedded markdown rendering on Xteink hardware
- Papyrix Reader demonstrates its viability on identical ESP32-C3 + 380 KB RAM constraints
- Single C file with SAX-like callbacks makes it compatible with CrossPoint's `-fno-exceptions` build environment
- Maintains CommonMark 0.31 compliance without external dependencies

### RAM-Constrained Architecture
The 380 KB RAM ceiling necessitates the same architectural pattern Papyrix uses:
- **Markdown → Paginate → Cache** workflow
- Parse markdown files into pages
- Cache rendered pages to `.crosspoint/md_<hash>/` directory structure
- Restore reading position via progress.bin across sessions
- This allows arbitrarily large recipes to fit within RAM budgets

### Market Opportunity: Recipes as Unserved Niche
- Extensive fork ecosystem exists: games (CrossPet), language optimizations (cjk), reading features (CrossInk, Bionic Reading)
- **No existing fork or derivative targets recipe reading**
- Community is actively requesting markdown support, yet CrossPoint Reader itself lacks it
- CrossPoint CookBook fills an explicit gap: a recipe-focused reader delivering markdown + pagination + offline caching on affordable, hackable hardware
- Positioning: "Carry your cookbook everywhere — affordable, battery-lasts-two-weeks, MagSafe to your fridge"

### Fork Ecosystem Health
The presence of 926+ forks (CrossPet, cjk, CrossInk, inx, PlusPoint, etc.) proves:
- CrossPoint's codebase **forks well** without fragmentation
- Clear separation of concerns (UI activities, renderer, I18n, HAL)
- Community extends it rather than replaces it
- Strong contributor guidelines and governance prevent drift

### Technical Confidence
- SAX-style callback architecture of MD4C integrates naturally with CrossPoint's activity lifecycle
- SD-card caching pattern is already proven in production (Papyrix + CrossPoint's own EPUB/XTC caching)
- UITheme and GfxRenderer accommodate the v1 recipe layout (headers, lists, emphasis, blockquotes, horizontal rules) without modification
- Hardware platform (ESP32-C3 @ 160 MHz) has sufficient CPU for MD4C parsing + rendering loop

---

## 7. Sources

### Official Projects
- CrossPoint Reader GitHub: https://github.com/crosspoint-reader/crosspoint-reader
- CrossPoint Reader Roadmap: https://crosspointreader.com/roadmap
- Xteink X4 Product: https://www.xteink.com/products/xteink-x4
- Xteink X3 Product: https://www.xteink.com/products/xteink-x3

### Community Forks & Derivatives
- CrossPet: https://github.com/trilwu/crosspet
- CrossPet Site: https://trilwu.github.io/crosspet/
- crosspoint-reader-cjk: https://github.com/aBER0724/crosspoint-reader-cjk
- CrossInk: https://github.com/uxjulia/CrossInk
- CrossPoint Forks (Full List): https://github.com/crosspoint-reader/crosspoint-reader/forks
- Papyrix Reader: https://github.com/bigbag/papyrix-reader

### Markdown Rendering
- MD4C: https://github.com/mity/md4c
- cmark (CommonMark Reference): https://github.com/commonmark/cmark
- Markdown Rendering Comparison: https://dasroot.net/posts/2026/04/markdown-rendering-engines-commonmark-gfm-pandoc-compared/

### Press & Community
- Aftermath.site Review: https://aftermath.site/xteink-x4-cheap-hackable-ereader-crosspoint-review/
- Xteink Discord Community: https://www.answeroverflow.com/c/1440809779944624179
- v1.3.0 Launch Coverage: https://www.svartling.net/2026/05/the-open-source-e-reader-revolution.html
- awesome-eink Curated List: https://github.com/asapelkin/awesome-eink

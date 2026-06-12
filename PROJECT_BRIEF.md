# CrossPoint CookBook
**A dedicated kitchen recipe reader, fork of CrossPoint Reader — glare-free, flour-tolerant, no screen fatigue.**

---

## Vision

The Xteink X4 is already a near-perfect kitchen companion: e-ink display readable in full sunlight, weeks of battery life, and a $69 price tag that makes splatter anxiety tolerable. CrossPoint CookBook repurposes the open-source CrossPoint Reader firmware to make it a first-class recipe display. Users write recipes in Markdown on any computer, load them over WiFi or SD card, and cook from a device that sits happily on the counter without ever asking them to scroll past sponsored content.

---

## The Product in One Paragraph

CrossPoint CookBook is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) (5.1k stars), the open-source e-reader firmware for the Xteink X4 (ESP32-C3, 4.26" 800×480 e-ink, ~380KB RAM, SD card, WiFi). The fork diverges freely from upstream: the home screen and UI are rebranded around recipes, the boot screen and web UI become CrossPoint CookBook, and the version resets to 0.1.0. The central new capability is real Markdown rendering — the upstream firmware detects `.md` files but renders them as plain text; CookBook fills that intended gap using a vendored MD4C parser integrated into the existing layout and SD page-cache pipeline. Users write recipes as Markdown (preferred) or plain `.txt`, load them via the existing WiFi web uploader or SD card, and navigate them with the hardware side buttons.

---

## Confirmed Product Decisions

1. **Recipe-first, EPUB retained quietly.** The home screen and UI are rebranded around recipes. EPUB book reading continues to work but is de-emphasized. Ebook-only extras (OPDS catalog browsing, KOReader sync) are removed entirely.

2. **Full rebrand, diverge freely from upstream.** Boot screen, web UI, and docs all become CrossPoint CookBook. Upstream merges become manual cherry-picks on a case-by-case basis. Version resets to 0.1.0.

3. **Markdown v1 feature set.** Supported syntax: headers (H1–H3), bold, italic, bullet lists, numbered lists, horizontal rules, blockquotes, and task checkboxes (`- [ ]`, rendered statically in v1).

4. **Phased recipe features.** Cooking-mode display (screen never sleeps while a recipe is open); recipe metadata via YAML frontmatter (title, servings, prep/cook/total time, tags); category browsing (folders first, tag index in a later phase).

---

## What Changes vs Upstream

- Real Markdown rendering engine (vendored MD4C parser in a new `lib/Markdown`, reusing the existing layout/pagination pipeline and SD page cache pattern)
- Recipe-first home screen and full rebrand (boot screen, web UI, docs)
- `/Recipes/` folder convention with an auto-provisioned `EXAMPLE.md` starter recipe
- Frontmatter metadata displayed in the library list and recipe header
- Cooking mode (display stay-awake while a recipe is open)
- Removal of OPDS catalog browsing and KOReader sync
- OTA updater repointed to this fork's releases

## What Stays

- EPUB and plain `.txt` reading, file browser
- WiFi web upload server (WebDAV + web UI — already accepts `.md`)
- Settings system, custom SD fonts, 26-language i18n, themes, button remapping
- OTA update mechanism (infrastructure retained, URL repointed)

---

## Key Risks

The 380KB RAM ceiling governs every implementation decision: the Markdown parser will enforce a parse cap of approximately 96KB per file, falling back to plain-text rendering for larger files. The single most critical day-one fix before any public release is repointing the OTA updater URL — upstream's release URL is hard-coded in the firmware, meaning any device running CookBook that checks for updates would silently "update" itself back into upstream CrossPoint Reader firmware.

---

## Related Documents

- [PRD.md](PRD.md) — Product requirements and detailed feature specifications
- [PROJECT_PLAN.md](PROJECT_PLAN.md) — Phased implementation plan and milestones
- [RESEARCH.md](RESEARCH.md) — Background research (CrossPoint project, Xteink hardware, fork ecosystem, embedded Markdown parsers, community)
- [EXAMPLE.md](EXAMPLE.md) — Starter recipe bundled with the firmware
- [CrossPoint Reader upstream](https://github.com/crosspoint-reader/crosspoint-reader) — Source fork base

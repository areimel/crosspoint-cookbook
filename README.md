# CrossPoint CookBook

**Recipe-reader firmware for the Xteink X4 — write recipes in Markdown, cook with e-ink.**

CrossPoint CookBook is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) that turns the Xteink X4 into a dedicated kitchen recipe display. Write recipes as Markdown (or plain `.txt`) on any computer, load them over WiFi or SD card, and cook from a glare-free e-ink screen that sits happily on the counter without ads, paywalls, or auto-dimming.

This repo: [github.com/areimel/crosspoint-cookbook](https://github.com/areimel/crosspoint-cookbook) — maintained by Alec Reimel.

For the original upstream README, see [README-ORIGINAL.md](./README-ORIGINAL.md).

---

## Project Status

**Pre-development — planning complete, implementation not yet started.**

The firmware currently running in this repo is functionally **CrossPoint Reader v1.3.0** (upstream). Markdown rendering and all recipe-specific features listed below are **planned, not yet implemented**. Development follows the phased roadmap in the planning documents below.

| Document | Purpose |
|---|---|
| [PROJECT_BRIEF.md](./PROJECT_BRIEF.md) | Executive summary — vision, product decisions, key risks |
| [PRD.md](./PRD.md) | Full product requirements and feature specifications |
| [PROJECT_PLAN.md](./PROJECT_PLAN.md) | Phased implementation roadmap with per-task checklists |
| [RESEARCH.md](./RESEARCH.md) | Background research: CrossPoint project, Xteink hardware, fork ecosystem, Markdown parsers |
| [EXAMPLE.md](./EXAMPLE.md) | Starter recipe — the format reference and first-boot fixture |

---

## How It Will Work

**1. Write a recipe on any computer.**

Create a `.md` file with optional YAML frontmatter:

```markdown
---
title: Rustic Herb & Garlic Skillet Chicken
servings: 4
prep_time: 15 minutes
cook_time: 35 minutes
tags: chicken, weeknight dinner, one-pan
---

# Rustic Herb & Garlic Skillet Chicken

## Ingredients

- [ ] 4 boneless, skinless chicken breasts
- [ ] 6 cloves garlic, thinly sliced
- [ ] 1 cup chicken broth

## Instructions

1. **Season** the chicken generously with salt and pepper.
2. **Heat** oil in a skillet over medium-high heat.
3. **Sear** chicken 4–5 minutes per side until golden.
```

**2. Load it onto the device.**

- **WiFi upload**: connect the device to your home WiFi (or use its built-in hotspot), browse to `crosspoint.local`, and drag-and-drop `.md` files into the `/Recipes/` folder via the web UI.
- **SD card**: copy `.md` files directly to `/Recipes/` on the SD card.

A starter recipe (`EXAMPLE.md`) will be written to `/Recipes/` automatically on first boot.

**3. Cook.**

Open the recipe from the home screen. Cooking mode keeps the display awake so you never have to reach for the button with floury hands.

---

## Planned Markdown Support

> **Status: planned for v0.1.x — not yet implemented.**

### Supported in v1

| Element | Syntax | Rendering |
|---|---|---|
| Headers H1–H3 | `#`, `##`, `###` | Bold; H1 centered with margins, H2–H3 left-aligned |
| Bold | `**text**` | Bold weight |
| Italic | `*text*` | Italic style |
| Bold + italic | `***text***` | Bold italic |
| Bullet lists | `- item` (nestable) | Indented with `•` prefix; nested indents supported |
| Numbered lists | `1. item` | Indented with numeral prefix |
| Task checkboxes | `- [ ] item` / `- [x] item` | `[ ]` / `[x]` prefix (static in v1; ingredient lists) |
| Blockquotes | `> text` | Indented, italic — use for tips and notes |
| Horizontal rules | `---` | Full-width rule; great for separating Ingredients from Instructions |

### Not in v1

Tables, images, links, code blocks, and interactive (tappable) checkboxes are out of scope for the initial release.

---

## What's Inherited from CrossPoint

CrossPoint CookBook is built on the full CrossPoint Reader codebase. The following features are retained and fully functional:

- **EPUB and TXT reading** — still works; de-emphasized in the UI in favor of recipes.
- **File browser** — folder navigation, hidden-file toggle, long-press delete.
- **WiFi workflows** — web file upload UI, WebSocket fast uploads, WebDAV, AP hotspot + STA mode with QR helpers.
- **Custom SD-card fonts** — install `.cpfont` files from the SD card without reflashing.
- **26 UI languages** — full localization and RTL support.
- **Themes** — Classic, Lyra, Lyra 3-Covers, RoundedRaff.
- **Button remapping** — front and side buttons configurable per user preference.
- **OTA updates** — update mechanism retained, repointed to this fork's releases (not upstream CrossPoint).

**Removed from upstream:**

- OPDS catalog browsing (removed in Phase 0)
- KOReader progress sync (removed in Phase 0)

---

## Installing

### Web installer — upstream CrossPoint only

The official web flasher at [crosspointreader.com/#flash-tools](https://crosspointreader.com/#flash-tools) installs upstream CrossPoint Reader, **not CrossPoint CookBook**. Until CookBook publishes its own releases, install by building from source (see [Development](#development) below).

### Build from source (current method)

See [Development quick start](#development-quick-start) below. `pio run --target upload` builds and flashes the firmware to a connected device.

### USB-locked devices

Some Xteink units purchased from third-party stores (e.g. AliExpress) ship with USB flashing locked from the factory. If your device is locked, use the **Xteink Unlocker** tool at [crosspointreader.com/#unlock-tool](https://crosspointreader.com/#unlock-tool) before flashing.

**You do not need this tool if you bought directly from xteink.com.**

> ### Warning: read before using the unlocker
>
> The only officially supported firmwares in the unlock tool are CrossPoint and CrossInk. Flashing any unsupported firmware on a USB-locked device may permanently brick it or leave it with no recovery path. Once USB flashing is re-locked, OTA is your only way back — if the firmware you flashed doesn't support OTA, there is no way out.

---

## Development

### Quick start

#### Prerequisites

- [pioarduino](https://github.com/pioarduino/pioarduino) or VS Code + pioarduino plugin
- Python 3.8+
- `clang-format` 21
- USB-C cable supporting data transfer

#### Clone

```bash
git clone --recursive https://github.com/areimel/crosspoint-cookbook
cd crosspoint-cookbook

# if cloned without --recursive:
git submodule update --init --recursive
```

#### Build / flash / monitor

```bash
pio run --target upload
```

#### Pre-PR checks

```bash
./bin/clang-format-fix
pio check -e default
pio run -e default
```

#### Serial debugging

```bash
# Install dependencies once
python3 -m pip install pyserial colorama matplotlib

# Linux / macOS
python3 scripts/debugging_monitor.py

# macOS (specify port if needed)
python3 scripts/debugging_monitor.py /dev/cu.usbmodem2101
```

Minor adjustments may be required on Windows.

### Contributing docs

- [Contributing overview](./docs/contributing/README.md)
- [Architecture](./docs/contributing/architecture.md)
- [Development workflow](./docs/contributing/development-workflow.md)
- [Testing and debugging](./docs/contributing/testing-debugging.md)
- [User Guide](./USER_GUIDE.md)

### Local overrides

Create `platformio.local.ini` (gitignored) for personal settings like serial port and debug flags. Never commit this file.

```ini
[env:default]
upload_port = COM7
monitor_port = COM7
```

---

## Credits and License

CrossPoint CookBook is a fork of **[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)**, created by **Dave Allie** and maintained by a generous community of open-source contributors. The original project is the foundation this fork is built on — huge credit and thanks to everyone who made it what it is.

CrossPoint Reader was itself inspired by [diy-esp32-epub-reader](https://github.com/atomic14/diy-esp32-epub-reader).

This project is licensed under the **MIT License** — see [LICENSE](./LICENSE) for the full text. Copyright (c) 2025 Dave Allie.

CrossPoint CookBook modifications copyright (c) 2026 Alec Reimel.

CrossPoint CookBook is not affiliated with Xteink or any device manufacturer.

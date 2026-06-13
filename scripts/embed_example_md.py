"""
PlatformIO pre-build script: embed EXAMPLE.md as a PROGMEM byte array.

Reads the repo-root EXAMPLE.md (binary) and emits src/ExampleRecipe.generated.h
containing two symbols:
  constexpr char exampleRecipeMd[] PROGMEM  — raw bytes (NOT null-terminated)
  constexpr size_t exampleRecipeMdSize       — byte count

Regeneration is skipped when the output file is newer than the source.
"""

import os
import sys


def embed(project_dir):
    source_md = os.path.join(project_dir, "EXAMPLE.md")
    output_h = os.path.join(project_dir, "src", "ExampleRecipe.generated.h")

    # Skip regeneration when output is up to date.
    if os.path.exists(output_h) and os.path.exists(source_md):
        if os.path.getmtime(source_md) <= os.path.getmtime(output_h):
            print("embed_example_md.py: up to date, skipping.")
            return

    with open(source_md, "rb") as f:
        data = f.read()

    with open(output_h, "w", encoding="utf-8") as h:
        h.write("// Auto-generated from EXAMPLE.md by scripts/embed_example_md.py — do not edit.\n")
        h.write("#pragma once\n")
        h.write("#include <pgmspace.h>\n\n")

        # Raw bytes, NOT null-terminated (written verbatim to SD card).
        h.write("constexpr char exampleRecipeMd[] PROGMEM = {\n")
        for i in range(0, len(data), 16):
            chunk = data[i:i + 16]
            hex_values = ", ".join(f"0x{b:02x}" for b in chunk)
            h.write(f"  {hex_values},\n")
        h.write("};\n\n")

        h.write(f"constexpr size_t exampleRecipeMdSize = {len(data)};\n")

    print(f"embed_example_md.py: Generated {output_h} ({len(data)} bytes)")


# PlatformIO/SCons entry point — Import and env are SCons builtins injected at runtime.
# When run directly with Python (e.g. for validation), project_dir is derived from __file__.
try:
    Import("env")           # noqa: F821  # type: ignore[name-defined]
    embed(env["PROJECT_DIR"])  # noqa: F821  # type: ignore[name-defined]
except NameError:
    _project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    embed(_project_dir)

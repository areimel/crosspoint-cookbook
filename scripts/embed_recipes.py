"""
PlatformIO pre-build script: embed every recipe under recipes/ as PROGMEM byte arrays.

Recursively scans the repo-root recipes/ directory for *.md files and emits
src/EmbeddedRecipes.generated.h containing, for each file:
  constexpr char recipe_<N>[] PROGMEM = { ... }   — raw bytes (NOT null-terminated)
plus a manifest the firmware iterates over at first boot:
  struct EmbeddedRecipe { const char* path; const char* data; size_t size; };
  constexpr EmbeddedRecipe embeddedRecipes[]      — SD path + data pointer + byte count
  constexpr const char* embeddedRecipeDirs[]      — dirs to mkdir, parents before children
  constexpr size_t embeddedRecipeCount / embeddedRecipeDirCount

The SD path is "/Recipes/" + the POSIX relative path of the file under recipes/, so
recipes/EXAMPLE.md -> /Recipes/EXAMPLE.md and recipes/Soups/Vichyssoise.md ->
/Recipes/Soups/Vichyssoise.md.

Regeneration is skipped when the output is newer than every source file AND every
directory in the recipes/ tree (directory mtimes change on add/remove, so the file
set is tracked too).
"""

import os
import sys


def _gather(recipes_dir):
    files = []
    for root, _dirs, names in os.walk(recipes_dir):
        for name in names:
            if name.lower().endswith(".md"):
                full = os.path.join(root, name)
                rel = os.path.relpath(full, recipes_dir).replace(os.sep, "/")
                files.append((rel, full))
    files.sort(key=lambda t: t[0])
    return files


def _dirs_for(rel_paths):
    # Unique directories needed under /Recipes, parents before children.
    dirs = ["/Recipes"]
    seen = {"/Recipes"}
    for rel in rel_paths:
        parts = rel.split("/")[:-1]  # drop the filename
        cur = "/Recipes"
        for p in parts:
            cur = cur + "/" + p
            if cur not in seen:
                seen.add(cur)
                dirs.append(cur)
    return dirs


def _newest_mtime(recipes_dir):
    newest = os.path.getmtime(recipes_dir)
    for root, _dirs, names in os.walk(recipes_dir):
        newest = max(newest, os.path.getmtime(root))
        for name in names:
            newest = max(newest, os.path.getmtime(os.path.join(root, name)))
    return newest


def _c_escape(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


def embed(project_dir):
    recipes_dir = os.path.join(project_dir, "recipes")
    output_h = os.path.join(project_dir, "src", "EmbeddedRecipes.generated.h")

    if not os.path.isdir(recipes_dir):
        print("embed_recipes.py: no recipes/ directory, nothing to embed.")
        return

    files = _gather(recipes_dir)
    if not files:
        print("embed_recipes.py: recipes/ has no .md files, nothing to embed.")
        return

    # Skip regeneration when the output is up to date with the whole tree.
    if os.path.exists(output_h) and _newest_mtime(recipes_dir) <= os.path.getmtime(output_h):
        print("embed_recipes.py: up to date, skipping.")
        return

    rel_paths = [rel for rel, _ in files]
    dirs = _dirs_for(rel_paths)

    with open(output_h, "w", encoding="utf-8") as h:
        h.write("// Auto-generated from recipes/ by scripts/embed_recipes.py — do not edit.\n")
        h.write("#pragma once\n")
        h.write("#include <pgmspace.h>\n")
        h.write("#include <cstddef>\n\n")

        # Raw bytes per file, NOT null-terminated (written verbatim to the SD card).
        for i, (rel, full) in enumerate(files):
            with open(full, "rb") as f:
                data = f.read()
            h.write(f"// {rel} ({len(data)} bytes)\n")
            h.write(f"constexpr char recipe_{i}[] PROGMEM = {{\n")
            for j in range(0, len(data), 16):
                chunk = data[j:j + 16]
                hex_values = ", ".join(f"0x{b:02x}" for b in chunk)
                h.write(f"  {hex_values},\n")
            h.write("};\n\n")

        h.write("struct EmbeddedRecipe {\n")
        h.write("  const char* path;\n")
        h.write("  const char* data;\n")
        h.write("  size_t size;\n")
        h.write("};\n\n")

        h.write("constexpr EmbeddedRecipe embeddedRecipes[] = {\n")
        for i, (rel, _full) in enumerate(files):
            sd_path = "/Recipes/" + rel
            h.write(f'  {{ "{_c_escape(sd_path)}", recipe_{i}, sizeof(recipe_{i}) }},\n')
        h.write("};\n\n")

        h.write("// Folders to create (parents before children) before writing the recipes.\n")
        h.write("constexpr const char* embeddedRecipeDirs[] = {\n")
        for d in dirs:
            h.write(f'  "{_c_escape(d)}",\n')
        h.write("};\n\n")

        h.write(f"constexpr size_t embeddedRecipeCount = {len(files)};\n")
        h.write(f"constexpr size_t embeddedRecipeDirCount = {len(dirs)};\n")

    print(f"embed_recipes.py: Generated {output_h} ({len(files)} recipes, {len(dirs)} dirs)")


# PlatformIO/SCons entry point — Import and env are SCons builtins injected at runtime.
# When run directly with Python (e.g. for validation), project_dir is derived from __file__.
try:
    Import("env")           # noqa: F821  # type: ignore[name-defined]
    embed(env["PROJECT_DIR"])  # noqa: F821  # type: ignore[name-defined]
except NameError:
    _project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    embed(_project_dir)

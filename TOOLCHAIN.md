# Toolchain Setup — CrossPoint CookBook (Windows)

> **Status as of 2026-06-12:** everything below is ALREADY INSTALLED and verified working on this machine.
> The baseline `pio run` completed green in 19m38s (Flash 79.4% / 5,202,401 B, RAM 30.9% / 101,188 B).
> Long-running `pio run` commands are normal — a clean build of this firmware takes ~20 minutes.
> You only need this file if you want to reproduce the setup or something breaks.

## Install commands

```powershell
# 1. Python 3.13 — REQUIRED. The pioarduino ESP32 platform rejects Python 3.14.
#    (System Python 3.14 stays installed; 3.13 is used only for PlatformIO.)
winget install Python.Python.3.13 --silent --accept-package-agreements --accept-source-agreements

# 2. PlatformIO under Python 3.13
py -3.13 -m pip install platformio

# 3. Host-test + formatting tools (fine under any Python)
python -m pip install cmake clang-format

# 4. Git submodule (open-x4-sdk) — required before first build
git submodule update --init --recursive
```

### Where things land

| Tool | Location |
|---|---|
| `pio` (PlatformIO 6.1.19) | `C:\Users\Alec\AppData\Local\Programs\Python\Python313\Scripts\pio.exe` — or run `py -3.13 -m platformio ...` |
| `cmake` 4.3.2, `clang-format` 22.1.5 | `C:\Users\Alec\AppData\Roaming\Python\Python314\Scripts\` (not on PATH by default) |
| ESP32 toolchain (~2 GB) | `C:\Users\Alec\.platformio\` (downloaded automatically on first `pio run`) |
| Host C++ compiler (for gtest) | VS Build Tools 18: `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools` |

## Build commands

```powershell
# IMPORTANT: the UTF-8 vars work around a real bug we hit — without them PlatformIO's
# output thread crashes on cp1252 encoding (UnicodeEncodeError) and the build HANGS forever.
$env:PYTHONIOENCODING = "utf-8"; $env:PYTHONUTF8 = "1"

py -3.13 -m platformio run              # default env (~20 min clean, fast incremental)
py -3.13 -m platformio run -e slim      # slim env
py -3.13 -m platformio run -t clean     # clean build artifacts
```

## Host unit tests (gtest via CMake)

```powershell
cd <repo>
& "C:\Users\Alec\AppData\Roaming\Python\Python314\Scripts\cmake.exe" -S test -B build/test
& "C:\Users\Alec\AppData\Roaming\Python\Python314\Scripts\cmake.exe" --build build/test
ctest --test-dir build/test --output-on-failure
```

## Formatting

```powershell
# Formats only git-modified C/C++ files:
./bin/clang-format-fix.ps1 -g    # (or bash bin/clang-format-fix -g in Git Bash)
```

## Pitfalls discovered during setup (already worked around)

1. **Python 3.14 is rejected** by pioarduino's platform scripts — hence the 3.13 side-install.
2. **cp1252 console hang**: `pio run` with piped output can hang forever on a `UnicodeEncodeError`.
   Always set `PYTHONIOENCODING=utf-8` (see above).
3. **Submodule**: `open-x4-sdk/` must be initialized per checkout/worktree or the build fails at
   `Library Manager: Installing symlink://open-x4-sdk/...`.
4. **pip script dirs are not on PATH** — use `py -3.13 -m platformio` / full paths as shown.

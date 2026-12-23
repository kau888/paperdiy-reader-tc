# Traditional Chinese & Japanese Kanji Setup (M5Stack PaperDIY)

This fork adds Traditional Chinese (`繁體中文`) support—including Japanese Kanji/Kana coverage, selectable horizontal/vertical reading flow, and larger vector font sizes—to CrossPoint Reader for the **M5Stack PaperDIY** (ESP32-S3-WROOM-1-N16R8, 16 MB Flash, 8 MB PSRAM, 4.7" 540×960 ED047TC1 16-level grayscale display, microSD slot).

All existing CrossPoint features remain intact.

## What Was Added

1. **Traditional Chinese + Japanese Kanji CJK Support**
   - Expanded `utf8IsCjkBreakable()` in `lib/Utf8/Utf8.h` to cover Bopomofo (`U+3100–U+312F`, `U+31A0–U+31BF`), Vertical Forms (`U+FE10–U+FE19`), and CJK Extensions D–F (`U+2B740–U+2EBEF`), in addition to existing CJK Unified Ideographs (`U+4E00–U+9FFF`), Japanese Hiragana/Katakana, CJK Compatibility Ideographs (`U+F900–U+FAFF`), and Extensions A–C.
   - Added Traditional Chinese, Japanese (`々`, `ー`, `ゝ`, `ゞ`, `〜`), and Unicode vertical presentation form punctuation to `lib/Epub/Epub/CjkBreaks.cpp`.
   - Added Traditional Chinese UI translation (`繁體中文`, `zh-TW`) in `lib/I18n/translations/traditional-chinese.yaml` and regenerated `lib/I18n/` via `scripts/gen_i18n.py`.

2. **Selectable Text Flow (`Settings → Reader → Text Flow`)**
   - **Horizontal (L→R, T→B)** / `橫排（左→右，上→下）` — default standard horizontal layout.
   - **Vertical (T→B, R→L)** / `直排（上→下，右→左）` — traditional vertical column layout:
     - Swaps logical layout viewport dimensions (`layoutWidth = viewportHeight`, `layoutHeight = viewportWidth`) so existing EPUB wrapping, indentation, justification, and kinsoku line-breaking apply cleanly per column.
     - Renders CJK glyphs upright top-to-bottom and advances columns right-to-left via `TextBlock::renderVertical()` and `GfxRenderer::drawTextVertical()`.
     - Maps horizontal punctuation to Unicode Vertical Presentation Forms (`U+FE10–U+FE4F`) when available in the active font; falls back to top-right quadrant placement for `。、，．` and true 90° clockwise rotation (`TextRotation::VerticalCW`) for brackets, dashes, ellipses, and embedded Latin/ASCII.
     - Automatically switches touch/page-turn direction to right-to-left while in Vertical RTL mode.
     - Bumps `SECTION_FILE_VERSION` to `82` and mixes `TextFlow` into `readerRenderSpecSignature()` so switching modes cleanly invalidates and rebuilds cached section files.

3. **Larger Font Sizes**
   - Extended `VECTOR_READER_POINT_SIZES` in `src/ReaderFontSizes.h` from `8–22 pt` to include `24, 26, 28, 32, 36 pt` for comfortable Traditional Chinese reading on the 4.7" 540×960 panel.

## Installing a Traditional Chinese + Japanese Kanji Font on SD Card

PaperDIY has 8 MB Octal PSRAM, so **runtime vector fonts (`.ttf` / `.otf`)** are enabled (`CROSSPOINT_VECTOR_FONTS = 1`) and stream from the microSD card.

1. Download a Pan-CJK / Traditional Chinese font that includes both Traditional Chinese **and** Japanese Kanji/Kana:
   - **Noto Sans CJK TC** / **Noto Serif CJK TC** (recommended — covers Traditional Chinese, Simplified Chinese, Japanese Kanji/Kana, and Unicode Vertical Forms `U+FE10–U+FE4F`).
   - **Source Han Sans TC** / **Source Han Serif TC** (same glyph set as Noto CJK).
   - **Klee One TC** / **GenSenRounded TW** (optional stylistic alternatives).
2. Copy the `.ttf` or `.otf` file to your microSD card under `/fonts/` (e.g., `/fonts/NotoSerifCJKtc-Regular.otf`).
3. On the PaperDIY:
   - Go to **Settings → Reader → Font Family** and pick the SD card font.
   - Go to **Settings → Reader → Font Size** and choose a comfortable size (e.g., `20–32 pt`).
   - (Optional) Go to **Settings → System → Language** and select **繁體中文** (requires selecting the CJK SD font as UI font too).
   - Go to **Settings → Reader → Text Flow** to toggle between **Horizontal (L→R, T→B)** and **Vertical (T→B, R→L)**.

## Building and Flashing

From the repository root (with PlatformIO installed):

```bash
# Build firmware for M5Stack PaperDIY (ESP32-S3 N16R8)
make build

# Flash over USB serial
make flash PORT=/dev/cu.usbmodemXXXX
# (On Windows PowerShell / PlatformIO CLI, use the repo's scripts/build.sh or scripts/pio_core_dir.py wrapper.)
```

If the PaperDIY serial port does not appear, hold the power button for ~10 seconds until the red LED blinks to enter download mode.

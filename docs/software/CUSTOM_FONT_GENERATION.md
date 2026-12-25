# LVGL Custom Font Generation Guide

This guide explains how to generate a custom LVGL font that merges standard English text (e.g., Montserrat) with custom icons (e.g., FontAwesome lock symbols).

## 0. The text fonts (accented letters)

Everything the device writes uses `lv_font_montserrat_14/16/20/32`. LVGL ships
fonts with those names, but they stop at ASCII, so an accented name drew as boxes.
The ones in `src/ui/assets/` replace them: same typeface and icons, plus Latin-1
(every Portuguese letter, `º`, `ª`), dashes, curly quotes and the ellipsis. LVGL's
own copies are switched off in `include/lv_conf.h`, so no screen code had to change.

To rebuild them, for example to add a size or a character:

```sh
node tools/fonts/build_fonts.mjs
```

The script also sets each font's line height so that the accent on a capital fits
inside the line. The converter's own value is taller, because of `Å`.

The rest of this guide is about the `font_montserrat_custom_*` fonts, which add
icons LVGL does not have.

## 1. Prerequisites (Get the Right Files)

To avoid silent conversion errors, you must use clean, desktop-grade font files. 
* **Text Font:** Download a standard `.ttf` like Montserrat from Google Fonts.
* **Symbol Font:** the **Desktop Free** FontAwesome TTF. This repo vendors
  `docs/software/Font Awesome 7 Free-Solid-900.ttf`, which is what the shipped
  icon fonts were built from.
  * *Important:* Extract the `.otf` or `.ttf` file. Do **not** use `.woff` or web-optimized files.
  * *Important:* Rename the symbol font file to something simple without spaces (e.g., `fa-solid.otf`).

## 2. Configure the LVGL Font Converter

1. Go to the [LVGL Online Font Converter](https://lvgl.io/tools/fontconverter).
2. **Name:** Enter a descriptive name (e.g., `font_montserrat_custom_14`).
3. **Size:** Set your desired font size (e.g., `14`).
4. **Bpp (Anti-aliasing):** Set to `1` or `2` for SPI displays to prevent rendering glitches. (Use `4` only if your display driver and memory fully support it).

## 3. Setup Font 1 (Standard Text)

1. Under the **Font 1** section, upload your text font (e.g., `Montserrat-Regular.ttf`).
2. In the **Range** input box, type exactly: `0x20-0x7F`
   *(This ensures all standard letters, numbers, and punctuation are generated).*

*(ASCII is enough here: these fonts are for icons, and anything they lack falls
back to the text fonts above.)*

## 4. Setup Font 2 (Custom Symbols)

1. Click the **Add another font** button.
2. Under the new **Font 2** section, upload your renamed symbol font (e.g., `fa-solid.otf`).
3. In the **Symbols** or **Range** input box, type the Unicode hex codes for the icons you need, separated by commas. 
   *(Example: `0xf023, 0xf09c` for lock and unlock icons).*

## 5. Generate and Verify

1. Click **Generate** and download the resulting `.c` file.
2. **Crucial Verification Step:** Open the `.c` file in a text editor and scroll to the bottom of the `glyph_bitmap[]` array. 
   * You should see comments explicitly listing your symbol uncodes (e.g., `/* U+F023 */`).
   * If the array ends at `/* U+007E "~" */`, the converter failed to extract your symbols. Verify your `.otf` file has no spaces in the name and try again.

## 6. Integration into Project

1. Move the verified `.c` file into your project's `src/` or `ui/assets/` directory.
2. Declare the font and define the symbol macro in your UI header file:

```c
// Declare the generated font
LV_FONT_DECLARE(font_montserrat_custom_14);

// Define the UTF-8 macro for the lock icon (U+F023)
#define LV_SYMBOL_LOCK "\xef\x80\xa3"

// Apply the font to your target LVGL objects:
lv_obj_t * label = lv_label_create(lv_scr_act());
lv_obj_set_style_text_font(label, &font_montserrat_custom_14, 0);
lv_label_set_text(label, LV_SYMBOL_LOCK " Screen Locked");
```
# UI missing glyph fallback

Fusion Pixel 10px remains the primary UI font, byte-for-byte unchanged. Only
missing code points are filled from `moonsprite-ui-fallback-10px.bdf`. This is
the user-approved missing-only fallback (2026-11-26 delegated best solution).
The application does not install a system font or change artwork text fonts.

The original `fixed-6x10-source.bdf` is Misc Fixed 6x10, revision 1.35
(`$ucs-fonts: 6x10.bdf,v 1.35 2006-01-05 20:03:17+00 mgk25 Rel $`), acquired
from the X.Org mirror:

- https://github.com/freedesktop-unofficial-mirror/xorg__font__misc-misc/blob/master/6x10.bdf
- Pinned Git blob: `c03715f69ff951411b3d8480397bd08916644f4e`; acquisition metadata is retained in `native/build/xorg-6x10-api.json`.
- Original SHA256: `99abf27fa2ca5a5171cad3df13aed2d4c55e73698cb141981b3e2268c733f64c`.
- Source COPYRIGHT: `Public domain terminal emulator font. Share and enjoy.`
- Accompanying upstream COPYING is preserved in `LICENSES/fixed-6x10/COPYING`:
  `Public domain font. Share and enjoy.`

This explicit public-domain dedication allows redistribution and modification.
It is independent of the Fusion SIL OFL; the primary font and its license are
retained separately. No font name or icon library is substituted for Fusion.

Regenerate with `python native/scripts/make-ui-font-fallback.py`. The script
pins the original SHA256 and copies all 66 Russian alphabet glyph bitmaps
unchanged. It adjusts BBX y from -2 to -1 so every bitmap occupies native rows
0–9 within the existing ascent 9/descent 1 line, preserving ten-pixel height
and six-pixel advance. This moves source ink upward one pixel without scaling
or resampling. Latin/CJK primary metrics remain unchanged.

U+2047 DOUBLE QUESTION MARK is the only added composition: two copies of the
source U+003F five-pixel ink shape in one ten-pixel cell, with no altered ink.
It is not a missing-glyph marker or a replacement string: the original Unicode
character, text cursor behavior and character count are retained. This derived
asset uses a distinct MoonSprite family name and includes its provenance.

Static coverage is tested against all nine actual legacy locale catalogs.
Native offscreen tests compare every fallback bitmap and three primary glyphs
to the BDF pixels and advances at 1x/2x, retain the existing full-glyph bounds
and opaque/translucent raster equivalence checks, and write mixed-language
specimens. Desktop input, widget layout and multi-monitor DPI remain separate
acceptance work.

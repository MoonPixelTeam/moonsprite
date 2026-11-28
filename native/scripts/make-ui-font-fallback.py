"""Build only approved missing UI glyphs from the public-domain Fixed 6x10."""
from pathlib import Path
import hashlib
import re

root = Path(__file__).resolve().parents[1]
source = root / 'assets/fonts/fixed-6x10-source.bdf'
data = source.read_bytes()
assert hashlib.sha256(data).hexdigest() == '99abf27fa2ca5a5171cad3df13aed2d4c55e73698cb141981b3e2268c733f64c'
glyphs = {int(re.search(r'ENCODING (\d+)', block)[1]): block
          for block in re.findall(r'STARTCHAR .*?ENDCHAR', data.decode('ascii'), re.S)}
# Full Russian alphabet supports translated labels and Russian text input.
codes = [0x401, *range(0x410, 0x450), 0x451, 0x2047]
blocks = []
for code in codes:
    if code == 0x2047:
        # Unicode DOUBLE QUESTION MARK: two unchanged 5-pixel question ink
        # shapes from the source, adjacent in a 10-pixel full-width cell.
        rows = glyphs[ord('?')].split('BITMAP\n')[1].split('\nENDCHAR')[0].splitlines()
        bitmap = '\n'.join(f'{((int(row, 16) >> 3) * 33) << 6:04X}' for row in rows)
        block = f'STARTCHAR uni2047\nENCODING 8263\nSWIDTH 1000 0\nDWIDTH 10 0\nBBX 10 10 0 -1\nBITMAP\n{bitmap}\nENDCHAR'
    else:
        block = glyphs[code].replace('BBX 6 10 0 -2', 'BBX 6 10 0 -1')
    blocks.append(block)
header = '''STARTFONT 2.1
COMMENT Derived from public-domain Misc Fixed 6x10; original glyph bitmaps retained.
COMMENT Metrics shifted upward one pixel to fit Fusion's 9/1 ten-pixel line.
FONT -MoonSprite-UI Missing Glyphs-Medium-R-Normal--10-100-75-75-C-60-ISO10646-1
SIZE 10 75 75
FONTBOUNDINGBOX 10 10 0 -1
STARTPROPERTIES 5
PIXEL_SIZE 10
FONT_ASCENT 9
FONT_DESCENT 1
COPYRIGHT "Public domain terminal emulator font. Share and enjoy."
NOTICE "U+2047 composes two source question marks; see README-ui-fallback.md"
ENDPROPERTIES
'''
result = header + f'CHARS {len(blocks)}\n' + '\n'.join(blocks) + '\nENDFONT\n'
(root / 'assets/fonts/moonsprite-ui-fallback-10px.bdf').write_text(result, encoding='ascii', newline='\n')
print(f'Generated {len(blocks)} fallback glyphs; no primary font changed.')

"""Native GB Tower, Super Game Boy (gbn/sgb_3ds.cpp): two hooks in Gambatte's
gambatte-memory.cpp. Every P1 (0xFF00) write goes to gambatte_sgb_write (the SGB
packets), and a P1 read with both lines high asks gambatte_sgb_idle (the joypad ID
of MLT_REQ). Both null = plain Game Boy. Idempotent.
Usage: python3 patch_gambatte.py <gambatte-libretro dir>
"""
import pathlib
import sys

p = pathlib.Path(sys.argv[1]) / 'libgambatte/src/gambatte-memory.cpp'
s = p.read_text()
if 's2 sgb hook' in s:
    print('already patched')
    sys.exit(0)
EDITS = [
    ('namespace gambatte {',
     '/* s2 sgb hook (Pokemon Stadium 2 3DS, gbn/sgb_3ds.cpp) */\n'
     'extern void (*gambatte_sgb_write)(unsigned char const *io, unsigned data);\n'
     'extern unsigned (*gambatte_sgb_idle)(void);\n\n'
     'namespace gambatte {'),
    ('void Memory::updateInput() {\n\tunsigned state = 0xF;',
     'void Memory::updateInput() {\n\tunsigned state = (ioamhram_[0x100] & 0x30) == 0x30 && gambatte_sgb_idle ? gambatte_sgb_idle() : 0xF;'),
    ('\tcase 0x00:\n\t\tif ((data ^ ioamhram_[0x100]) & 0x30) {',
     '\tcase 0x00:\n\t\tif (gambatte_sgb_write) gambatte_sgb_write(ioamhram_ + 0x100, data);\n'
     '\t\tif ((data ^ ioamhram_[0x100]) & 0x30) {'),
]
for old, new in EDITS:
    assert s.count(old) == 1, f'{p}: {s.count(old)} x {old[:50]!r}'
    s = s.replace(old, new)
p.write_text(s)
print('patched', p.name)

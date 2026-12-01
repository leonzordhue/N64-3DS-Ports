"""Native GB Tower (gbn/gbnative_3ds.cpp): in the tower's frame loop (func_81506D9C,
0x81508490) the tower reads its menu byte and, when it is not 0, skips its GB CPU for the
frame. s2_gbn_tick takes that same path while Gambatte plays the cart (as davzzzd's
prepare_full.py does in his port). Idempotent. Usage: python3 patch_generated.py <generated dir>
"""
import pathlib
import sys

gen = pathlib.Path(sys.argv[1])
OLD = ('    ctx->r12 = MEM_BU(ctx->r12, (int16_t)RELOC_LO16(928, 0X2FC82));\n'
       '    // 0x81508494: bne         $t4, $zero, L_815084FC\n')
NEW = ('    ctx->r12 = MEM_BU(ctx->r12, (int16_t)RELOC_LO16(928, 0X2FC82));\n'
       '    { extern int s2_gbn_tick(uint8_t*, uint32_t); if (s2_gbn_tick(rdram, (uint32_t)ctx->r12)) ctx->r12 = 1; }   /* s2 gbnative */\n'
       '    // 0x81508494: bne         $t4, $zero, L_815084FC\n')
hits = done = 0
for path in sorted(gen.glob('funcs_*.c')):
    text = path.read_text()
    if 's2 gbnative' in text:
        done += 1
        continue
    n = text.count(OLD)
    if n:
        assert n == 1, f'{path}: {n} sites'
        path.write_text(text.replace(OLD, NEW))
        hits += 1
        print('patched', path.name)
assert hits + done == 1, f'expected one site, patched {hits}, already {done}'
print('ok' if hits else 'already patched')

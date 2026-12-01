"""Gera troublemakers.3ds.toml a partir do toml de PC.

- Tira o bloco [patches] (todo ele e widescreen/depuracao do PC; no 3DS o jogo roda 4:3 puro).
- Acrescenta 1 patch: o `lui $t9,0xA450` do Sound_Update (le AI_LEN direto em 0xA4500004) passa a apontar
  para uma pagina livre da RDRAM de 16 MB (AI_PAGE), que o host espelha (mm_3ds.cpp).
Uso: python3 toml_3ds.py <repo_pc> <rom>
"""
import re
import struct
import sys

AI_PAGE_HI = 0x8090  # 0x80900000: acima dos 8 MB do jogo e abaixo do heap do recomp (0x80A00000)
LUI_T9_A450 = 0x3C19A450

repo, rom_path = sys.argv[1], sys.argv[2]
rom = open(rom_path, "rb").read()

# main: ROM 0x1000 -> 0x80000400. Sound_Update em 0x800023F0 (docs/README.md); procura o lui nas 0x200 seguintes.
base_rom, base_vram = 0x1000, 0x80000400
achados = []
for vram in range(0x800023F0 - 0x40, 0x800023F0 + 0x200, 4):  # o lui fica em 0x800023E8 (US 1.1)
    off = vram - base_vram + base_rom
    if struct.unpack(">I", rom[off:off + 4])[0] == LUI_T9_A450:
        achados.append(vram)
assert len(achados) == 1, f"esperava 1 lui $t9,0xA450 no Sound_Update, achei {[hex(a) for a in achados]}"
vram_lui = achados[0]
# o `lw $t1, 4($t9)` que le AI_LEN, logo depois do lui
LW_T1_4_T9 = 0x8F290004
vram_lw = next(v for v in range(vram_lui + 4, vram_lui + 0x40, 4)
               if struct.unpack(">I", rom[v - base_vram + base_rom:v - base_vram + base_rom + 4])[0] == LW_T1_4_T9)

# nome da funcao que contem 0x800023F0 no mapa de simbolos
sym = open(f"{repo}/symbols/troublemakers.us1.toml", encoding="utf-8").read()
func = None
for m in re.finditer(r'name\s*=\s*"([^"]+)"\s*,\s*vram\s*=\s*(0x[0-9A-Fa-f]+)\s*,\s*size\s*=\s*(0x[0-9A-Fa-f]+)', sym):
    v, s = int(m.group(2), 16), int(m.group(3), 16)
    if v <= vram_lui < v + s:
        func = m.group(1)
assert func, "funcao do lui nao achada no symbols toml"

src = open(f"{repo}/troublemakers.us1.toml", encoding="utf-8").read()
# trace_mode: TRACE_ENTRY/TRACE_RETURN (platform/3ds/trace.h) = checagem de preempcao do rt64-3ds, como no Banjo.
assert "trace_mode" not in src, "toml do PC ja tem trace_mode"
import os
# MM_TRACE_LEAVES=1: folhas simples tambem marcadas (so para o perfil do jogo: o tempo delas vai para elas, nao ao chamador)
leaves = "false" if os.environ.get("MM_TRACE_LEAVES") == "1" else "true"
src = src.replace("[input]\n", "[input]\ntrace_mode = true\ntrace_skip_simple_leaves = " + leaves + "\n", 1)
assert "trace_mode = true" in src, "secao [input] nao achada"
i = src.index("\n[patches]")

# Synth do libaudio no DSP do 3DS (rt64-3ds dsp_synth.h, docs/porting-a-game.md "The DSP synthesizer"): cada
# entrada alSyn* chama recomp3ds_synth_hook com o codigo da tabela. O MM nao tem alSynStartVoice (codigo 0).
SYNTH = {"alSynStartVoiceParams": 1, "alSynStopVoice": 2, "alSynSetVol": 3, "alSynSetPitch": 4,
         "alSynSetPan": 5, "alSynSetFXMix": 6, "alAudioFrame": 7}
for nome in SYNTH:
    assert f'name = "{nome}"' in sym, f"{nome} nao esta no symbols toml"
synth_hooks = "".join(
    '    { func = "' + n + '", text = \'{ extern void recomp3ds_synth_hook(uint8_t*, void*, int); '
    'recomp3ds_synth_hook(rdram, ctx, ' + str(c) + '); }\' },\n' for n, c in SYNTH.items())
# Pular a montagem da lista de comandos (o audio task nao roda com o synth no DSP). O alAudioFrame do MM e -O0:
# s em 0x4C(sp), outLen em 0x64(sp), o fim da lista (cmdlEnd) em 0x44(sp). 0x8009EA60 = o `lw outLen` logo
# depois de `paramSamples &= ~0xF` (0x8009EA5C), na entrada do while (outLen > 0). US 1.1; conferido no assembly.
AF_SKIP = 0x8009EA60
off = AF_SKIP - base_vram + base_rom
assert struct.unpack(">I", rom[off:off + 4])[0] == 0x8FAA0064, "lw $t2, 0x64($sp) esperado em 0x8009EA60"
synth_hooks += (
    '    { func = "alAudioFrame", before_vram = 0x%08X, text = \'{ extern int recomp3ds_synth_skip_build(uint8_t*, uint32_t, int32_t, uint32_t); '
    'gpr sp_ = ctx->r29; if (recomp3ds_synth_skip_build(rdram, (uint32_t)MEM_W(0x4C, sp_), (int32_t)MEM_W(0x64, sp_), (uint32_t)MEM_W(0x44, sp_))) '
    '{ MEM_W(0x64, sp_) = 0; MEM_W(0x44, sp_) = MEM_W(0x44, sp_) + 8; } }\' },\n') % AF_SKIP
saida = src[:i] + f"""

# 3DS: sem os patches de widescreen do PC. AI_LEN lido de uma pagina da RDRAM espelhada pelo host.
[patches]
instruction = [
    {{ func = "{func}", vram = 0x{vram_lui:08X}, value = 0x{0x3C190000 | AI_PAGE_HI:08X} }}, # lui $t9,0xA450 -> 0x{AI_PAGE_HI:04X}
]
hook = [
    # AI_LEN calculado na hora da leitura (uma thread espelho no nucleo 0 ficava velha: o jogo gerava audio demais).
    {{ func = "{func}", before_vram = 0x{vram_lw:08X}, text = '{{ extern uint32_t mm_3ds_ai_len(uint8_t*); MEM_W(4, (gpr)(int32_t)0x{AI_PAGE_HI:04X}0000u) = mm_3ds_ai_len(rdram); }}' }},
    # Gfx_DrawBorderRect fica como no N64 (faixas x 0..14 e 302..320): com fix_rect_lr=false elas se juntam ao preto das
    # laterais da tela. Tira-las expunha sujeira que o cenario nao repinta (main_3ds.cpp, 30/11).
{synth_hooks}]
"""
open(f"{repo}/troublemakers.3ds.toml", "w", encoding="utf-8").write(saida)
print(f"ok: {func} lui em 0x{vram_lui:08X}, lw em 0x{vram_lw:08X} -> pagina 0x{AI_PAGE_HI:04X}0000")

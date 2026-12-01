// Mischief Makers, Nintendo 3DS: o que o jogo pede ao host e que no PC vem de src/game/register_overlays.cpp
// do trouble-makers-pc-recomp. [Claude] 30/11/2026.
//
// - Secoes de codigo e overlays (recomp_overlays.inl gerado pelo N64Recomp do 3DS).
// - rmonMain (0x8009A2B8): o boot cria a thread do monitor de depuracao, que o N64Recomp ignora; no hardware ela
//   fica parada para sempre esperando o depurador. Aqui volta na hora.
// - AI_LEN: o Sound_Update le 0xA4500004 direto. O troublemakers.3ds.toml (scripts/toml_3ds.py) troca o
//   `lui $t9,0xA450` por 0x8090 e poe um hook antes do `lw`, que grava em 0x80900004 o valor de mm_3ds_ai_len():
//   os bytes que faltam tocar (quadros estereo x 4), como o host do PC. Calculado na leitura: a versao com thread
//   espelho (v0.1c) ficava velha no nucleo 0 lotado e o jogo gerava audio demais.
#include <cstdint>
#include <cstdio>

#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/sections.h"

#include "recomp_overlays.inl"

#ifdef MM_STATE_TRACE
#include <3ds.h>
extern "C" { extern volatile uint32_t mm_dma_bytes, mm_dma_calls; extern volatile uint64_t mm_dma_ticks; }
#endif

#ifdef MM_AUDIO_DIFF
#include "librecomp/rsp.hpp"
#include "aspmain_hle.h"
extern RspUcodeFunc aspMain;
#endif

namespace recomp3ds {   // rt64-3ds src/platform/recomp3ds_internal.h
    size_t audio_frames_remaining();
    uint32_t audio_rate();
}

// printf do monitor de depuracao (rmon): o N64Recomp nao o traduz; no varejo nao imprime nada.
extern "C" void rmonPrintf_recomp(uint8_t*, recomp_context*) {}

// Mesma regra do PC (trouble-makers src/audio_input/audio_queue.h): desconta ~1 VI de folga e limita a 0x7FFF,
// porque o Sound_Update estreita (alvo - restante + 96) para s16; acima disso a conta da a volta e o pedido
// enorme sobrescreve o heap de audio (a lista do aspMain sai corrompida: "Unhandled jump target 0x12AD").
extern "C" uint32_t mm_3ds_ai_len(uint8_t* rdram) {
#ifdef MM_STATE_TRACE
    // estado do jogo ~1x/s (enderecos: docs/README.md do trouble-makers, secao 9)
    static uint32_t n = 0;
    {   // botoes (func_8005F6D4 avanca o dialogo com (0x800BE530|0x800BE534) & 0x800BE4FC)
        auto hu = [&](uint32_t a) { return (unsigned)*(uint16_t*)(rdram + (((a - 0x80000000u)) ^ 2)); };
        static unsigned last = 0;
        unsigned b = (hu(0x800BE530) << 16) | hu(0x800BE534);
        if (b != last) {
            fprintf(stderr, "[mm-bt] 530 %04X 534 %04X mask4F8 %04X mask4FC %04X\n",
                    hu(0x800BE530), hu(0x800BE534), hu(0x800BE4F8), hu(0x800BE4FC));
            last = b;
        }
    }
    {   // DMA da ROM por segundo (scripts/patch_dma_stats.py)
        static uint64_t t_last = 0;
        const uint64_t now = svcGetSystemTick();
        if (now - t_last >= SYSCLOCK_ARM11) {
            fprintf(stderr, "[mm-dma] %lu KB/s em %lu chamadas, %.1f ms/s\n", (unsigned long)(mm_dma_bytes >> 10),
                    (unsigned long)mm_dma_calls, mm_dma_ticks * 1000.0 / SYSCLOCK_ARM11 / ((now - t_last) / (double)SYSCLOCK_ARM11));
            mm_dma_bytes = 0; mm_dma_calls = 0; mm_dma_ticks = 0; t_last = now;
        }
    }
    if (++n % 120 == 0) {
        auto hu = [&](uint32_t a) { return (unsigned)*(uint16_t*)(rdram + (((a - 0x80000000u)) ^ 2)); };
        fprintf(stderr, "[mm-st] state %u/%u scene %d row %u dlg %u msg %u box %u cine %u paused %u\n",
                hu(0x800BE4F0), hu(0x800BE4F4), (int16_t)hu(0x800BE5D0), hu(0x80178162),
                hu(0x801783F0), hu(0x80178418), hu(0x80178438), hu(0x800D28E8), hu(0x800BE4E8));
    }
#else
    (void)rdram;
#endif
    size_t frames = recomp3ds::audio_frames_remaining();
    const uint32_t backoff = recomp3ds::audio_rate() / 60;
    frames = frames > backoff ? frames - backoff : 0;
    if (frames > 0x7FFF) frames = 0x7FFF;
    return static_cast<uint32_t>(frames) * 4u;
}

namespace mm_3ds {

constexpr int32_t kRmonMainVram = 0x8009A2B8;

void register_overlays() {
    recomp::overlays::overlay_section_table_data_t sections{
        .code_sections = section_table,
        .num_code_sections = ARRLEN(section_table),
        .total_num_sections = num_sections,
    };
    recomp::overlays::overlays_by_index_t overlays{
        .table = overlay_sections_by_index,
        .len = ARRLEN(overlay_sections_by_index),
    };
    recomp::overlays::register_overlays(sections, overlays);
}

namespace {
void rmonMain_host(uint8_t*, recomp_context*) {
    fprintf(stderr, "[mm-3ds] rmon: thread do monitor parada (no-op)\n");
}
}   // namespace

// GameEntry::on_init_callback: o librecomp limpa o mapa de funcoes no init, por isso o rmon entra aqui.
void on_game_init(uint8_t*, recomp_context*) {
    recomp::overlays::add_loaded_function(kRmonMainVram, rmonMain_host);
#ifdef MM_AUDIO_DIFF
    recomp3ds::aspmain_hle_set_reference(aspMain);   // HLE x aspMain recompilado, comando a comando
    recomp3ds::aspmain_hle_set_diff_verbose(20);
#endif
}

}   // namespace mm_3ds

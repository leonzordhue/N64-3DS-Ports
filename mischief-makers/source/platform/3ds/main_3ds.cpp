// Mischief Makers (N64, USA 1.1), Nintendo 3DS entry point. [Claude] 30/11/2026.
// Como o do Turok 2 (t2-3ds) e o do Stadium 2: o GameEntry do trouble-makers-pc-recomp (src/game/main.cpp) num
// GameDesc do rt64-3ds. A ROM fica em sdmc:/3ds/MischiefMakers/mischiefmakers.z64
// (big-endian, US 1.1, sha256 e00ab74c3dee79efaafe8e10f2a6b67784d7327ab588d8ef90ad8945427da627).
#include <cinttypes>
#include <cstdio>
#include <string>

extern "C" {
#include <3ds/types.h>
#include <3ds/services/hid.h>
}

#include "recomp3ds.h"
#include "librecomp/rsp.hpp"
#include "librecomp/game.hpp"
#include "ultramodern/ultra64.h"

extern "C" void recomp_entrypoint(uint8_t* rdram, recomp_context* ctx);
extern RspUcodeFunc aspMain;   // rsp/aspMain_rsp.cpp (RSPRecomp, aspMain.us1.rsp.toml)

namespace mm_3ds {
    void register_overlays();
    void on_game_init(uint8_t* rdram, recomp_context* ctx);
}

namespace {

using namespace recomp3ds;

// Mischief Makers no N64: D-pad/stick = andar, A = pular, B = agarrar/sacudir/jogar, C = correr (dash),
// L/R = passar dialogo. No 3DS: Circle Pad e D-pad andam; A/B iguais; X/Y e C-Stick = C; L/R iguais;
// ZL/ZR = Z; START = START. SELECT abre o menu do rt64-3ds.
// Mapa por funcao (como no Stadium 2), pedido do Paulo 30/11: A/B com o mesmo nome (o jogo escreve "A"/"B" na tela);
// o N64 tem 4 botoes C e o 3DS nao: X/Y sao C (qualquer C da o boost) e o C-Stick do New 3DS da os 4 C;
// L/R do N64 passam os dialogos (bits 0x20/0x10, conferido em 0x800BE530): L = L, R = R; Z vai no ZL/ZR.
// Circle Pad = direcional analogico (runtime) e D-pad = D-pad do N64.
const ButtonMap kButtons[] = {
    { KEY_A, N64_A }, { KEY_B, N64_B }, { KEY_START, N64_START },
    { KEY_L, N64_L }, { KEY_R, N64_R }, { KEY_ZL | KEY_ZR, N64_Z },
    { KEY_X, N64_CRIGHT }, { KEY_Y, N64_CLEFT },
    { KEY_CSTICK_UP, N64_CUP }, { KEY_CSTICK_DOWN, N64_CDOWN },
    { KEY_CSTICK_LEFT, N64_CLEFT }, { KEY_CSTICK_RIGHT, N64_CRIGHT },
    { KEY_DUP, N64_DUP }, { KEY_DDOWN, N64_DDOWN }, { KEY_DLEFT, N64_DLEFT }, { KEY_DRIGHT, N64_DRIGHT },
};

RspUcodeFunc* get_rsp_microcode(const OSTask* task) {
    switch (task->t.type) {
        case M_AUDTASK:
            return aspMain;
        default:
            fprintf(stderr, "Unknown RSP task: %" PRIu32 "\n", task->t.type);
            return nullptr;
    }
}

}   // namespace

int main(int argc, char** argv) {
    setvbuf(stderr, NULL, _IONBF, 0);
    (void)argc; (void)argv;

    recomp3ds::GameDesc desc{};
    desc.game_id = u8"mischiefmakers";
    desc.sd_dir = "MischiefMakers";
    desc.rom_hint = "Mischief Makers (USA 1.1 / Rev 1) .z64, sha256 e00ab74c...a627";
    desc.mods_folder = false;
    recomp::Version::from_string("0.1.0-dev", desc.project_version);
    desc.entry = recomp::GameEntry{
        .rom_hash = 0xECB515AE2C898E4FULL,   // XXH3-64 da ROM (trouble-makers src/game/main.cpp)
        .internal_name = "MISCHIEF MAKERS",
        .display_name = "Mischief Makers",
        .game_id = u8"mischiefmakers",
        .mod_game_id = "mischiefmakers",
        .save_type = recomp::SaveType::Eep4k,   // docs/README.md do recomp
        .thumbnail_bytes = {},
        .is_enabled = false,
        .decompression_routine = nullptr,
        .has_compressed_code = false,
        .entrypoint_address = (gpr)(int32_t)0x80000400,
        .entrypoint = recomp_entrypoint,
        .on_init_callback = mm_3ds::on_game_init,
    };
    desc.rsp.get_rsp_microcode = get_rsp_microcode;
    desc.register_overlays = mm_3ds::register_overlays;
    // 8 MB de ROM: cabe na memoria nos dois consoles.
    desc.rom_new3ds = recomp3ds::GameDesc::RomPlace::Memory;
    desc.rom_old3ds = recomp3ds::GameDesc::RomPlace::Memory;
    desc.controller_pak = ultramodern::input::Pak::None;

    desc.render.game_name = "Mischief Makers";
    desc.render.gbi = rt64_3ds::Gbi::F3D;     // gspFast3D original (scripts/patch_rt64_f3d.py)
    desc.render.vi_width = 320;
    desc.render.vi_height = 240;
    desc.render.rules = nullptr;
    desc.render.rule_count = 0;
    desc.render.unclassified_persp = rt64_3ds::StereoClass::World;
    desc.render.unclassified_ortho = rt64_3ds::StereoClass::World;
    // 4:3 puro: sem esticar os retangulos de tela cheia para a tela larga. Esticados, o fundo passava dos 320 px
    // e as faixas pretas do jogo (x 0..14 e 302..320, que na TV o overscan escondia) viravam linhas no meio da
    // imagem; tiradas, sobrava sujeira que o cenario nao repinta (pedido do Paulo, 30/11). Assim as faixas se
    // juntam ao preto das laterais da tela.
    desc.render.fix_rect_lr = false;
    desc.render.keep_4x3 = true;              // corta o que passa dos 320 px, como o N64 (scripts/patch_rt64_4x3.py)
    desc.render.crop_top_rows = 4;            // rascunho de paleta no topo do frame (scripts/patch_rt64_copy_crop.py)
    desc.render.early_drawn = true;
    // aspMain do SDK 2.0 = libaudio ABI 1: o interpretador aspmain_hle.cpp do rt64-3ds (Goemon) roda no ARM11
    // bem mais rapido que o RSPRecomp escalar. MM_AUDIO_DIFF compara os dois comando a comando.
    desc.audio_hle = true;
    desc.audio_hle_family = recomp3ds::AudioHle::Aspmain;
    // Vozes do libaudio no DSP do 3DS (dsp_synth.h): hooks alSyn*/alAudioFrame no troublemakers.3ds.toml
    // (scripts/toml_3ds.py), layout padrao do libaudio (paramSamples 0x1C, curSamples 0x20, conferido no alAudioFrame).
    // O audio task e a lista de comandos deixam de rodar; settings.ini audio_engine=0 volta ao HLE acima.
    desc.synth = recomp3ds::SynthFlavor::Libaudio;
    desc.requeue_sp = false;                  // SP com perda, como no N64: senao congela no 3o quadro
    desc.gfx_sp_complete = false;             // a fila de SP e do audio; o SP da grafica corrompia a lista do aspMain
    desc.button_map = kButtons;
    desc.button_map_count = sizeof(kButtons) / sizeof(kButtons[0]);
    return recomp3ds::run(desc);
}

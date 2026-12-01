// Pokemon Stadium 2 (3DS) - native GB Tower: the Transfer Pak cart is played in
// Gambatte (libretro/gambatte-libretro 77f2567, GPLv2) instead of the tower's own
// Game Boy emulator (its MIPS CPU recompiled + the GB microcode on the scalar RSP),
// which does not reach 60 fps on the 3DS and cut the sound.
//
// Same split as davzzzd's Stadium2-n3ds (port/full/ps2_gbnative.cpp, GPL): the
// tower keeps running (its frame, bars, clock, the C-Up menu) with its GB CPU
// paused, and the Game Boy picture is written where the tower's microcode puts it
// (160x144 at (62,48) of its 320x240 RGBA5551 framebuffer), which rt64-3ds shows by
// the VI blit (present_vi_framebuffer). Offsets in the tower's module (its section
// 276 is our 928; same US ROM): state pointer +0x2EA30, menu byte +0x2FC82, speed
// +0x2FC5A; in the state, the GB page table at +0x5538.
//
// Entry: s2_gbn_tick, called by the tower's frame loop (func_81506D9C at 0x81508490,
// gbn/patch_generated.py) on the game thread, once per tower frame.
#include <3ds.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <new>

#include "gambatte.h"
#include "tpak_3ds.h"
#include "sgb_3ds.h"

extern "C" int32_t* section_addresses;   // librecomp: runtime base of each section (RELOC_HI16/LO16)
extern "C" void s2_gb_task_mark();       // main_3ds.cpp: "the GB Tower ran now" (key map, VI blit rule)
extern "C" uint32_t s2_vi_origin();      // main_3ds.cpp: VI_ORIGIN (physical), the framebuffer on screen

// Gambatte's libretro side wants these two.
extern "C" void gambatte_log(int, const char*, ...) {}
void cartridge_set_rumble(unsigned) {}

namespace recomp3ds { u32 input_raw_held(); u32 autotest_keys(); }

namespace {

constexpr int kSection = 928;            // the tower's module (frag 0x5, link 0x81500000)
constexpr uint32_t kStatePtr = 0x2EA30, kMenu = 0x2FC82, kSpeed = 0x2FC5A, kPages = 0x5538;
constexpr uint32_t kSramMax = 0x8000;
constexpr int kGbX = 62, kGbY = 48;
constexpr int kAudioCh = 23;             // rt64-3ds plays the game on channel 0
constexpr unsigned kAudioRate = 32768;   // Gambatte's 2 MiHz / 64
// 4096 stereo samples (125 ms) a buffer: one tower frame at ~30 Hz brings ~1100.
constexpr int kWaveBufs = 6, kWaveSamples = 4096;

// RDRAM: words host-native, bytes at a ^ 3, halves at a ^ 2 (MEM_B/MEM_H).
inline uint8_t rb(const uint8_t* m, uint32_t a) { return m[(a & 0x7FFFFFu) ^ 3u]; }
inline void wb(uint8_t* m, uint32_t a, uint8_t v) { m[(a & 0x7FFFFFu) ^ 3u] = v; }
inline uint32_t rd(const uint8_t* m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & 0x7FFFFCu), 4); return v; }
inline void wh(uint8_t* m, uint32_t a, uint16_t v) { std::memcpy(m + ((a & 0x7FFFFEu) ^ 2u), &v, 2); }

struct Input : gambatte::InputGetter { unsigned now = 0; unsigned operator()() override { return now; } };
enum { GB_A = 1, GB_B = 2, GB_SELECT = 4, GB_START = 8, GB_RIGHT = 16, GB_LEFT = 32, GB_UP = 64, GB_DOWN = 128 };

gambatte::GB* g_gb = nullptr;            // one instance for the session (load resets it)
bool g_active = false;                   // a cart is being played in Gambatte
int g_port = -1;
uint32_t g_guest_sram = 0, g_sram_bytes = 0;
Input g_input;
gambatte::video_pixel_t g_video[160 * 144];
gambatte::uint_least32_t g_chunk[35112 + 2064];
uint64_t g_last_tick = 0;
unsigned g_seen = 0;                     // tower frames since this visit started (start delay)
unsigned g_tries = 0;
uint8_t g_menu_prev = 0;
uint8_t g_pushed[kSramMax];              // the save last given to the Pak and to the tower
unsigned g_save_check = 0;
int64_t g_rtc_pushed = INT64_MIN;        // the clock last given to the Pak
// Player options (davzzzd's port has the same): X colour filter for Game Boy carts
// (0 as the tower, 1 green DMG, 2 the GBC's own colours for the title, 3 GB Pocket),
// Y the picture enlarged on the whole screen, C-Stick Right 2x speed. X/Y kept in
// gbtower.cfg.
unsigned g_filter = 0; bool g_big = false, g_turbo = false, g_opts_loaded = false; u32 g_keys_prev = 0;
uint16_t g_lut[3][4];                    // Game Boy layer (BG, OBJ0, OBJ1) x shade -> RGB565 for the filter
char g_title[17] = {};
// With an SGB border: the whole 320x240 frame (border at (14,8), as the tower puts it).
uint16_t g_full[320 * 240];
unsigned g_border_drawn = 0;
volatile bool g_show_full = false;
uint32_t g_origin[2] = {};               // the tower's two framebuffers (it alternates)
uint64_t g_pace_prev = 0;                // Game Boy pacing: last tick, and clock owed to the GB
uint64_t g_pace_owed = 0;
// stats, logged every 5 s: tower ticks, GB frames, audio buffers queued / dropped / found empty
unsigned g_st_ticks = 0, g_st_frames = 0, g_st_bufs = 0, g_st_drop = 0, g_st_under = 0; uint64_t g_st_t0 = 0;

// ---- audio: stereo PCM16 at 32768 Hz on its own NDSP channel ----
ndspWaveBuf g_wave[kWaveBufs];
int16_t* g_wave_mem = nullptr;
bool g_audio_ok = false;
int16_t g_pending[kWaveSamples * 2];
unsigned g_pending_n = 0;
int32_t g_acc_l = 0, g_acc_r = 0; unsigned g_acc_n = 0, g_avg = 64;

void audio_open() {
    if (g_audio_ok) return;
    if (!g_wave_mem) g_wave_mem = static_cast<int16_t*>(linearAlloc(kWaveBufs * kWaveSamples * 4));
    if (!g_wave_mem) return;
    ndspChnReset(kAudioCh);
    ndspChnSetInterp(kAudioCh, NDSP_INTERP_LINEAR);
    ndspChnSetRate(kAudioCh, (float)kAudioRate);
    ndspChnSetFormat(kAudioCh, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = { 1.0f, 1.0f };
    ndspChnSetMix(kAudioCh, mix);
    std::memset(g_wave, 0, sizeof g_wave);
    for (int i = 0; i < kWaveBufs; i++) {
        g_wave[i].data_pcm16 = g_wave_mem + i * kWaveSamples * 2;
        g_wave[i].status = NDSP_WBUF_DONE;
    }
    g_pending_n = 0; g_acc_l = g_acc_r = 0; g_acc_n = 0;
    g_audio_ok = true;
}
void audio_close() {
    if (!g_audio_ok) return;
    ndspChnWaveBufClear(kAudioCh);
    g_audio_ok = false;
}
void audio_submit() {
    // Chunks of >= 1024 samples (31 ms): one per GB frame (548) left the queue
    // too short to ride out a slow tower frame (an empty queue clicks).
    if (!g_audio_ok || g_pending_n < 1024) return;
    int queued = 0, free_i = -1;
    for (int i = 0; i < kWaveBufs; i++) {
        if (g_wave[i].status == NDSP_WBUF_QUEUED || g_wave[i].status == NDSP_WBUF_PLAYING) queued++;
        else if (free_i < 0) free_i = i;
    }
    // The tower loop runs at the VI's 60 Hz and the Game Boy at 59.73: a little more
    // sound comes than plays. Past ~4 buffers queued the newest chunk is dropped.
    if (queued == 0) g_st_under++;
    if (free_i < 0 || queued >= 5) { g_pending_n = 0; g_st_drop++; return; }
    g_st_bufs++;
    ndspWaveBuf& w = g_wave[free_i];
    std::memcpy(w.data_pcm16, g_pending, g_pending_n * 4);
    DSP_FlushDataCache(w.data_pcm16, g_pending_n * 4);
    w.nsamples = g_pending_n;
    ndspChnWaveBufAdd(kAudioCh, &w);
    g_pending_n = 0;
}
// Gambatte gives 35112 stereo samples a frame at 2 MiHz; the mean of g_avg of
// them is one output sample (64 at normal speed: 32768 Hz; more when the tower
// runs faster, so the sound speeds up with it, as in davzzzd's port).
void audio_push(unsigned samples) {
    for (unsigned i = 0; i < samples; i++) {
        g_acc_l += (int16_t)(g_chunk[i] & 0xFFFFu); g_acc_r += (int16_t)(g_chunk[i] >> 16);
        if (++g_acc_n < g_avg) continue;
        if (g_pending_n < (unsigned)kWaveSamples) {
            g_pending[g_pending_n * 2] = (int16_t)(g_acc_l / (int)g_avg);
            g_pending[g_pending_n * 2 + 1] = (int16_t)(g_acc_r / (int)g_avg);
            g_pending_n++;
        }
        g_acc_l = g_acc_r = 0; g_acc_n = 0;
    }
}

// ---- the tower's state in RDRAM ----
uint32_t tower_base() { return section_addresses ? (uint32_t)section_addresses[kSection] : 0u; }
uint32_t tower_state(const uint8_t* m) {
    const uint32_t base = tower_base();
    if (base < 0x80000000u || base >= 0x80800000u) return 0;
    const uint32_t st = rd(m, base + kStatePtr);
    return st >= 0x80000000u && st < 0x80800000u - 0x6000u ? st : 0;
}

// The tower's copy of the cart RAM: page 0xA000 of its table points at the active
// bank; the whole buffer starts some banks before and matches the cart's except
// bank 0 (Gold/Silver use it as work RAM). The start whose banks 1-3 match 99 %
// wins; with the MBC3 clock mapped at 0xA000, a varied word of bank 1-3 is looked
// up in all RDRAM (davzzzd, find_guest_sram).
bool sram_at(const uint8_t* m, uint32_t a, const uint8_t* cart, uint32_t bytes) {
    if (a < 0x80000000u || a - 0x80000000u > 0x800000u - bytes) return false;
    const uint32_t from = bytes > 0x2000u ? 0x2000u : 0u;
    uint32_t same = 0;
    for (uint32_t i = from; i < bytes; i++) same += rb(m, a + i) == cart[i];
    return same >= (bytes - from) / 100u * 99u;
}
uint32_t find_guest_sram(const uint8_t* m, uint32_t state, const uint8_t* cart, uint32_t bytes) {
    const uint32_t bank_start = rd(m, state + kPages + (0xA000u >> 10)) + 0xA000u;
    for (uint32_t bank = 0; bank * 0x2000u < bytes; bank++)
        if (sram_at(m, bank_start - bank * 0x2000u, cart, bytes)) return bank_start - bank * 0x2000u;
    for (uint32_t off = 0x2000u; off + 4u <= bytes; off += 0x400u) {
        if (cart[off] == cart[off + 1] && cart[off] == cart[off + 2] && cart[off] == cart[off + 3]) continue;
        const uint32_t word = (uint32_t)cart[off] << 24 | (uint32_t)cart[off + 1] << 16 | (uint32_t)cart[off + 2] << 8 | cart[off + 3];
        for (uint32_t a = 0x80000000u + off; a + 4u <= 0x80800000u; a += 4u)
            if (rd(m, a) == word && sram_at(m, a - off, cart, bytes)) return a - off;
        break;
    }
    return 0;
}

// ---- options ----
constexpr const char* kOptsPath = "sdmc:/3ds/PokemonStadium2/gbtower.cfg";
void opts_load() {
    g_opts_loaded = true;
    if (FILE* f = std::fopen(kOptsPath, "r")) {
        unsigned fl = 0, big = 0;
        if (std::fscanf(f, "filter=%u big=%u", &fl, &big) == 2) { g_filter = fl & 3; g_big = big != 0; }
        std::fclose(f);
    }
}
void opts_save() {
    if (FILE* f = std::fopen(kOptsPath, "w")) { std::fprintf(f, "filter=%u big=%u\n", g_filter, (unsigned)g_big); std::fclose(f); }
}

// Gambatte paints the 4 DMG shades as greys (in green and blue) and the layer
// (0 BG, 1 OBJ0, 2 OBJ1) in red; paint() turns that into the filter's colours.
void set_dmg_codes() {
    static const unsigned grey[4] = { 0xFF, 0xAA, 0x55, 0x00 };
    for (unsigned p = 0; p < 3; p++)
        for (unsigned c = 0; c < 4; c++) g_gb->setDmgPaletteColor(p, c, (p * 8u) << 16 | grey[c] << 8 | grey[c]);
}
inline uint16_t rgb565(unsigned rgb) { return (uint16_t)(((rgb >> 19) & 31) << 11 | ((rgb >> 10) & 63) << 5 | ((rgb >> 3) & 31)); }
void build_lut() {
    static const unsigned grey[4] = { 0xFFFFFF, 0xAAAAAA, 0x555555, 0x000000 };
    static const unsigned green[4] = { 0x9BBC0F, 0x8BAC0F, 0x306230, 0x0F380F };
    static const unsigned pocket[4] = { 0xE0DBCD, 0xA89F94, 0x706B66, 0x2B2B26 };
    // The GBC boot ROM's colours for the Game Boy Pokemon titles (gambatte-libretro
    // gbcpalettes.h p110/p10B/p11C: BG, OBJ0, OBJ1).
    struct TitlePal { const char* title; unsigned c[12]; };
    static const TitlePal gbc[] = {
        { "POKEMON RED",   { 0xFFFFFF, 0xFF8484, 0x943A3A, 0, 0xFFFFFF, 0x7BFF31, 0x008400, 0, 0xFFFFFF, 0xFF8484, 0x943A3A, 0 } },
        { "POKEMON BLUE",  { 0xFFFFFF, 0x63A5FF, 0x0000FF, 0, 0xFFFFFF, 0xFF8484, 0x943A3A, 0, 0xFFFFFF, 0x63A5FF, 0x0000FF, 0 } },
        { "POKEMON GREEN", { 0xFFFFFF, 0x7BFF31, 0x0063C5, 0, 0xFFFFFF, 0xFF8484, 0x943A3A, 0, 0xFFFFFF, 0x7BFF31, 0x0063C5, 0 } },
    };
    const unsigned* t = nullptr;
    if (g_filter == 2) for (const auto& e : gbc) if (std::strcmp(e.title, g_title) == 0) t = e.c;
    for (unsigned l = 0; l < 3; l++)
        for (unsigned s = 0; s < 4; s++) {
            const unsigned c = t ? t[l * 4 + s] : g_filter == 1 ? green[s] : g_filter == 3 ? pocket[s] : grey[s];
            g_lut[l][s] = rgb565(c);
        }
}
// The Game Boy picture in its final colours, 160x144 into out.
void paint(uint16_t* out, int pitch) {
    if (g_gb->isCgb()) { for (int y = 0; y < 144; y++) std::memcpy(out + y * pitch, &g_video[y * 160], 320); return; }
    if (g_filter == 0 && sgb::on()) { sgb::colorize(reinterpret_cast<const uint16_t*>(g_video), out, pitch); return; }
    for (int y = 0; y < 144; y++)
        for (int x = 0; x < 160; x++) {
            const uint16_t p = (uint16_t)g_video[y * 160 + x];
            unsigned layer = (p >> 11) & 31; if (layer > 2) layer = 0;
            const unsigned shade = (63 - ((p >> 5) & 63) + 10) / 21;
            out[y * pitch + x] = g_lut[layer][shade & 3];
        }
}

// Optional GBC boot ROM (sdmc:/3ds/PokemonStadium2/gb/gbc_bios.bin, 2304 bytes): the
// Game Boy Color logo before a GBC cart, as on the console.
bool bios_getter(void*, bool isgbc, uint8_t* data, uint32_t size) {
    static uint8_t bios[0x900]; static int state = 0;   // 0 not read, 1 ok, -1 missing
    if (!isgbc) return false;
    if (state == 0) {
        state = -1;
        if (FILE* f = std::fopen("sdmc:/3ds/PokemonStadium2/gb/gbc_bios.bin", "rb")) {
            if (std::fread(bios, 1, sizeof bios, f) == sizeof bios) state = 1;
            std::fclose(f);
        }
    }
    if (state != 1 || size < sizeof bios) return false;
    std::memcpy(data, bios, sizeof bios);
    return true;
}

// ---- start: the cart the tower is emulating, matched by its header ----
struct StartCtx { const uint8_t* m; uint32_t state; bool matched; bool ok; };
void start_with(void* user, const uint8_t* rom, size_t rom_size, const uint8_t* ram, size_t ram_size, int64_t rtc_base, bool has_rtc) {
    StartCtx& s = *static_cast<StartCtx*>(user);
    if (rom_size < 0x150 || ram_size > kSramMax) return;
    // While the boot ROM runs, page 0 is the boot ROM: the header (0x134) is read
    // through page 1, always bank 0 of the cart.
    const uint32_t page0 = rd(s.m, s.state + kPages + 4);
    for (unsigned k = 0x134; k < 0x150; k++) if (rb(s.m, page0 + k) != rom[k]) return;
    s.matched = true;
    const uint32_t sram = find_guest_sram(s.m, s.state, ram, (uint32_t)ram_size);
    if (!sram) return;
    if (!g_gb) g_gb = new (std::nothrow) gambatte::GB;
    if (!g_gb) return;
    g_gb->setInputGetter(&g_input);
    g_gb->setBootloaderGetter(bios_getter);
    if (!g_opts_loaded) opts_load();
    std::memcpy(g_title, rom + 0x134, 16); g_title[16] = 0;
    for (int i = 15; i >= 0 && (g_title[i] == 0 || (uint8_t)g_title[i] >= 0x80); i--) g_title[i] = 0;
    // A GBC cart with SGB support (Yellow): the tower shows its SGB border. It is
    // sent in the first ~120 frames when the console is an SGB, so the cart runs
    // first as an SGB, unseen, until the border came (davzzzd's port does the same).
    sgb::reset(false);
    const bool gbc_sgb = rom[0x146] == 0x03 && rom[0x14B] == 0x33 && (rom[0x143] & 0x80);
    if (gbc_sgb && g_gb->load(rom, (unsigned)rom_size, gambatte::GB::FORCE_DMG) == 0) {
        sgb::reset(true);
        g_input.now = 0;
        for (unsigned f = 0; f < 300 && !sgb::border_version(); f++)
            for (;;) {
                unsigned samples = 35112;
                if (g_gb->runFor(g_video, 160, g_chunk, sizeof g_chunk / sizeof g_chunk[0], samples) >= 0) {
                    sgb::frame(static_cast<const uint8_t*>(g_gb->vram_ptr())); break;
                }
            }
        sgb::keep_border();
        fprintf(stderr, "[S2] gbn: SGB border for the GBC cart: %s\n", sgb::border_version() ? "yes" : "no");
    }
    // Like the tower: GBC carts (Yellow, Gold, Silver, Crystal) in colour, the others as a Game Boy.
    // Like the tower: an SGB cart (0x146 = 3, licensee 0x33) that is not for the GBC
    // (Red, Blue) plays as a Super Game Boy, with its palettes and its border. As a real
    // DMG: Gambatte is GBC hardware, and with its boot A = 0x11 Red takes it for a GBC
    // and skips the SGB (pokered home/start.asm, wOnCGB).
    const bool is_sgb = rom[0x146] == 0x03 && rom[0x14B] == 0x33 && !(rom[0x143] & 0x80);
    if (g_gb->load(rom, (unsigned)rom_size, is_sgb ? gambatte::GB::FORCE_DMG : 0) != 0 || g_gb->savedata_size() != ram_size) {
        fprintf(stderr, "[S2] gbn: Gambatte did not load the cart (save %u vs %u)\n", g_gb->savedata_size(), (unsigned)ram_size);
        return;
    }
    g_gb->setColorCorrection(false);   // the tower shows the GBC colours as they are
    if (is_sgb) sgb::reset(true);
    if (!g_gb->isCgb()) { set_dmg_codes(); build_lut(); }   // the shades as codes: paint() colours them
    g_border_drawn = 0;
    std::memcpy(g_gb->savedata_ptr(), ram, ram_size);
    std::memcpy(g_pushed, ram, ram_size);
    g_rtc_pushed = has_rtc ? rtc_base : INT64_MIN;
    if (has_rtc && g_gb->rtcdata_size() == 8) { const uint64_t b = (uint64_t)rtc_base; std::memcpy(g_gb->rtcdata_ptr(), &b, 8); }
    g_guest_sram = sram; g_sram_bytes = (uint32_t)ram_size;
    s.ok = true;
}
bool try_start(uint8_t* m) {
    const uint32_t state = tower_state(m);
    if (!state) return false;
    // A big block first: Gambatte takes ~2-4 MiB; without room the tower's own
    // emulator stays (abort-free: no exceptions here).
    if (!g_gb) { void* p = std::malloc(6u << 20); if (!p) return false; std::free(p); }
    for (int port = 0; port < tpak::port_count; port++) {
        StartCtx s{ m, state, false, false };
        tpak::with_cart(port, start_with, &s);
        if (s.ok) {
            g_port = port; g_active = true; g_menu_prev = 0; g_save_check = 0; g_pace_prev = 0; g_pace_owed = 0;
            g_origin[0] = g_origin[1] = 0;
            audio_open();
            fprintf(stderr, "[S2] gbn: Pak %d in Gambatte (%s, save %u bytes at %08lX)\n", port + 1,
                    g_gb->isCgb() ? "CGB" : sgb::on() ? "Super Game Boy" : "DMG", (unsigned)g_sram_bytes, (unsigned long)g_guest_sram);
            return true;
        }
        if (s.matched) return false;   // the cart, but its RAM not in the tower yet: next frame
    }
    return false;
}

// The save goes to the Pak (tpak flushes it to the SD once quiet) and to the
// tower's copy, which the tower writes to the Pak itself when it closes.
void push_save(uint8_t* m) {
    const uint8_t* sav = static_cast<const uint8_t*>(g_gb->savedata_ptr());
    // The clock as Gambatte runs it (rtc.h: unix time at counter 0, as the Pak's).
    int64_t rtc = INT64_MIN;
    if (g_gb->rtcdata_size() == 8) { uint64_t b; std::memcpy(&b, g_gb->rtcdata_ptr(), 8); rtc = (int64_t)b; }
    const bool rtc_moved = rtc != g_rtc_pushed;
    if (std::memcmp(sav, g_pushed, g_sram_bytes) == 0 && !rtc_moved) return;
    if (rtc_moved && g_rtc_pushed != INT64_MIN)
        fprintf(stderr, "[S2] gbn: clock to the Pak (moved %lld s)\n", (long long)(rtc - g_rtc_pushed));
    g_rtc_pushed = rtc;
    unsigned diff = 0;
    for (uint32_t i = 0x2000; i < g_sram_bytes; i++) diff += sav[i] != g_pushed[i];   // bank 0 is work RAM
    if (diff) fprintf(stderr, "[S2] gbn: save to the Pak (%u bytes of banks 1-3 changed)\n", diff);
    std::memcpy(g_pushed, sav, g_sram_bytes);
    for (uint32_t i = 0; i < g_sram_bytes; i++) wb(m, g_guest_sram + i, sav[i]);
    tpak::put_ram(g_port, sav, g_sram_bytes, rtc);
}

// The last complete Gambatte frame, read by the renderer thread at the VI blit.
// shortcut: no lock, a frame torn by one tick is not visible; add one if it shows.
uint16_t g_shown[160 * 144];
volatile bool g_show = false;

// rt64-3ds input (input_hid.cpp): the main thread's locked scan plus the test
// script's keys. hidKeysHeld from this (game) thread races that scan.

unsigned buttons() {
    const u32 k = recomp3ds::input_raw_held() | recomp3ds::autotest_keys();
    unsigned b = 0;
    if (k & KEY_A) b |= GB_A;
    if (k & KEY_B) b |= GB_B;
    if (k & KEY_SELECT) b |= GB_SELECT;
    if (k & KEY_START) b |= GB_START;
    if (k & (KEY_DRIGHT | KEY_CPAD_RIGHT)) b |= GB_RIGHT;
    if (k & (KEY_DLEFT | KEY_CPAD_LEFT)) b |= GB_LEFT;
    if (k & (KEY_DUP | KEY_CPAD_UP)) b |= GB_UP;
    if (k & (KEY_DDOWN | KEY_CPAD_DOWN)) b |= GB_DOWN;
    return b;
}

// The tower's bars under its screen (davzzzd, ps2_gbn_frame_watch): while it loads
// the cart, "Loading..." at rows 193-208 (x 78-206); then "to Menu" at rows 209-223
// (x 96-189). Gambatte starts once both changed and nothing else in the band did,
// so the frame keeps the tower's own "to Menu" hint instead of a stuck "Loading...".
constexpr unsigned kBandX0 = 70, kBandX1 = 230, kBandY0 = 193, kBandY1 = 224, kBandW = kBandX1 - kBandX0,
                   kLoadX0 = 78, kLoadX1 = 207, kLoadY1 = 209, kMenuX0 = 96, kMenuX1 = 190, kMenuY0 = 209;
uint16_t g_band[(kBandY1 - kBandY0) * kBandW];
bool g_band_saved = false;
uint32_t g_top_sum = 0;
inline uint16_t rh(const uint8_t* m, uint32_t a) { uint16_t v; std::memcpy(&v, m + ((a & 0x7FFFFEu) ^ 2u), 2); return v; }
inline uint32_t px(uint32_t fb, unsigned x, unsigned y) { return fb + (y * 320u + x) * 2u; }
uint32_t top_of(const uint8_t* m, uint32_t fb) {
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < 320 * 40; i++) h = (h ^ rh(m, fb + i * 2u)) * 16777619u;
    return h;
}
void save_band(const uint8_t* m, uint32_t fb) {
    for (unsigned y = kBandY0; y < kBandY1; y++)
        for (unsigned x = kBandX0; x < kBandX1; x++) g_band[(y - kBandY0) * kBandW + x - kBandX0] = rh(m, px(fb, x, y));
    g_top_sum = top_of(m, fb);
    g_band_saved = true;
}
unsigned changed(const uint8_t* m, uint32_t fb, unsigned x0, unsigned x1, unsigned y0, unsigned y1) {
    unsigned n = 0;
    for (unsigned y = y0; y < y1; y++)
        for (unsigned x = x0; x < x1; x++) n += rh(m, px(fb, x, y)) != g_band[(y - kBandY0) * kBandW + x - kBandX0];
    return n;
}
bool bar_flipped(const uint8_t* m, uint32_t fb) {
    if (!g_band_saved) { save_band(m, fb); return false; }
    if (top_of(m, fb) != g_top_sum) { save_band(m, fb); return false; }   // another screen or still fading
    const unsigned load = changed(m, fb, kLoadX0, kLoadX1, kBandY0, kLoadY1);
    const unsigned menu = changed(m, fb, kMenuX0, kMenuX1, kMenuY0, kBandY1);
    const unsigned outside = changed(m, fb, kBandX0, kLoadX0, kBandY0, kBandY1) + changed(m, fb, kLoadX1, kBandX1, kBandY0, kBandY1) +
                             changed(m, fb, kLoadX0, kMenuX0, kMenuY0, kBandY1) + changed(m, fb, kMenuX1, kLoadX1, kMenuY0, kBandY1);
    if (!outside && load > (kLoadX1 - kLoadX0) * (kLoadY1 - kBandY0) / 4 && menu > (kMenuX1 - kMenuX0) * (kBandY1 - kMenuY0) / 4) return true;
    if (!menu) save_band(m, fb);
    return false;
}

void stop() {
    g_band_saved = false;
    sgb::reset(false); g_show_full = false;
    g_active = false; g_show = false; g_port = -1; g_seen = 0; g_tries = 0;
    audio_close();
}

}  // namespace

// rt64-3ds VI blit (renderer thread): the Game Boy picture and its place in the
// tower's 320x240 frame, or null (tower menu open, or the tower's own emulator).
extern "C" const uint16_t* s2_gbn_overlay(int* x, int* y, int* w, int* h) {
    if (!g_show || !g_active) return nullptr;
    if (g_show_full) { *x = 0; *y = 0; *w = 320; *h = 240; return g_full; }
    *x = kGbX; *y = kGbY; *w = 160; *h = 144;
    return g_shown;
}

// The tower's frame loop, game thread. menu: the byte the tower just read (0 =
// its C-Up menu closed). Returns 1 while Gambatte plays the cart: the tower then
// skips its GB CPU for this frame, as it does with its menu open.
extern "C" int s2_gbn_tick(uint8_t* rdram, uint32_t menu) {
    const uint64_t now = svcGetSystemTick();
    if (g_last_tick && now - g_last_tick > SYSCLOCK_ARM11 / 2) {   // the tower closed and opened again
        if (g_active) fprintf(stderr, "[S2] gbn: tower left, Gambatte stopped\n");
        stop();
    }
    g_last_tick = now;
    if (!g_active) {
        // Let the tower read the cart and copy its RAM first (~1.5 s), then try
        // each frame for ~10 s; after that its own emulator keeps the visit.
        if (g_tries > 1200) return 0;
        const uint32_t o = s2_vi_origin();
        // Start when the bar turned into "to Menu" (cart loaded), or after ~10 s anyway.
        const bool flipped = o != 0 && bar_flipped(rdram, 0x80000000u | o);
        if (!flipped && ++g_seen < 600) return 0;
        g_tries++;
        if (!try_start(rdram)) return 0;
    }
    s2_gb_task_mark();
    const uint8_t menu_now = (uint8_t)menu;
    if (menu_now != 0) {
        // Menu open (Continue / Quit): the tower's copy and the Pak get the game
        // now, so Quit saves what was played here.
        if (g_menu_prev == 0) push_save(rdram);
        g_menu_prev = menu_now;
        g_show = false;   // the tower draws its menu there
        g_show_full = false; g_border_drawn = 0;   // shown again after the menu
        g_pace_prev = 0;  // the Game Boy is paused: no time owed for the menu
        return 1;
    }
    g_menu_prev = 0;
    // The tower's speed (0 normal, 1 Doduo, 2 Dodrio): Game Boy frames per tower frame.
    const uint32_t base = tower_base();
    unsigned speed = rb(rdram, base + kSpeed); if (speed > 2) speed = 0;
    // Paced by the clock, not by tower frames: the tower loop runs at ~30 Hz on the
    // 3DS, one Game Boy frame per call was half speed. A DMG frame is 70224 cycles
    // of 4194304 Hz (59.73 Hz); Doduo and Dodrio run it 1.5x and 2.33x (the tower's
    // own cycles 1-2 and 1-2-4), and the sound speeds up with it (g_avg).
    static const unsigned num[3] = { 6, 9, 14 }, avg[3] = { 64, 96, 149 };
    const uint64_t period = (uint64_t)SYSCLOCK_ARM11 * 70224u / 4194304u * 6u;   // one GB frame, x6
    if (g_pace_prev == 0) { g_pace_prev = now; g_pace_owed = period; }
    g_pace_owed += (now - g_pace_prev) * num[speed] * (g_turbo ? 2u : 1u);
    g_pace_prev = now;
    unsigned frames = (unsigned)(g_pace_owed / period);
    if (frames > 12) { frames = 12; g_pace_owed = 0; }   // a long stall: skip ahead, no catch-up burst
    else g_pace_owed -= frames * period;
    g_avg = avg[speed] * (g_turbo ? 2u : 1u);
    g_input.now = buttons();
    {   // the options' keys (pressed now, not held before)
        const u32 k = recomp3ds::input_raw_held() | recomp3ds::autotest_keys(), down = k & ~g_keys_prev;
        g_keys_prev = k;
        if ((down & KEY_X) && !g_gb->isCgb()) { g_filter = (g_filter + 1) & 3; build_lut(); opts_save(); fprintf(stderr, "[S2] gbn: filter %u\n", g_filter); }
        if (down & KEY_Y) { g_big = !g_big; g_border_drawn = 0; opts_save(); fprintf(stderr, "[S2] gbn: big %u\n", (unsigned)g_big); }
        if (down & KEY_CSTICK_RIGHT) { g_turbo = !g_turbo; fprintf(stderr, "[S2] gbn: 2x %u\n", (unsigned)g_turbo); }
    }
    for (unsigned f = 0; f < frames; f++) {
        for (;;) {
            unsigned samples = 35112;
            const long done = g_gb->runFor(g_video, 160, g_chunk, sizeof g_chunk / sizeof g_chunk[0], samples);
            audio_push(samples);
            if (done >= 0) { sgb::frame(static_cast<const uint8_t*>(g_gb->vram_ptr())); break; }
        }
    }
    audio_submit();
    g_st_ticks++; g_st_frames += frames;
#ifdef S2_GBN_STATS   // measured on the console 01/12/2026: 300 ticks, 299-300 GB frames, 0 dropped per 5 s
    if (g_st_t0 == 0) g_st_t0 = now;
    if (now - g_st_t0 >= (uint64_t)SYSCLOCK_ARM11 * 5) {
        fprintf(stderr, "[S2] gbn: 5 s: %u ticks, %u GB frames, audio %u bufs %u dropped %u empty, speed %u\n",
                g_st_ticks, g_st_frames, g_st_bufs, g_st_drop, g_st_under, speed);
        g_st_ticks = g_st_frames = g_st_bufs = g_st_drop = g_st_under = 0; g_st_t0 = now;
    }
#endif
    // The picture goes to the screen at rt64-3ds's VI blit (s2_gbn_overlay): drawn
    // into the RDRAM framebuffers it flickered, the tower redrawing its old one there.
    if (g_big) {   // Y: the picture x5/3 on the whole frame (266x240), black around
        paint(g_shown, 160);
        if (g_border_drawn != ~0u) { std::memset(g_full, 0, sizeof g_full); g_border_drawn = ~0u; }
        for (int y = 0; y < 240; y++) {
            const uint16_t* src = g_shown + (y * 3 / 5) * 160;
            uint16_t* dst = g_full + y * 320 + 27;
            for (int x = 0; x < 266; x++) dst[x] = src[x * 3 / 5];
        }
        g_show_full = true;
    } else if (const unsigned bv = sgb::border_version()) {   // the SGB border, as the tower shows it
        if (bv != g_border_drawn) {
            std::memset(g_full, 0, sizeof g_full);
            sgb::draw_border(g_full + 8 * 320 + 14, 320);
            g_border_drawn = bv;
        }
        paint(g_full + kGbY * 320 + kGbX, 320);
        g_show_full = true;
    } else { paint(g_shown, 160); g_show_full = false; }
    g_show = true;
    if (++g_save_check >= 30) { g_save_check = 0; push_save(rdram); }   // the game saved: twice a second
    return 1;
}

// Pokemon Stadium 2 (3DS) - Super Game Boy for the native GB Tower.
//
// The tower plays Red/Blue (and other SGB carts) as a Super Game Boy: their own
// palettes on the picture and their border around it. Gambatte has no SGB, so
// this layer receives the cart's SGB packets (P1 writes, gbn/patch_gambatte.py
// hooks) and applies them, written from the public SGB spec (Pan Docs, "SGB
// Functions"): PAL01-PAL12, ATTR_BLK/LIN/DIV/CHR, PAL_SET, PAL_TRN, ATTR_TRN,
// ATTR_SET, MASK_EN, MLT_REQ, CHR_TRN, PCT_TRN. Not done (unused by Pokemon):
// SOUND, SOU_TRN, the SNES-side commands (DATA_SND/TRN, JUMP), OBJ_TRN.
//
// Gambatte paints the 4 DMG shades as 4 greys (setDmgPaletteColor); colorize
// reads a pixel's shade back from its grey and gives it the colour of its 8x8
// cell's palette.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "sgb_3ds.h"

// gbn/patch_gambatte.py: Gambatte calls these (Memory::nontrivial_ff_write, P1; and
// Memory::updateInput, P1 read with both lines high).
void (*gambatte_sgb_write)(unsigned char const* io, unsigned data) = nullptr;
unsigned (*gambatte_sgb_idle)(void) = nullptr;

namespace sgb {
namespace {

bool g_on = false;
const uint8_t* g_io = nullptr;            // Gambatte's 0xFF00 page (LCDC at 0x40)

// packet reception
uint8_t g_pkt[7 * 16];
// multiplayer (MLT_REQ): Pokemon tells an SGB apart by the joypad ID changing
unsigned g_players = 1, g_player = 0;

// colours (SNES BGR555)
uint16_t g_pal[4][4];
uint16_t g_sys[512][4];                   // PAL_TRN
uint8_t g_attr[18][20];                   // palette 0-3 of each 8x8 cell
uint8_t g_atf[45][90];                    // ATTR_TRN
unsigned g_mask = 0;                      // MASK_EN: 0 none, 1 freeze, 2 black, 3 colour 0
// border
uint8_t g_tiles[256 * 32];                // CHR_TRN, SNES 4bpp
uint8_t g_map[32 * 28 * 2];               // PCT_TRN
uint16_t g_bpal[4][16];                   // PCT_TRN palettes 4-7
bool g_have_tiles[2] = {}, g_have_map = false;
unsigned g_border_ver = 0;
// a *_TRN waits for the next frame's screen
unsigned g_trn = 0, g_trn_arg = 0;
enum { TRN_PAL = 1, TRN_ATTR, TRN_CHR, TRN_PCT };

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

void set_attr_atf(unsigned n) {
    if (n >= 45) return;
    for (unsigned i = 0; i < 360; i++) g_attr[i / 20][i % 20] = (g_atf[n][i / 4] >> (6 - 2 * (i % 4))) & 3;
}

unsigned g_writes = 0, g_cmds = 0, g_idles = 0;
void cmd(const uint8_t* d) {
    const unsigned c = d[0] >> 3;
    switch (c) {
    case 0x00: case 0x01: case 0x02: case 0x03: {   // PAL01, PAL23, PAL03, PAL12
        static const uint8_t pa[4] = { 0, 2, 0, 1 }, pb[4] = { 1, 3, 3, 2 };
        const uint16_t c0 = rd16(d + 1);
        for (auto& p : g_pal) p[0] = c0;
        for (int i = 0; i < 3; i++) { g_pal[pa[c]][1 + i] = rd16(d + 3 + 2 * i); g_pal[pb[c]][1 + i] = rd16(d + 9 + 2 * i); }
        break;
    }
    case 0x04: {   // ATTR_BLK
        const unsigned n = d[1] < 18 ? d[1] : 18;
        for (unsigned k = 0; k < n; k++) {
            const uint8_t* s = d + 2 + 6 * k;
            unsigned ctl = s[0] & 7;
            const unsigned pin = s[1] & 3, pbo = (s[1] >> 2) & 3, pout = (s[1] >> 4) & 3;
            const unsigned x1 = s[2], y1 = s[3], x2 = s[4], y2 = s[5];
            if (ctl == 1) ctl = 3; else if (ctl == 4) ctl = 6;   // the border takes inside's / outside's palette
            const unsigned bpal = (s[0] & 7) == 1 ? pin : (s[0] & 7) == 4 ? pout : pbo;
            for (unsigned y = 0; y < 18; y++)
                for (unsigned x = 0; x < 20; x++) {
                    const bool in = x > x1 && x < x2 && y > y1 && y < y2;
                    const bool on = !in && x >= x1 && x <= x2 && y >= y1 && y <= y2;
                    if (in && (ctl & 1)) g_attr[y][x] = pin;
                    else if (on && (ctl & 2)) g_attr[y][x] = bpal;
                    else if (!in && !on && (ctl & 4)) g_attr[y][x] = pout;
                }
        }
        break;
    }
    case 0x05: {   // ATTR_LIN
        const unsigned n = d[1] < 110 ? d[1] : 110;
        for (unsigned k = 0; k < n; k++) {
            const uint8_t v = d[2 + k];
            const unsigned line = v & 31, pal = (v >> 5) & 3;
            if (v & 0x80) { if (line < 18) for (unsigned x = 0; x < 20; x++) g_attr[line][x] = pal; }
            else if (line < 20) for (unsigned y = 0; y < 18; y++) g_attr[y][line] = pal;
        }
        break;
    }
    case 0x06: {   // ATTR_DIV
        const unsigned pr = d[1] & 3, pl = (d[1] >> 2) & 3, pon = (d[1] >> 4) & 3, at = d[2];
        const bool horiz = d[1] & 0x40;
        for (unsigned y = 0; y < 18; y++)
            for (unsigned x = 0; x < 20; x++) {
                const unsigned v = horiz ? y : x;
                g_attr[y][x] = v < at ? pl : v == at ? pon : pr;
            }
        break;
    }
    case 0x07: {   // ATTR_CHR
        unsigned x = d[1], y = d[2];
        const unsigned n = rd16(d + 3) < 360 ? rd16(d + 3) : 360;
        const bool vert = d[5] & 1;
        for (unsigned k = 0; k < n && x < 20 && y < 18; k++) {
            g_attr[y][x] = (d[6 + k / 4] >> (6 - 2 * (k % 4))) & 3;
            if (vert) { if (++y == 18) { y = 0; x++; } }
            else if (++x == 20) { x = 0; y++; }
        }
        break;
    }
    case 0x0A: {   // PAL_SET
        for (int p = 0; p < 4; p++) std::memcpy(g_pal[p], g_sys[rd16(d + 1 + 2 * p) & 511], 8);
        for (int p = 1; p < 4; p++) g_pal[p][0] = g_pal[0][0];   // colour 0 is shared
        if (d[9] & 0x80) set_attr_atf(d[9] & 0x3F);
        if (d[9] & 0x40) g_mask = 0;
        break;
    }
    case 0x0B: g_trn = TRN_PAL; break;
    case 0x11: g_players = (d[1] & 3) + 1; if (g_players == 3) g_player++; g_player &= g_players - 1; break;   // SameBoy
    case 0x13: g_trn = TRN_CHR; g_trn_arg = d[1] & 1; break;
    case 0x14: g_trn = TRN_PCT; break;
    case 0x15: g_trn = TRN_ATTR; break;
    case 0x16: set_attr_atf(d[1] & 0x3F); if (d[1] & 0x40) g_mask = 0; break;
    case 0x17: g_mask = d[1] & 3; break;
    default: break;
    }
}

// SameBoy's GB_sgb_write (MIT, Lior Halphon): the bits come on P14/P15 (01 = 1,
// 10 = 0, 11 = end of bit, 00 = reset); a packet's command runs after its stop bit;
// the joypad ID moves on every rise of P15 (MLT_REQ).
bool g_ready_write = false, g_ready_stop = false;
unsigned g_index = 0;
void on_write(unsigned char const* io, unsigned data) {
    g_io = io;
    g_writes++;
    const unsigned old = (io[0] >> 4) & 3;   // Gambatte has not stored the new value yet
    unsigned size = (g_pkt[0] & 7 ? g_pkt[0] & 7 : 1) * 128u;
    if ((g_pkt[0] & 0xF1) == 0xF1) size = 128;
    if ((data & 0x20) && !(old & 2) && !(g_players & 1)) g_player = (g_player + 1) & (g_players - 1);
    switch ((data >> 4) & 3) {
    case 3:
        if (old == 0) { g_ready_write = true; break; }
        if ((old == 1 || old == 2) && g_ready_write) {
            if (g_ready_stop) {
                if (g_index == size) { cmd(g_pkt); g_index = 0; std::memset(g_pkt, 0, sizeof g_pkt); }
                g_ready_write = g_ready_stop = false;
            } else if (g_index < sizeof g_pkt * 8) {
                if (old == 1) g_pkt[g_index / 8] |= (uint8_t)(1u << (g_index & 7));
                if ((++g_index & 127) == 0) g_ready_stop = true;
            }
        }
        break;
    case 0:
        g_ready_write = false;
        if ((g_index & 127) != 0 || g_index == 0 || g_ready_stop) { g_index = 0; std::memset(g_pkt, 0, sizeof g_pkt); g_ready_stop = false; }
        break;
    default: break;
    }
}
unsigned idle() { return g_players > 1 ? 0xFu - g_player : 0xFu; }

// The 4 KiB a *_TRN sends: the first 256 tiles shown on the screen, in order.
void screen_bytes(const uint8_t* vram, uint8_t out[4096]) {
    const uint8_t lcdc = g_io ? g_io[0x40] : 0x91;
    const uint8_t* map = vram + ((lcdc & 0x08) ? 0x1C00 : 0x1800);
    for (unsigned t = 0; t < 256; t++) {
        const uint8_t id = map[(t / 20) * 32 + t % 20];
        const unsigned at = (lcdc & 0x10) ? id * 16u : 0x1000u + (unsigned)((int8_t)id * 16);
        std::memcpy(out + t * 16, vram + at, 16);
    }
}

}  // namespace

void reset(bool on) {
    g_on = on;
    gambatte_sgb_write = on ? on_write : nullptr;
    gambatte_sgb_idle = on ? idle : nullptr;
    g_io = nullptr; g_ready_write = g_ready_stop = false; g_index = 0; std::memset(g_pkt, 0, sizeof g_pkt);
    g_players = 1; g_player = 0; g_mask = 0; g_trn = 0;
    static const uint16_t grey[4] = { 0x7FFF, 0x56B5, 0x294A, 0x0000 };
    for (auto& p : g_pal) std::memcpy(p, grey, sizeof grey);
    std::memset(g_attr, 0, sizeof g_attr);
    g_have_tiles[0] = g_have_tiles[1] = g_have_map = false;
    g_border_ver = 0; g_writes = 0; g_cmds = 0;
}
bool on() { return g_on; }
void keep_border() { g_on = false; gambatte_sgb_write = nullptr; gambatte_sgb_idle = nullptr; }
unsigned writes() { return g_writes; }

void frame(const uint8_t* vram) {
    if (!g_on || !g_trn || !vram) return;
    static uint8_t buf[4096];
    screen_bytes(vram, buf);
    switch (g_trn) {
    case TRN_PAL: for (unsigned i = 0; i < 512 * 4; i++) g_sys[i / 4][i % 4] = rd16(buf + 2 * i); break;
    case TRN_ATTR: std::memcpy(g_atf, buf, sizeof g_atf); break;
    case TRN_CHR: std::memcpy(g_tiles + g_trn_arg * 4096, buf, 4096); g_have_tiles[g_trn_arg] = true; g_border_ver++; break;
    case TRN_PCT:
        std::memcpy(g_map, buf, sizeof g_map);
        for (unsigned i = 0; i < 64; i++) g_bpal[i / 16][i % 16] = rd16(buf + 0x800 + 2 * i);
        g_have_map = true; g_border_ver++;
        break;
    }
    g_trn = 0;
}

static inline uint16_t to565(uint16_t c) {
    const unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (uint16_t)(r << 11 | g << 6 | (g >> 4) << 5 | b);
}

bool colorize(const uint16_t* in, uint16_t* out, int pitch_out) {
    if (!g_on) return false;
    if (g_mask == 1) return true;   // freeze: keep what is shown
    for (int y = 0; y < 144; y++)
        for (int x = 0; x < 160; x++) {
            const uint16_t p = in[y * 160 + x];
            // Gambatte's greys (setup_dmg_greys): shade from the 6-bit green
            const unsigned g6 = (p >> 5) & 63, shade = (63 - g6 + 10) / 21;
            const uint16_t c = g_mask == 2 ? 0 : g_mask == 3 ? g_pal[0][0] : g_pal[g_attr[y / 8][x / 8]][shade & 3];
            out[y * pitch_out + x] = to565(c);
        }
    return true;
}

unsigned border_version() { return g_have_tiles[0] && g_have_map ? g_border_ver : 0; }

void draw_border(uint16_t* out, int pitch) {
    const uint16_t back = to565(g_pal[0][0]);
    for (unsigned ty = 0; ty < 28; ty++)
        for (unsigned tx = 0; tx < 32; tx++) {
            const unsigned e = rd16(g_map + 2 * (ty * 32 + tx));
            const unsigned tile = e & 0xFF, pal = ((e >> 10) & 7) - 4u, xf = e & 0x4000, yf = e & 0x8000;
            const uint8_t* t = g_tiles + tile * 32;
            for (unsigned r = 0; r < 8; r++) {
                const unsigned row = yf ? 7 - r : r;
                const uint8_t b0 = t[row * 2], b1 = t[row * 2 + 1], b2 = t[16 + row * 2], b3 = t[16 + row * 2 + 1];
                for (unsigned c = 0; c < 8; c++) {
                    const unsigned bit = xf ? c : 7 - c;
                    const unsigned idx = ((b0 >> bit) & 1) | ((b1 >> bit) & 1) << 1 | ((b2 >> bit) & 1) << 2 | ((b3 >> bit) & 1) << 3;
                    out[(ty * 8 + r) * pitch + tx * 8 + c] = idx && pal < 4 ? to565(g_bpal[pal][idx]) : back;
                }
            }
        }
}

}  // namespace sgb

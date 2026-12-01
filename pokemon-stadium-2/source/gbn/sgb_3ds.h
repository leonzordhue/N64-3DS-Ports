// Pokemon Stadium 2 (3DS) - Super Game Boy layer of the native GB Tower (sgb_3ds.cpp).
#pragma once
#include <cstdint>

namespace sgb {
void reset(bool on);
void keep_border();                                        // packets off, the border captured so far stays                                       // a cart starts; on = play it as an SGB
bool on();
unsigned writes();                                         // P1 writes seen (log)
void frame(const uint8_t* vram);                           // after each Game Boy frame: pending *_TRN
bool colorize(const uint16_t* in, uint16_t* out, int pitch_out);   // Gambatte greys -> SGB colours
unsigned border_version();                                 // 0 = no border yet; changes with a new one
void draw_border(uint16_t* out, int pitch);                // 256x224, the GB screen's place left in colour 0
}

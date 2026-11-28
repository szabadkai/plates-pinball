// Colour mode: the bake stores each pixel as tone | family << 3, where the family is the
// part's material (src/colors.js FAMILIES: same order and ramps). The palettes ignore the family; the
// colour mode gives every family its own six-tone ramp.
#pragma once
#include "scene.h"
#include <cstdint>
#include <cstdlib>

enum Family { F_FLOOR, F_STONE, F_WOOD, F_RUBBER, F_METAL, F_BRASS, F_DARK, F_IVORY, F_LEAF, F_ROCK, F_BARK,
  F_LAMP, F_CRYSTAL, F_FRUIT, F_ROOF, F_SLING, F_TARGET, F_STATION, F_SKY, F_INS_RED, F_INS_GREEN, F_INS_BLUE,
  F_BALL, F_TRAIL, F_WANDERER, F_HALO, F_COUNT };

inline uint8_t fam(int f, int tone) { return (uint8_t)(tone | f << 3); }

static const char *const FAMILY_RAMP[F_COUNT][6] = {
  {"#07060c", "#161834", "#262c56", "#3d4c86", "#6a82b8", "#b8d0f0"}, // floor: night slate
  {"#0c0806", "#3a2a1e", "#64482e", "#94704a", "#c8a274", "#f4dcb0"}, // stone: sandstone
  {"#0b0604", "#33190c", "#5a2e14", "#8a4c22", "#c07a3a", "#f0b878"}, // wood
  {"#0c0405", "#3c0c14", "#6c1420", "#a42430", "#dc4a48", "#ff9a88"}, // rubber
  {"#06080a", "#1e2630", "#384656", "#5c7286", "#94aabc", "#e0eef6"}, // metal
  {"#0b0805", "#3a2914", "#60441c", "#a07430", "#dcaa4c", "#fff0b0"}, // brass rail caps
  {"#050506", "#121216", "#22222a", "#34343e", "#50505c", "#80808c"}, // dark
  {"#0a0908", "#3a3530", "#6a6258", "#a49a8a", "#dcd2bc", "#fffaf0"}, // ivory
  {"#040805", "#10281a", "#1c4a2a", "#2e7a3a", "#5cb04c", "#b8e888"}, // leaf
  {"#070707", "#1e1c1e", "#34302f", "#4e4846", "#78706a", "#b0a89c"}, // rock
  {"#0a0705", "#2e2216", "#503a24", "#7c5c3a", "#b08a5e", "#e8cfa0"}, // bark
  {"#0c0704", "#3c200a", "#6c3a10", "#b0641c", "#f0a030", "#fff0a0"}, // lamp
  {"#040a0c", "#0c2a36", "#145060", "#228a9c", "#48d0dc", "#c8fcff"}, // crystal
  {"#0c0a06", "#3a3420", "#6c6038", "#b0a060", "#f0e090", "#fffce0"}, // fruit
  {"#040908", "#102a28", "#1a4844", "#2a7068", "#4ea898", "#a0e0d0"}, // roof
  {"#0c0604", "#3c1408", "#6c240c", "#b04018", "#f07028", "#ffc080"}, // sling
  {"#0c0408", "#3a0c24", "#681844", "#a42c6c", "#e0589c", "#ffb0d8"}, // drop target
  {"#04060c", "#0c1840", "#183070", "#2852b0", "#4c88e8", "#b0d8ff"}, // station target
  {"#06070c", "#202838", "#404c68", "#7084a8", "#b0c4e0", "#f0f8ff"}, // sky, moon, barge stones
  {"#0c0404", "#3c0a0a", "#6c1212", "#b02020", "#f04040", "#ffa0a0"}, // red inserts, banners
  {"#040a04", "#0c3010", "#145a1c", "#20942c", "#44d84c", "#b8ffb0"}, // green inserts
  {"#04060c", "#0c1840", "#183070", "#2852b0", "#4c88e8", "#b0d8ff"}, // blue inserts
  {"#06080a", "#2a3038", "#4c5864", "#7c8c9c", "#bccad6", "#ffffff"}, // ball
  {"#0c0a06", "#3a3420", "#6c6038", "#b0a060", "#f0e090", "#fffce0"}, // trail
  {"#0b0805", "#3a2914", "#60441c", "#a07430", "#dcaa4c", "#fff0b0"}, // wanderer
  {"#0c0704", "#3c200a", "#6c3a10", "#b0641c", "#f0a030", "#fff0a0"}, // wanderer halo
};

// 256 entries of RGB for a strip byte: the palette's ramp, or the family ramps.
inline void buildLut(int palette, bool colour, uint8_t out[256][3]) {
  for (int i = 0; i < 256; i++) {
    int tone = i & 7, f = i >> 3;
    if (tone > 5) tone = 5;
    const char *h = colour && f < F_COUNT ? FAMILY_RAMP[f][tone] : PALETTES[palette].ramp[tone];
    unsigned n = (unsigned)strtoul(h + 1, nullptr, 16);
    out[i][0] = (uint8_t)(n >> 16); out[i][1] = (uint8_t)(n >> 8); out[i][2] = (uint8_t)n;
  }
}

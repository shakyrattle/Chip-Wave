// Small drawing layer. Backends: platform/gfx_c2d.cpp (console) and tools/host (PNG previews).
#pragma once
#include <cstdint>

using Color = uint32_t; // same layout as C2D_Color32
constexpr Color rgb(uint32_t hex, uint32_t a = 255) {
	return (hex >> 16 & 255) | (hex & 0xFF00) | (hex & 255) << 16 | a << 24;
}
constexpr Color fade(Color c, float a) { return (c & 0xFFFFFF) | uint32_t((c >> 24) * a) << 24; }

namespace pal {
constexpr Color ink = rgb(0x482C58), inkSoft = rgb(0x784C8C), inkDeep = rgb(0x38204A);
constexpr Color white = rgb(0xFFFFFF), paper = rgb(0xFBF8FF), mist = rgb(0xE0D8F8), lilac = rgb(0xC4B0FC);
constexpr Color pink = rgb(0xFF9CCC), coral = rgb(0xFC789C), peach = rgb(0xFCC8A0), lemon = rgb(0xFCECA4);
constexpr Color mint = rgb(0xA8ECD0), aqua = rgb(0x84DCE8), violet = rgb(0xA98CFA), grey = rgb(0xAC9CB0);
}

// ---- art: sprites live in one runtime-built atlas
enum Spr : uint8_t {
	S_PLAY, S_PAUSE, S_STOP, S_METRO, S_MENU, S_SPEAKER, S_KICK, S_LEAD,
	S_SQUARE, S_TRIANGLE, S_SAW, S_NOISE, S_PULSE, S_SOFT, S_THIN, S_ORGAN, // same order as Wave
	S_CHECK, S_DISK, S_FOLDER, S_PENCIL, S_NEW, S_HELP, S_EXIT,
	S_UNDO, S_NEXT, S_PREV, S_GEAR, S_REPEAT, S_PHONES, S_HOME, S_SONG, S_MIXER, S_TRASH, S_LOCK, S_WIFI, S_SHARE, S_REDO, S_SELECT,
	S_CHIP_A, S_CHIP_B, S_CHIP_BLINK, S_COUNT
};
constexpr int ATLAS_W = 256, ATLAS_H = 128;
struct AtlasRect { uint8_t x, y, w, h; };
void artBuild(uint32_t* pixels);      // ATLAS_W*ATLAS_H, Color layout, row 0 on top
AtlasRect artSprite(Spr s);
AtlasRect artGlyph(char c);           // 5x7 cell
const char* artSource(int sprite);    // raw text art, for the desktop checks

namespace gfx {
enum Screen { Top, Bottom };
bool init();
void shutdown();
void begin();
void target(Screen s, Color clear);
void end();
void offset(float x, float y); // moves everything drawn afterwards; reset by target()

void rect(float x, float y, float w, float h, Color c);
void rectV(float x, float y, float w, float h, Color top, Color bottom);
void rectH(float x, float y, float w, float h, Color left, Color right);
void image(AtlasRect r, float x, float y, float scale, Color top, Color bottom); // recoloured
void image(AtlasRect r, float x, float y, float scale);                          // original colours
}

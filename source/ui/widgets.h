// Drawing helpers and touch widgets shared by every screen.
#pragma once
#include "gfx.h"

// Same bit values as libctru's KEY_*; main.cpp asserts it.
namespace key {
constexpr uint32_t ZL = 1 << 14, ZR = 1 << 15;
constexpr uint32_t A = 1, B = 2, Select = 4, Start = 8, Right = 16, Left = 32, Up = 64, Down = 128, R = 256, L = 512,
	X = 1024, Y = 2048, PadRight = 1u << 28, PadLeft = 1u << 29, PadUp = 1u << 30, PadDown = 1u << 31;
}

struct Input {
	uint32_t down = 0, repeat = 0, held = 0;
	bool touching = false;
	int tx = 0, ty = 0;
	float cx = 0; // Circle Pad, -1 left to 1 right
};

namespace ui {
void frame(const Input& in);      // once per frame, before any widget
void enable(bool on);             // disabled widgets draw but ignore touch
bool touchStarted();
bool touchHeld();
int touchX();
int touchY();
bool startedIn(int x, int y, int w, int h);
extern uint32_t ticks;            // frames since launch
extern void (*onPress)();         // called whenever a button fires

int textW(const char* s, int scale = 1);
void text(float x, float y, const char* s, Color c, int scale = 1);
void textC(float cx, float y, const char* s, Color c, int scale = 1); // centred
void textShadow(float x, float y, const char* s, Color c, Color shadow, int scale = 2);
void textOutlined(float x, float y, const char* s, Color top, Color bottom, Color outline, Color shadow, int scale);
void icon(Spr s, float cx, float cy, Color c, int scale = 1); // centred

void blob(float x, float y, float w, float h, int r, Color c); // stepped pixel corners, r = 1..6
void card(float x, float y, float w, float h, Color fill, Color shadow, int r = 4);
void backdrop(int w, int h, Color base, Color check);

enum Style { Normal, Selected, Dim };
// All buttons fire on touch-down, for a musical feel, and sink while held.
bool button(int x, int y, int w, int h, Color fill, const char* label, int iconId = -1, Style st = Normal, bool focus = false);
bool holdButton(int x, int y, int w, int h, Color fill, const char* label); // auto-repeats
bool slider(int x, int y, int w, int value, int max, Color fill, int* out, int def); // double tap returns to `def`
bool fader(int x, int y, int w, int h, int value, int max, Color fill, float level, int* out, int def); // vertical, with a level meter
bool scrollbar(int x, int y, int w, int h, int& pos, int total, int shown); // `shown` of `total` rows fit; drag it, or tap where to go
void focusRing(float x, float y, float w, float h);

// Walking: the D-Pad goes from widget to widget, whatever is on screen. Left and right change a slider.
void walk(int dx, int dy, bool press); // every frame while walking, before the widgets are drawn
void walkTo(int x, int y);             // starts at the widget closest to this point
bool walkAt(int x, int y);             // is this one in focus?
bool walkOnSlider();
void drawWalk();                       // the ring, above everything
}

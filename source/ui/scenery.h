// The sunset sea, logo and mascot, shared by the title, player and monitor.
#pragma once
#include "widgets.h"

namespace scenery {
Color mix(Color a, Color b, float t);
Color sunset(float t); // 0..1 across pink, peach, lemon, mint, aqua
void logo(float x, float y, int scale);
void chip(float x, float y, int scale, bool up, bool blink); // Blip, the mascot
void wave(int w, float y, float phase, Color c, int amp); // filled to the bottom of the screen
void sky(float pulse); // full top-screen sunset with a sun that swells with `pulse`
void confetti(int t); // over the whole top screen, from the moment t = 0
void box(float x, float y, float full, bool open); // a gift box, 84 wide around x; notes fall in from above
void cartridge(float x, float y, const char* song, const char* artist, Color c, int w = 150, int h = 84);
void nameTag(float x, float y, const char* s, Color c);
void banner(const char* big, const char* small); // the top screen's headline
float easeOutBack(float t);
}

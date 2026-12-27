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
float easeOutBack(float t);
}

#include "scenery.h"

namespace scenery {
using namespace ui;

Color mix(Color a, Color b, float t) {
	Color r = 0;
	for (int s = 0; s < 32; s += 8) r |= Color(int(a >> s & 255) + (int(b >> s & 255) - int(a >> s & 255)) * t) << s;
	return r;
}
Color sunset(float t) {
	static const Color stops[] = {pal::pink, pal::peach, pal::lemon, pal::mint, pal::aqua};
	t *= 4;
	int i = t >= 4 ? 3 : int(t);
	return mix(stops[i], stops[i + 1], t - i);
}
void logo(float x, float y, int scale) {
	textOutlined(x, y, "CHIP", pal::pink, pal::peach, pal::ink, pal::violet, scale);
	textOutlined(x + 28 * scale, y, "WAVE", pal::aqua, pal::mint, pal::ink, pal::violet, scale);
}
void chip(float x, float y, int scale, bool up, bool blink) {
	gfx::image(artSprite(up ? S_CHIP_B : blink ? S_CHIP_BLINK : S_CHIP_A), x, y, scale);
}
void wave(int w, float y, float phase, Color c, int amp) {
	for (int i = 0; i * 10 < w; i++) { // stepped triangle wave, 16 columns per period
		int k = (i + int(phase)) & 15;
		int h = (k < 8 ? k : 15 - k) * amp / 7;
		gfx::rect(i * 10, y - h, 10, 240 - y + h, c);
	}
}
void sky(float pulse) {
	gfx::rectV(0, 0, 400, 120, pal::lilac, pal::pink);
	gfx::rectV(0, 120, 400, 120, pal::pink, pal::lemon);
	int r = 52 + int(pulse * 6); // pixel sun, cut into stripes near the horizon
	for (int i = -r; i < r; i += 4) {
		int half = 0;
		while ((half + 4) * (half + 4) + i * i <= r * r) half += 4;
		int cut = i > 8 ? (i - 8) / 16 + 1 : 0;
		if (half) gfx::rect(200 - half, 150 + i, half * 2, 4 - (cut > 3 ? 3 : cut), pal::lemon);
	}
}
float easeOutBack(float t) {
	if (t <= 0) return 0;
	if (t >= 1) return 1;
	t -= 1;
	return 1 + 2.70158f * t * t * t + 1.70158f * t * t;
}
}

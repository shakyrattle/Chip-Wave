#include "scenery.h"
#include "../core/project.h"
#include <cmath>
#include <cstdio>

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
void confetti(int t) {
	static const Color c[] = {pal::coral, pal::lemon, pal::mint, pal::aqua, pal::violet, pal::white};
	for (int i = 0; i < 46; i++) {
		const float y = -20 + t * (1.2f + i % 5 * 0.25f) - i % 9 * 14;
		if (y < -10) continue;
		const float x = (i * 97) % 400 + sinf(t * 0.06f + i) * 9;
		const int flip = (t / 6 + i) % 3;
		gfx::rect(x, float(int(y) % 260), flip ? 5 : 3, flip == 1 ? 3 : 6, c[i % 6]);
	}
}
void box(float x, float y, float full, bool open) { // 84 wide; notes fall in from above
	blob(x - 42, y, 84, 52, 3, pal::ink);
	gfx::rect(x - 40, y + 2, 80, 48, pal::coral);
	if (full > 0) gfx::rectV(x - 40, y + 50 - full * 48, 80, full * 48, pal::lemon, pal::peach);
	gfx::rect(x - 6, y + 2, 12, 48, pal::white);
	if (open) return;
	blob(x - 47, y - 12, 94, 16, 3, pal::ink);
	gfx::rect(x - 45, y - 10, 90, 12, pal::pink);
	gfx::rect(x - 6, y - 10, 12, 12, pal::white);
	blob(x - 18, y - 24, 16, 13, 4, pal::ink); // the bow
	blob(x + 2, y - 24, 16, 13, 4, pal::ink);
	gfx::rect(x - 15, y - 21, 10, 7, pal::white);
	gfx::rect(x + 5, y - 21, 10, 7, pal::white);
}
void nameTag(float x, float y, const char* s, Color c) {
	const int w = textW(s) + 12;
	x = x - w / 2 < 4 ? 4 + w / 2 : x + w / 2 > 396 ? 396 - w / 2 : x;
	blob(x - w / 2, y, w, 15, 3, pal::ink);
	blob(x - w / 2 + 1, y + 1, w - 2, 13, 2, c);
	textC(x, y + 4, s, pal::ink);
}
void banner(const char* big, const char* small) {
	const int a = textW(big, 2), b = textW(small), w = (a > b ? a : b) + 32;
	card(200 - w / 2, 10, w, 44, pal::paper, pal::violet, 6);
	textShadow(200 - a / 2, 18, big, pal::ink, pal::pink, 2);
	textC(200, 38, small, pal::inkSoft);
}
void cartridge(float x, float y, const char* song, const char* artist, Color c, int w, int h) {
	blob(x + 4, y + 5, w, h, 5, fade(pal::ink, 0.3f));
	blob(x, y, w, h, 5, pal::ink);
	blob(x + 2, y + 2, w - 4, h - 4, 4, c);
	gfx::rect(x + 8, y + 5, w - 16, 1, fade(pal::white, 0.7f));
	for (int i = 0; i < 5; i++) gfx::rect(x + w / 2 - 34 + i * 15, y + h - 9, 8, 7, pal::lemon); // contacts
	blob(x + 9, y + 11, w - 18, h - 28, 3, pal::ink);
	blob(x + 10, y + 12, w - 20, h - 30, 2, pal::paper);
	textC(x + w / 2, y + 18, song, pal::ink);
	char b[NAME_LEN + 8];
	snprintf(b, sizeof b, artist[0] ? "BY %s" : "%s", artist);
	textC(x + w / 2, y + 31, b, pal::inkSoft);
	if (h > 70) for (int i = 0; i < 24; i++) gfx::rect(x + w / 2 - 48 + i * 4, y + 53 - (i * 7 + ticks / 6) % 9, 3, 3, i % 2 ? pal::violet : pal::pink);
}
float easeOutBack(float t) {
	if (t <= 0) return 0;
	if (t >= 1) return 1;
	t -= 1;
	return 1 + 2.70158f * t * t * t + 1.70158f * t * t;
}
}

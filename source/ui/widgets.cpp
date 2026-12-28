#include "widgets.h"
#include <cstdlib>
#include <cstring>

namespace ui {
uint32_t ticks = 0;
void (*onPress)() = nullptr;
static Input in;
static bool wasTouching = false, started = false, enabled = true;
static int sx, sy, heldFrames;
static bool doubled = false; // the touch in progress is the second half of a double tap
static uint32_t lastTap = 0;

struct Stop { int x, y, w, h; bool slide; bool operator==(const Stop&) const = default; };
static constexpr int STOPS = 96;
static Stop stops[2][STOPS], here = {}; // as drawn in the last frame and in this one; the one in focus
static int stopCount[2] = {}, fresh = 0, slideBy = 0;
static bool walking = false, walkPress = false;
static bool stop(int x, int y, int w, int h, bool slide) { // true: this one is in focus
	const Stop s = {x, y, w, h, slide};
	if (!enabled) return false;
	if (stopCount[fresh] < STOPS) stops[fresh][stopCount[fresh]++] = s;
	return walking && s == here;
}

void frame(const Input& i) {
	ticks++;
	in = i;
	fresh ^= 1;
	stopCount[fresh] = slideBy = 0;
	walking = walkPress = false;
	started = in.touching && !wasTouching;
	wasTouching = in.touching;
	if (started) {
		int dx = in.tx - sx, dy = in.ty - sy;
		doubled = lastTap && ticks - lastTap < 22 && dx * dx + dy * dy < 200;
		lastTap = doubled ? 0 : ticks; // a third tap starts over
		sx = in.tx;
		sy = in.ty;
		heldFrames = 0;
	}
	else if (in.touching) heldFrames++;
	enabled = true;
}
void enable(bool on) { enabled = on; }
bool touchStarted() { return enabled && started; }
bool touchHeld() { return enabled && in.touching; }
int touchX() { return in.tx; }
int touchY() { return in.ty; }
static bool inside(int px, int py, int x, int y, int w, int h) { return px >= x && px < x + w && py >= y && py < y + h; }
bool startedIn(int x, int y, int w, int h) { return in.touching && enabled && inside(sx, sy, x, y, w, h); }

int textW(const char* s, int scale) { return (int(strlen(s)) * 6 - 1) * scale; }
void text(float x, float y, const char* s, Color c, int scale) {
	for (; *s; s++, x += 6 * scale)
		if (*s != ' ') gfx::image(artGlyph(*s), x, y, scale, c, c);
}
void textC(float cx, float y, const char* s, Color c, int scale) { text(int(cx - textW(s, scale) / 2.0f), y, s, c, scale); }
void textShadow(float x, float y, const char* s, Color c, Color sh, int scale) {
	text(x + scale / 2.0f, y + scale / 2.0f, s, sh, scale);
	text(x, y, s, c, scale);
}
void textOutlined(float x, float y, const char* s, Color top, Color bot, Color outline, Color shadow, int scale) {
	const int o = 2;
	text(x + o + 1, y + o + 2, s, shadow, scale);
	text(x + o, y + o + 2, s, shadow, scale);
	for (int dx = -o; dx <= o; dx += o)
		for (int dy = -o; dy <= o; dy += o)
			if (dx || dy) text(x + dx, y + dy, s, outline, scale);
	for (; *s; s++, x += 6 * scale)
		if (*s != ' ') gfx::image(artGlyph(*s), x, y, scale, top, bot);
}
void icon(Spr s, float cx, float cy, Color c, int scale) {
	AtlasRect r = artSprite(s);
	gfx::image(r, int(cx - r.w * scale / 2.0f + 0.5f), int(cy - r.h * scale / 2.0f + 0.5f), scale, c, c);
}

void blob(float x, float y, float w, float h, int r, Color c) {
	static const uint8_t inset[7][6] = {{}, {1}, {2, 1}, {3, 1, 1}, {4, 2, 1, 1}, {5, 3, 2, 1, 1}, {6, 4, 3, 2, 1, 1}};
	for (int i = 0; i < r; i++) {
		// merge rows that share an inset, to keep the draw count low
		int run = 1;
		while (i + run < r && inset[r][i + run] == inset[r][i]) run++;
		int n = inset[r][i];
		gfx::rect(x + n, y + i, w - 2 * n, run, c);
		gfx::rect(x + n, y + h - i - run, w - 2 * n, run, c);
		i += run - 1;
	}
	gfx::rect(x, y + r, w, h - 2 * r, c);
}
void card(float x, float y, float w, float h, Color fill, Color shadow, int r) {
	if (shadow) blob(x + 2, y + 3, w, h, r, shadow);
	blob(x, y, w, h, r, pal::ink);
	blob(x + 2, y + 2, w - 4, h - 4, r > 2 ? r - 2 : 1, fill);
}
void backdrop(int w, int h, Color base, Color check) {
	gfx::rect(0, 0, w, h, base);
	const int s = 20;
	float d = (ticks / 4) % (s * 2);
	for (int y = -2; y * s < h; y++)
		for (int x = -2; x * s < w; x++)
			if (!((x + y) & 1)) gfx::rect(x * s + d, y * s + d, s, s, check);
}

static bool body(int x, int y, int w, int h, Color fill, const char* label, int iconId, Style st, bool pressed) {
	int dy = pressed ? 2 : 0;
	Color ink = st == Dim ? pal::grey : pal::ink;
	if (!pressed) blob(x, y + 2, w, h, 3, st == Selected ? pal::coral : pal::lilac);
	blob(x, y + dy, w, h, 3, ink);
	Color face = pressed ? pal::white : st == Dim ? pal::mist : fill;
	blob(x + 1, y + 1 + dy, w - 2, h - 2, 2, face);
	if (!pressed && st != Dim) gfx::rect(x + 4, y + 2, w - 8, 1, rgb(0xFFFFFF, 170));
	int tw = label ? textW(label) : 0, iw = iconId >= 0 ? artSprite(Spr(iconId)).w : 0;
	int total = tw + iw + (tw && iw ? 5 : 0), cx = x + (w - total) / 2;
	if (iconId >= 0) icon(Spr(iconId), cx + iw / 2.0f, y + dy + h / 2.0f, ink);
	if (label) text(cx + (iw ? iw + 5 : 0), y + dy + (h - 7) / 2 , label, ink);
	return pressed;
}
bool button(int x, int y, int w, int h, Color fill, const char* label, int iconId, Style st, bool focus) {
	const bool mine = startedIn(x, y, w, h), hit = (stop(x, y, w, h, false) && walkPress) || (mine && started);
	body(x, y, w, h, fill, label, iconId, st, mine || hit);
	if (focus) focusRing(x, y, w, h);
	if (hit && onPress) onPress();
	return hit;
}
bool holdButton(int x, int y, int w, int h, Color fill, const char* label) {
	bool mine = startedIn(x, y, w, h);
	const bool hit = stop(x, y, w, h, false) && walkPress;
	body(x, y, w, h, fill, label, -1, Normal, mine || hit);
	return hit || (mine && (started || (heldFrames > 20 && heldFrames % 4 == 0)));
}
bool slider(int x, int y, int w, int value, int max, Color fill, int* out, int def) {
	bool mine = startedIn(x - 6, y - 4, w + 12, 16);
	int before = value;
	if (stop(x, y - 2, w, 13, true)) value = value + slideBy < 0 ? 0 : value + slideBy > max ? max : value + slideBy;
	if (mine) {
		value = doubled ? def : ((in.tx - x) * max + w / 2) / w;
		value = value < 0 ? 0 : value > max ? max : value;
	}
	gfx::rect(x, y + 1, w, 7, pal::ink);
	gfx::rect(x + 1, y + 2, w - 2, 5, pal::mist);
	int kx = x + value * w / max;
	if (kx > x + 1) gfx::rectH(x + 1, y + 2, kx - x - 1, 5, pal::white, fill);
	blob(kx - 4, y - 2, 8, 13, 2, pal::ink);
	gfx::rect(kx - 2, y, 4, 9, mine ? pal::white : pal::coral);
	*out = value;
	return value != before;
}
bool scrollbar(int x, int y, int w, int h, int& pos, int total, int shown) {
	static int grip = 0; // where the thumb was taken hold of
	const int most = total - shown > 0 ? total - shown : 0, before = pos;
	const int th = h * shown / total < 24 ? 24 : h * shown / total, room = h - th;
	pos = pos < 0 ? 0 : pos > most ? most : pos;
	int ty = most ? y + pos * room / most : y;
	const bool mine = most && startedIn(x - 3, y - 4, w + 9, h + 8);
	if (mine) {
		if (started) grip = in.ty >= ty && in.ty < ty + th ? in.ty - ty : th / 2;
		ty = in.ty - grip;
		ty = ty < y ? y : ty > y + room ? y + room : ty;
		pos = room ? ((ty - y) * most + room / 2) / room : 0;
	}
	blob(x, y - 1, w, h + 2, 3, pal::ink);
	blob(x + 1, y, w - 2, h, 2, pal::mist);
	blob(x, ty - 1, w, th + 2, 3, pal::ink);
	gfx::rectV(x + 1, ty + 1, w - 2, th - 2, mine ? pal::white : pal::white, mine ? pal::lemon : pal::aqua);
	for (int i = -1; i <= 1; i++) gfx::rect(x + 5, ty + th / 2 + i * 4, w - 10, 2, pal::ink);
	return pos != before;
}
bool fader(int x, int y, int w, int h, int value, int max, Color fill, float level, int* out, int def) {
	bool mine = startedIn(x, y - 5, w, h + 10); // the whole strip, not just the cap
	int before = value;
	if (mine) {
		value = doubled ? def : ((y + h - in.ty) * max + h / 2) / h;
		value = value < 0 ? 0 : value > max ? max : value;
	}
	const int cx = x + w / 2 - 4, ky = y + h - value * h / max;
	for (int i = 0; i <= max; i += 5) gfx::rect(cx - 9, y + h - i * h / max, 19, 1, pal::lilac); // scale marks
	gfx::rect(cx - 3, y - 2, 7, h + 4, pal::ink);
	gfx::rect(cx - 2, y - 1, 5, h + 2, pal::mist);
	if (y + h > ky) gfx::rect(cx - 2, ky, 5, y + h - ky + 1, fill);
	const int mx = x + w - 8, lit = int(level * h * 1.4f);
	gfx::rect(mx, y - 2, 4, h + 4, pal::mist);
	if (lit > 0) gfx::rect(mx, y + h + 2 - (lit > h ? h : lit), 4, lit > h ? h : lit, level > 0.7f ? pal::coral : fill);
	blob(cx - 9, ky - 5, 19, 11, 2, pal::ink);
	gfx::rect(cx - 7, ky - 3, 15, 7, mine ? pal::white : pal::coral);
	gfx::rect(cx - 7, ky, 15, 1, pal::ink);
	*out = value;
	return value != before;
}
static void ring(float x, float y, float w, float h);
void focusRing(float x, float y, float w, float h) { if (!walking) ring(x, y, w, h); } // one at a time
void drawWalk() { if (walking && here.w) ring(here.x, here.y, here.w, here.h); }
bool walkAt(int x, int y) { return walking && here.x == x && here.y == y; }
bool walkOnSlider() { return here.slide; }
static int gap(int a, int an, int b, int bn) { return a + an <= b ? b - a - an : b + bn <= a ? a - b - bn : 0; } // between two stretches
void walkTo(int x, int y) {
	int best = 1 << 30;
	for (int i = 0; i < stopCount[fresh ^ 1]; i++) {
		const Stop& s = stops[fresh ^ 1][i];
		const int dx = gap(s.x, s.w, x, 1), dy = gap(s.y, s.h, y, 1), far = dx * dx + dy * dy;
		if (far < best) { best = far; here = s; }
	}
}
void walk(int dx, int dy, bool press) {
	const Stop* l = stops[fresh ^ 1];
	const int n = stopCount[fresh ^ 1];
	bool there = false;
	for (int i = 0; i < n; i++) there |= l[i] == here;
	if (!there) { walkTo(here.x + here.w / 2, here.y + here.h / 2); press = false; } // it is gone: the closest one, but it isn't what A was meant for
	walking = true;
	walkPress = press;
	if (here.slide && dx) { slideBy = dx; return; }
	if (!dx && !dy) return;
	if (dy) dx = 0;
	int best = 1 << 30;
	Stop to = here;
	for (int i = 0; i < n; i++) {
		const Stop& s = l[i];
		const int ahead = dx ? (dx > 0 ? s.x - here.x - here.w : here.x - s.x - s.w) : dy > 0 ? s.y - here.y - here.h : here.y - s.y - s.h;
		if (ahead < -4 || s == here) continue; // neighbours may touch
		const int side = dx ? gap(s.y, s.h, here.y, here.h) : gap(s.x, s.w, here.x, here.w);
		const int off = dx ? abs(s.y + s.h / 2 - here.y - here.h / 2) : abs(s.x + s.w / 2 - here.x - here.w / 2);
		const int far = (ahead < 0 ? 0 : ahead) * 4 + side * 12 + off;
		if (far < best) { best = far; to = s; }
	}
	here = to;
}
static void ring(float x, float y, float w, float h) {
	int g = 2 + (ticks / 16) % 2; // corner brackets that breathe
	x -= g; y -= g; w += 2 * g; h += 2 * g;
	const int n = 5;
	for (int k = 0; k < 2; k++) {
		Color c = k ? pal::coral : pal::white;
		float e = k ? 0 : 1, t = k ? 2 : 4;
		for (int i = 0; i < 4; i++) {
			bool r = i & 1, b = i & 2;
			gfx::rect((r ? x + w - n : x) - e, (b ? y + h - 2 : y) - e, n + 2 * e, t, c);
			gfx::rect((r ? x + w - 2 : x) - e, (b ? y + h - n : y) - e, t, n + 2 * e, c);
		}
	}
}
}

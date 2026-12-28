// The filter and its drawn sweeps, drum kits, sounds of your own, and what the song does with each part.
#include "app.h"
#include "../platform/audio.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ui;

static constexpr int LANE_X = 9, LANE_Y = 169, LANE_W = 301, LANE_H = 45;

// ---------------------------------------------------------------- the filter, in the SOUND tab
void App::drawFilter() {
	Filter& f = proj.filter[track];
	bool moved = knob(152, 77, 158, "CUTOFF", f.cutoff, pal::aqua, PARAM_MAX);
	moved |= knob(152, 107, 158, "RESONANCE", f.reso, pal::pink, 0);
	if (track != T_DRUMS) moved |= knob(152, 137, 158, "BITE", f.bite, pal::lemon, 0);
	else text(152, 145, "EVERY DRUM GOES THROUGH IT", pal::grey);
	if (moved) soundMoved();
	static const char* const shapes[] = {"RISE", "FALL", "WAVE", "CLEAR"};
	const bool any = pat().swept(track);
	for (int i = 0; i < 4; i++)
		if (button(9 + i * 32, 143, i < 3 ? 29 : 35, 19, i == 3 ? pal::peach : pal::mint, shapes[i], -1, i < 3 || any ? Normal : Dim) && (i < 3 || any)) sweepShape(i);
	drawSweep();
}

// ---------------------------------------------------------------- pump and wobble, in the SOUND tab
void App::drawMove() {
	Motion& m = proj.move[track];
	const bool drums = track == T_DRUMS;
	bool moved = false;
	if (!drums) moved |= knob(152, 77, 158, "PUMP", m.pump, pal::coral, 0);
	else {
		text(152, 77, "PUMP", pal::grey);
		text(152, 89, "THE KICK PUMPS THE OTHERS", pal::grey);
	}
	moved |= knob(152, 107, 158, "WOBBLE", m.wobble, pal::mint, 0);
	if (drums) text(152, 145, "MOVES THE FILTER", pal::grey);
	else {
		text(152, 145, "MOVES", pal::inkSoft);
		for (int i = 0; i < 2; i++)
			if (button(192 + i * 60, 139, 57, 19, m.pitch == i ? pal::lemon : pal::paper, i ? "PITCH" : "FILTER", -1, m.pitch == i ? Selected : Normal) && m.pitch != i) { m.pitch = uint8_t(i); moved = true; }
	}
	text(10, 148, "SPEED", pal::inkSoft);
	const int turn = button(44, 143, 18, 19, pal::lemon, "<", -1, m.rate + 1 < RATES ? Normal : Dim) ? 1 : button(121, 143, 18, 19, pal::lemon, ">", -1, m.rate ? Normal : Dim) ? -1 : 0;
	blob(65, 143, 53, 18, 3, pal::mist);
	textC(92, 148, RATE_NAME[m.rate], pal::ink);
	if (turn && m.rate + turn >= 0 && m.rate + turn < RATES) { m.rate = uint8_t(m.rate + turn); moved = true; }
	if (moved) editedHead();

	// What it does over this bar: the height is the volume, the dots are the kicks and the line is the wobble.
	const int n = bar(), from = step / n * n, h = LANE_H, y0 = LANE_Y, cols = 75;
	blob(LANE_X - 2, y0 - 1, LANE_W + 3, h + 2, 2, pal::ink);
	const uint8_t* kick = pat().drums[KICK];
	const int all = pat().steps();
	const float every = float(proj.rateSteps(m.rate));
	for (int i = 0; i < cols; i++) {
		const float at = float(i) * n / cols;
		float dip = 0;
		for (int back = 0; back < 5; back++) { // the last kick at or before this moment
			const int s = (from + int(at) - back + all) % all;
			if (!kick[s] || proj.drum[KICK].mute || !proj.audible(T_DRUMS)) continue;
			const float t = (at - int(at) + back) / 3.2f;
			if (t < 1) dip = (1 - t * t * (3 - 2 * t)) * (hitLevel(kick[s]) == LEVEL_LOUD ? 1 : hitLevel(kick[s]) == LEVEL_MID ? 0.85f : 0.6f);
			break;
		}
		const int high = 3 + int((h - 14) * (1 - dip * m.pump * 0.095f));
		gfx::rectV(LANE_X + i * 4, y0 + h - 1 - high, 3, high, drums ? pal::inkSoft : TRACK_COLOR[track], pal::violet);
		const float wave = cosf((from + at) / every * 6.2832f), bend = m.pitch && !drums ? sinf((from + at) / every * 6.2832f) : wave - 1;
		if (m.wobble) gfx::rect(LANE_X + i * 4, y0 + (m.pitch && !drums ? h / 2 : 5) - int(bend * m.wobble * (m.pitch && !drums ? 1.6f : 1.55f)), 3, 2, pal::white);
	}
	for (int s = 0; s < n; s++) if (kick[from + s]) blob(LANE_X + s * LANE_W / n, y0 + 1, 5, 5, 1, pal::coral);
	if (now.state != Play::Stopped && now.pattern == view && !now.lead && now.step / n == step / n) gfx::rect(LANE_X + now.step % n * LANE_W / n, y0, 2, h, pal::coral);
	if (!m.pump && !m.wobble) {
		blob(62, y0 + 14, 196, 17, 3, pal::lemon);
		textC(160, y0 + 19, drums ? "RAISE WOBBLE TO MOVE THEM" : "RAISE PUMP OR WOBBLE TO MOVE IT", pal::ink);
	}
}

void App::sweepShape(int kind) {
	editPattern();
	uint8_t* w = pat().sweep[track];
	const int n = pat().steps();
	waves = kind == 2 ? (waves + 1) % 3 : 2;
	const int len = kind == 2 ? waves == 2 ? proj.beatSteps() : waves == 1 && bar() / 2 >= 2 ? bar() / 2 : bar() : n;
	for (int s = 0; s < n; s++) {
		const float at = n > 1 ? float(s) / (n - 1) : 1;
		const float v = kind == 0 ? at : kind == 1 ? 1 - at : 0.5f - 0.5f * cosf((s % len + 0.5f) / len * 6.2832f);
		w[s] = kind == 3 ? 0 : uint8_t(1 + int((0.12f + 0.88f * v) * SWEEP_MAX + 0.5f));
	}
	if (kind == 2) toast(waves == 0 ? "ONE WAVE PER BAR" : waves == 1 ? "TWO WAVES PER BAR" : "ONE WAVE PER BEAT", pal::mint);
}

// The whole pattern at once: draw the movement of the filter with the stylus.
void App::drawSweep() {
	const int n = pat().steps(), x0 = LANE_X, y0 = LANE_Y, h = LANE_H;
	uint8_t* w = pat().sweep[track];
	auto px = [&](int s) { return x0 + s * LANE_W / n; };
	if (startedIn(x0 - 4, y0 - 2, LANE_W + 8, h + 5) && touchHeld()) {
		int s = (touchX() - x0) * n / LANE_W, v = (y0 + h - 2 - touchY()) * SWEEP_MAX / (h - 4);
		s = s < 0 ? 0 : s >= n ? n - 1 : s;
		v = v < 0 ? 0 : v > SWEEP_MAX ? SWEEP_MAX : v;
		if (sweepAt < 0 || touchStarted() || sweepAt >= n) { sweepAt = s; sweepTo = v; }
		const int from = sweepAt, dir = s < from ? -1 : 1, len = abs(s - from);
		for (int i = 0; i <= len; i++) { // no gaps, however fast the stylus is
			const int at = from + i * dir, to = 1 + (len ? sweepTo + (v - sweepTo) * i / len : v);
			if (w[at] != to) { editPattern(); w[at] = uint8_t(to); }
		}
		sweepAt = s;
		sweepTo = v;
	} else sweepAt = -1;

	blob(x0 - 2, y0 - 1, LANE_W + 3, h + 2, 2, pal::ink);
	const int beat = proj.beatSteps(), rest = y0 + h - 2 - proj.filter[track].cutoff * (h - 4) / PARAM_MAX;
	const Color c = TRACK_COLOR[track];
	const bool any = pat().swept(track);
	for (int s = 0; s < n; s++) {
		const int x = px(s), cw = px(s + 1) - x;
		if (s % beat == 0) gfx::rect(x, y0, 1, h, s % bar() ? pal::inkDeep : pal::inkSoft);
		if (w[s]) {
			const int up = (w[s] - 1) * (h - 4) / SWEEP_MAX + 1;
			gfx::rectV(x + 1, y0 + h - 1 - up, cw > 2 ? cw - 1 : cw, up, c, pal::violet);
			gfx::rect(x + 1, y0 + h - 2 - up, cw > 2 ? cw - 1 : cw, 2, pal::white);
		} else gfx::rect(x + 1, rest, cw > 2 ? cw - 1 : cw, 1, pal::grey); // follows the knob
		bool note = false; // where there is something to hear
		if (track == T_DRUMS) for (auto& d : pat().drums) note |= d[s] != 0;
		else for (int i = 0; i < roll().count; i++) note |= roll().notes[i].start == s;
		if (note) gfx::rect(x + 1, y0 + 1, 2, 3, pal::lemon);
	}
	if (now.state != Play::Stopped && now.pattern == view && !now.lead && now.step < n) gfx::rect(px(now.step), y0, 2, h, pal::coral);
	if (!any) {
		blob(72, y0 + 14, 176, 17, 3, pal::lemon);
		textC(160, y0 + 19, "DRAW HERE TO SWEEP IT", pal::ink);
	}
}

// ---------------------------------------------------------------- the filter, played live in JAM
void App::sweepRest() {
	if (liveTrack >= 0) audio::send({Command::Sweep, uint8_t(liveTrack), 0, 0});
	liveTrack = liveSent = liveStep = -1;
}
void App::sweepLive(float cx) { // every frame: left closes it, right opens it, letting go gives it back
	const bool here = scene == Scene::Studio && tab == Tab::Jam && !menuOpen && intro >= 1 && lesson == Lesson::Off;
	const float push = fabsf(cx);
	if (!here || push < (liveTrack < 0 ? 0.22f : 0.12f)) { sweepRest(); return; }
	if (liveTrack != track) sweepRest();
	liveTrack = track;
	const float rest = proj.filter[track].cutoff, far = push > 0.95f ? 1 : (push - 0.12f) / 0.83f;
	const float at = cx < 0 ? rest * (1 - far) : rest + (PARAM_MAX - rest) * far;
	const int to = int(at * 25 + 0.5f);
	if (to != liveSent) audio::send({Command::Sweep, uint8_t(track), uint8_t(liveSent = to), 1});
	if (!recording || jamWait || now.lead || now.state != Play::Playing || now.pattern != view) { liveStep = -1; return; }
	const int n = pat().steps(), s = now.step < n ? now.step : 0;
	const uint8_t v = uint8_t(1 + to * SWEEP_MAX / 250);
	if (jamPass != jamLoops) { remember(view, pat()); jamPass = jamLoops; } // undo takes back one time round
	if (liveStep < 0 || liveStep >= n) liveStep = s;
	while (liveStep != s) pat().sweep[track][liveStep = (liveStep + 1) % n] = v; // a slow frame may skip a step
	pat().sweep[track][s] = v;
	jamSwept = true;
	patDirty = touched();
}

// ---------------------------------------------------------------- drum kits
void App::pickKit(int k) {
	proj.kit = uint8_t(k % KITS);
	editedHead();
	if (quiet()) { flush(); kitBeat = 28; }
}

// ---------------------------------------------------------------- your own sounds
// A line each: nine numbers and the name. Lines that make no sense are left out.
void App::loadSounds() {
	static char text[SOUNDS * 48 + 32];
	soundCount = 0;
	if (!storage::readSounds(text, sizeof text)) return;
	for (char* line = strtok(text, "\r\n"); line && soundCount < SOUNDS; line = strtok(nullptr, "\r\n")) {
		int v[9], at = 0;
		if (sscanf(line, "%d %d %d %d %d %d %d %d %d %n", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, &at) != 9 || !at) continue;
		bool ok = v[0] >= 0 && v[0] < PRESETS && v[1] >= 0 && v[1] < WAVE_COUNT;
		for (int i = 2; i < 9; i++) ok &= v[i] >= 0 && v[i] <= PARAM_MAX;
		char name[NAME_LEN + 1];
		tidyName(line + at, name);
		if (!ok || !name[0]) continue;
		MySound& s = sounds[soundCount++];
		snprintf(s.name, sizeof s.name, "%.*s", LABEL_LEN, name);
		s.sound = {uint8_t(v[0]), uint8_t(v[1]), uint8_t(v[2]), uint8_t(v[3]), uint8_t(v[4]), uint8_t(v[5])};
		s.filter = {uint8_t(v[6]), uint8_t(v[7]), uint8_t(v[8])};
	}
}
bool App::writeSounds() {
	static char text[SOUNDS * 48 + 32];
	int n = snprintf(text, sizeof text, "Chip Wave sounds\n");
	for (int i = 0; i < soundCount; i++) {
		const SynthSound& s = sounds[i].sound;
		const Filter& f = sounds[i].filter;
		n += snprintf(text + n, sizeof text - n, "%d %d %d %d %d %d %d %d %d %s\n", s.kind, s.wave, s.attack, s.release, s.pluck, s.vibrato, f.cutoff, f.reso, f.bite, sounds[i].name);
	}
	return storage::writeSounds(text);
}
void App::saveSound(const char* name) {
	if (track == T_DRUMS) return;
	char clean[LABEL_LEN + 1];
	snprintf(clean, sizeof clean, "%.*s", LABEL_LEN, name);
	for (int n = strlen(clean); n && clean[n - 1] == ' ';) clean[--n] = 0;
	int at = 0;
	while (at < soundCount && strcmp(sounds[at].name, clean)) at++;
	if (at >= SOUNDS) { toast("ALL 16 ARE USED. DELETE ONE FIRST", pal::peach); return; }
	const bool had = at < soundCount;
	MySound& s = sounds[at];
	strcpy(s.name, clean);
	s.sound = proj.synth[track - 1];
	s.filter = proj.filter[track];
	if (!had) soundCount++;
	memset(proj.label[track - 1], 0, sizeof proj.label[0]);
	strcpy(proj.label[track - 1], clean);
	editedHead();
	focus = at;
	if (!writeSounds()) toast("NO SD CARD - KEPT UNTIL YOU QUIT", pal::peach);
	else toast(had ? "SOUND UPDATED!" : "SOUND SAVED FOR EVERY SONG!", pal::mint);
}
void App::pickSound(int i) {
	const MySound own = sounds[i];
	pickPreset(own.sound.kind, &own);
}

// ---------------------------------------------------------------- one part of the song
void App::partToggle(int what) { // a track, or 9 to 11: fade in, fade out, fill
	proj.arrange();
	proj.part[songCursor] ^= uint16_t(1 << what);
	editedHead();
}
void App::partTurn(int by) {
	const int n = proj.slots();
	songCursor = (songCursor + by + n) % n;
	if (songCursor / 8 < songScroll) songScroll = songCursor / 8;
	if (songCursor / 8 > songScroll + 3) songScroll = songCursor / 8 - 3;
	selectPattern(proj.slot(songCursor));
}
void App::partKeys(uint32_t down, int dx, int dy) {
	if (down & key::L) partTurn(-1);
	if (down & key::R) partTurn(1);
	if (!dx && !dy) return;
	int to = focus + dx + dy * 3;
	if (to >= proj.tracks() && to < TRACKS) to = dy > 0 ? TRACKS + to % 3 : dy < 0 ? to : focus < TRACKS ? TRACKS : proj.tracks() - 1; // over the gap
	if (to >= proj.tracks() && to < TRACKS) to = proj.tracks() - 1;
	if (to >= 0 && to < TRACKS + 3) focus = to;
}
void App::drawPart() {
	const bool act = activate, f = keysLast;
	activate = false;
	if (songCursor >= proj.slots()) songCursor = proj.slots() - 1; // still drawn while sliding away
	const int bits = proj.partOf(songCursor), p = proj.slot(songCursor);
	char b[48];
	card(6, 5, 308, 26, patternColor(p), pal::violet);
	snprintf(b, sizeof b, "PART %d OF %d", songCursor + 1, proj.slots());
	textC(160, 11, b, pal::ink, 2);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	text(16, 46, "TRACKS THAT PLAY HERE", pal::inkSoft);
	snprintf(b, sizeof b, "PATTERN %d", p + 1);
	text(304 - textW(b), 46, b, pal::ink);
	for (int t = 0; t < proj.tracks(); t++) {
		const int x = 14 + t % 3 * 99, y = 57 + t / 3 * 24;
		const bool on = !(bits >> t & 1);
		if (button(x, y, 94, 20, on ? TRACK_COLOR[t] : pal::mist, trackName(t), -1, on ? Normal : Dim, f && focus == t) || (act && focus == t)) { focus = t; partToggle(t); }
	}
	text(16, 134, "HOW IT PLAYS", pal::inkSoft);
	static const char* const names[] = {"FADE IN", "FADE OUT", "DRUM FILL"};
	for (int i = 0; i < 3; i++) {
		const int x = 14 + i * 99, y = 145, k = TRACKS + i;
		const bool on = bits >> k & 1;
		const bool hit = button(x, y, 94, 32, on ? pal::lemon : pal::paper, nullptr, -1, on ? Selected : Normal, f && focus == k);
		const int sink = startedIn(x, y, 94, 32) ? 2 : 0;
		textC(x + 47, y + 20 + sink, names[i], pal::ink);
		for (int s = 0; s < 14; s++) { // a picture of it
			const int up = i == 0 ? 1 + s * 10 / 13 : i == 1 ? 11 - s * 10 / 13 : s < 7 ? s % 4 ? 2 : 7 : 3 + (s - 7) * 8 / 6;
			gfx::rect(x + 20 + s * 4, y + 16 - up + sink, 3, up, on ? pal::coral : pal::inkSoft);
		}
		if (hit || (act && focus == k)) { focus = k; partToggle(k); }
	}
	textC(160, 186, bits & PART_FILL ? "THE FILL LEADS INTO THE NEXT PART" : "ONLY THIS PART CHANGES, NOT THE PATTERN", pal::grey);
	if (button(6, 208, 34, 25, pal::aqua, "<")) partTurn(-1);
	if (button(44, 208, 34, 25, pal::aqua, ">")) partTurn(1);
	if (button(84, 208, 112, 25, pal::coral, "PLAY HERE", S_PLAY)) playSongFrom(songCursor);
	if (button(202, 208, 112, 25, pal::mint, "DONE", S_CHECK)) closePage();
}

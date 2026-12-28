// The JAM tab: drum pads or a piano to play live, recorded into the pattern while it loops.
//
// Time is counted in steps since the recording began, running on through every loop. A note is
// written only once its place in the pattern has been passed, so it is never heard twice:
// once from the player's finger and again from the sequencer.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ui;

static constexpr int PAD_X = 8, PAD_Y = 98, PAD_W = 304, PAD_H = 117;
static const uint32_t PLAY_KEYS[12] = {key::Left, key::Down, key::Up, key::Right, key::Y, key::B, key::X, key::A, key::L, key::R, key::ZL, key::ZR};
static const char* const PLAY_NAMES[12] = {"<", "V", "^", ">", "Y", "B", "X", "A", "L", "R", "ZL", "ZR"};

// ---------------------------------------------------------------- time
float App::jamTime() { // what is being heard, in steps; negative during the count-in
	const float at = now.phase / 256.0f - (BLOCK - now.played) * proj.bpm / (SAMPLE_RATE * 15.0f);
	return now.lead ? at - now.lead : jamLoops * pat().steps() + now.step + at;
}
static int lineNear(float t, int grid, int bar, int steps, bool lean) { // grid lines are counted from each bar line
	if (t < 0) return 0;
	const int at = int(t), from = at - at % steps + at % steps / bar * bar;
	const int a = int(t - from) / grid * grid, b = a + grid < bar ? a + grid : bar;
	// 8ths are played far more often than the 16ths between them, so they reach a little further.
	const float half = !lean || grid > 1 ? 0.5f : a % 2 ? 0.42f : 0.58f;
	return from + (t - from - a < (b - a) * half ? a : b);
}
// Nobody taps exactly on the beat, but everyone is early or late by about as much each time. This finds how much: the
// shift that brings the last hits closest to the grid, with 8ths likelier than the 16ths between them. Judging them
// together, from scratch, means one stray hit can't lead it astray.
void App::jamLearn(float t) {
	const float perMs = proj.bpm / 15000.0f;
	const int at = int(t) % pat().steps() % bar();
	hits[hitCount++ % HITS] = {at % 2 + t - int(t), perMs};
	float best = 1e9f;
	const int n = hitCount < HITS ? hitCount : HITS;
	for (int shift = -70; shift <= 75; shift += 5) {
		const float odd = (shift - 10) / 35.0f; // most people come a little early
		float cost = odd * odd;
		for (int i = 0; i < n; i++) {
			const float x = hits[i].at + shift * hits[i].perMs + 2, line = floorf(x + 0.5f), off = (x - line) / hits[i].perMs / 18;
			const float far = off * off;
			cost += (far < 6 ? far : 6) + (int(line) % 2 ? 0.8f : 0);
		}
		if (cost < best) { best = cost; jamFeel = shift; }
	}
}
// The step a player meant, judged by their habit and by how far off the note just before was.
int App::jamPlace(float t, int what) {
	const int grid = 1 << jamGrid, steps = pat().steps();
	const float perMs = proj.bpm / 15000.0f, since = t - jamLastAt;
	if (t < 0 && t < -0.5f * grid - 0.5f) return -1; // still counting in
	if (jamLastLine >= 0 && since >= 0 && since < 35 * perMs && since < 0.45f && what != jamLastWhat) return jamLastLine; // fingers of one chord
	if (t >= 0) jamLearn(t);
	const float drift = jamLastLine >= 0 && since < 8 ? jamMiss * 0.25f : 0;
	const float meant = t + jamFeel * perMs + drift;
	int line = lineNear(meant, grid, bar(), steps, true);
	if (line == jamLastLine && what == jamLastWhat && since > 0.5f * grid) line = lineNear(line + grid + 0.01f, grid, bar(), steps, false); // two hits are never one
	float miss = lineNear(meant, 1, bar(), steps, false) - meant; // positive: early
	if (t < 0) miss = 0;
	jamMiss = drift + miss;
	jamLastAt = t;
	jamLastLine = line;
	jamLastWhat = what;
	return line;
}

// ---------------------------------------------------------------- recording
void App::jamRecord() {
	if (recording) { jamStop(); return; }
	if (!audio::ok()) { playPause(); return; }
	flush();
	recording = true;
	jamTaken = jamLoops = 0;
	jamSwept = false;
	jamPass = jamLastLine = -1;
	jamWait = 0;
	jamSeen = now.step;
	audio::send({Command::SetMetronome, uint8_t(metronome || jamClick)});
	if (now.state == Play::Playing && !now.song && now.pattern == view && !now.lead) return; // join in right where it is
	songMode = false;
	jamWait = 60;
	audio::send({Command::CountIn, uint8_t(view)});
}
void App::jamStop() { // the music plays on
	if (!recording) return;
	jamSettle();
	recording = false;
	audio::send({Command::SetMetronome, uint8_t(metronome)});
	if (now.lead || jamWait) { audioStop(); return; }
	char b[48];
	snprintf(b, sizeof b, jamTaken == 1 ? "GOT IT! 1 NOTE RECORDED" : "GOT IT! %d NOTES RECORDED", jamTaken);
	if (jamTaken) toast(b, pal::mint);
	else if (jamSwept) toast("GOT IT! SWEEP RECORDED", pal::mint);
}
void App::jamSettle() { // lets every finger go and writes down what is still waiting
	for (Finger& f : fingers) jamUp(f);
	for (int i = 0; i < takeCount; i++) jamWrite(takes[i]);
	takeCount = 0;
}
void App::jamForget() { // undone before it was even written
	takeCount = 0;
	jamPass = -1;
	liveStep = -1;
	for (Finger& f : fingers) f.start = -1;
}
void App::jamWrite(const Take& t) {
	const int steps = pat().steps(), pass = t.start / steps, at = t.start % steps;
	if (pass != jamPass) { remember(view, pat()); jamPass = pass; } // undo takes back one time round
	const bool ok = t.drum || roll().add({uint8_t(at), t.what, uint8_t(at + t.len > steps ? steps - at : t.len), t.level, t.slide});
	if (t.drum) pat().drums[t.what][at] = t.level;
	patDirty = touched();
	if (ok) jamTaken++;
	else toast("THIS PATTERN IS FULL", pal::peach);
}
void App::jamKeep(Finger& f) { // the finger's note is complete
	if (f.start < 0) return;
	const int steps = pat().steps(), end = (f.start / steps + 1) * steps;
	int len = int(jamTime() + jamFeel * proj.bpm / 15000.0f + 0.6f) - f.start; // fingers leave a little before the end
	if (len > end - f.start) len = end - f.start; // notes don't cross the end of the pattern
	if (takeCount == TAKES) { jamWrite(takes[0]); memmove(takes, takes + 1, --takeCount * sizeof(Take)); }
	takes[takeCount++] = {f.start, len < 1 ? 1 : len, f.what, f.level, f.slide, track == T_DRUMS};
	f.start = -1;
}

// ---------------------------------------------------------------- playing
void App::jamDown(Finger& f, int what, int loud, bool slide) {
	jamUp(f);
	const bool rolling = recording && !jamWait && now.state == Play::Playing;
	f.on = true;
	f.what = uint8_t(what);
	f.level = uint8_t(loud);
	f.slide = slide;
	f.start = rolling ? jamPlace(jamTime(), what) : -1;
	if (track == T_DRUMS) {
		flush();
		audio::send({Command::HitDrum, uint8_t(what), uint8_t(loud)});
		jamKeep(f); // drums have no length
		return;
	}
	flush();
	audio::send({Command::HoldNote, uint8_t(track - 1), uint8_t(what), uint8_t(loud | slide << 2)});
}
void App::jamUp(Finger& f) {
	if (!f.on) return;
	f.on = false;
	if (track == T_DRUMS) return;
	audio::send({Command::LetGo, uint8_t(track - 1), f.what});
	jamKeep(f);
}

void App::updateJam() { // once per frame, wherever the user is
	const bool here = scene == Scene::Studio && tab == Tab::Jam;
	if (here != jamQuick) {
		audio::quick(jamQuick = here);
		if (!here && jamTaken && scene == Scene::Studio && track != T_DRUMS) { buildRows(); frameNotes(); } // show what was played
		jamTaken = 0;
	}
	followTake();
	if (here && !menuOpen && intro >= 1) jamTouch();
}
void App::followTake() {
	if (scene != Scene::Studio || menuOpen || tab != Tab::Jam) {
		if (recording) jamStop();
		else jamSettle();
		return;
	}
	if (!recording) return;
	if (jamWait) { // until the count-in is heard
		if (now.lead) { jamWait = 0; jamSeen = 0; }
		else if (!--jamWait) jamStop();
		return;
	}
	if (now.state != Play::Playing || now.song || now.pattern != view) { jamStop(); return; }
	if (now.lead) return;
	if (now.step < jamSeen) jamLoops++;
	jamSeen = now.step;
	const float t = jamTime();
	const int steps = pat().steps();
	for (Finger& f : fingers) if (f.on && f.start >= 0 && t >= (f.start / steps + 1) * steps) jamKeep(f); // held past the end: it rings on
	int left = 0;
	for (int i = 0; i < takeCount; i++) {
		if (t >= takes[i].start) jamWrite(takes[i]);
		else takes[left++] = takes[i];
	}
	takeCount = left;
}

// Ten keys, left to right, and the black ones between them. Folded to a key, only its notes.
void App::jamPiano(int (&white)[10], int (&black)[10]) {
	const bool folded = proj.scale && proj.fold;
	int p = low() / 12 * 12 + (folded ? proj.root : 0);
	if (p < NOTE_MIN) p += 12;
	for (int i = 0; i < 10; i++) {
		while (folded ? !proj.inScale(p) : isBlackKey(p)) p++;
		white[i] = p <= NOTE_MAX ? p : -1;
		black[i] = !folded && isBlackKey(p + 1) && p + 1 <= NOTE_MAX ? p + 1 : -1;
		p++;
	}
}
void App::jamOctave(int by) {
	const int to = low() / 12 * 12 + by * 12;
	if (to < NOTE_MIN || to > NOTE_MAX - 23) return;
	low() = to;
}
// Where a pad or key is touched sets how loud it is: the top is soft, the bottom loud.
static int loudAt(int y, int top, int h) {
	const int third = (y - top) * 3 / h;
	return third < 1 ? LEVEL_SOFT : third > 1 ? LEVEL_LOUD : LEVEL_MID;
}
// Handled before anything is drawn, so a pad doesn't have to wait for the screen. One finger at a time on this
// screen, so sliding from key to key plays them all.
void App::jamTouch() {
	const bool on = touchHeld() && startedIn(PAD_X, PAD_Y, PAD_W, PAD_H) && touchX() >= PAD_X && touchX() < PAD_X + PAD_W && touchY() >= PAD_Y && touchY() < PAD_Y + PAD_H;
	Finger& f = fingers[0];
	if (!on) { jamUp(f); return; }
	int hit = -1, loud = LEVEL_MID;
	if (track == T_DRUMS) {
		const int col = (touchX() - PAD_X) / 76, row = (touchY() - PAD_Y) / 39;
		hit = DRUM_ROWS[row * 4 + col];
		loud = loudAt(touchY(), PAD_Y + row * 39, 39);
	} else {
		int white[10], black[10];
		jamPiano(white, black);
		hit = white[(touchX() - PAD_X) * 10 / PAD_W];
		loud = loudAt(touchY(), PAD_Y, PAD_H);
		for (int i = 0; i < 10; i++)
			if (black[i] >= 0 && touchY() < PAD_Y + 68 && abs(touchX() - (PAD_X + (i + 1) * PAD_W / 10)) < 11) { hit = black[i]; loud = loudAt(touchY(), PAD_Y, 68); }
	}
	if (hit < 0) jamUp(f);
	else if (!f.on || f.what != hit) jamDown(f, hit, loud, jamSlide && f.on);
}
void App::jamKeys(uint32_t down, uint32_t heldKeys) {
	if (down & key::Start) jamRecord();
	if (down & key::Select) { jamStop(); jamSettle(); tab = Tab::Edit; return; }
	int white[10], black[10];
	const bool drums = track == T_DRUMS;
	const int loud = liveTrack >= 0 ? LEVEL_MID : heldKeys & key::PadUp ? LEVEL_SOFT : heldKeys & key::PadDown ? LEVEL_LOUD : LEVEL_MID; // up and down, like on the pads
	if (!drums) {
		if (down & key::ZL) jamOctave(-1);
		if (down & key::ZR) jamOctave(1);
		jamPiano(white, black);
	}
	for (int i = 0; i < (drums ? DRUMS : 10); i++) {
		Finger& f = fingers[1 + i];
		if (f.on && !(heldKeys & PLAY_KEYS[i])) jamUp(f);
		const int what = drums ? DRUM_ROWS[i] : white[i];
		if ((down & PLAY_KEYS[i]) && what >= 0) jamDown(f, what, loud, false);
	}
}

// ---------------------------------------------------------------- picture
void App::drawJam() {
	const bool drums = track == T_DRUMS, ready = recording && (jamWait || now.lead);
	char b[24];
	// --- the strip: record, click, grid, loudness, octave
	const bool lit = recording && !ready && ticks / 20 % 2;
	if (button(8, 56, 66, 22, recording ? lit ? pal::white : pal::coral : pal::pink, nullptr, -1, recording ? Selected : Normal)) jamRecord();
	const int sink = startedIn(8, 56, 66, 22) ? 2 : 0;
	if (recording) gfx::rect(17, 62 + sink, 9, 9, pal::ink);
	else { blob(16, 61 + sink, 11, 11, 3, pal::ink); blob(18, 63 + sink, 7, 7, 2, pal::coral); }
	text(33, 63 + sink, ready ? "READY?" : recording ? "STOP" : "REC", pal::ink);
	if (button(79, 56, 48, 22, jamClick ? pal::mint : pal::paper, "CLICK", -1, jamClick ? Selected : Normal)) {
		jamClick ^= 1;
		audio::send({Command::SetMetronome, uint8_t(metronome || (recording && jamClick))});
		toast(jamClick ? "CLICKS WHILE RECORDING" : "NO CLICKS WHILE RECORDING", pal::mint);
	}
	static const char* const grids[] = {"1/16", "1/8", "1/4"};
	snprintf(b, sizeof b, "SNAP %s", grids[jamGrid]);
	if (button(131, 56, 66, 22, pal::aqua, b)) jamGrid = (jamGrid + 1) % 3;
	int white[10], black[10];
	if (!drums) {
		if (button(201, 56, 40, 22, jamSlide ? pal::lemon : pal::paper, "SLIDE", -1, jamSlide ? Selected : Normal)) {
			jamSlide ^= 1;
			toast(jamSlide ? "DRAG ACROSS THE KEYS TO SLIDE" : "EVERY KEY STARTS FRESH", pal::mint);
		}
		if (button(245, 56, 20, 22, pal::paper, "<")) jamOctave(-1);
		if (button(292, 56, 20, 22, pal::paper, ">")) jamOctave(1);
		jamPiano(white, black);
		snprintf(b, sizeof b, "%s%d", noteLetter(white[0]), noteOctave(white[0]));
		textC(278.5f, 64, b, pal::ink);
	} else if (recording && !ready) {
		snprintf(b, sizeof b, "ROUND %d", jamLoops + 1);
		textC(278, 64, b, pal::coral);
	}
	// --- the loop: one box per beat, what is in it, and where the music is
	const int steps = pat().steps(), beat = proj.beatSteps(), w = 304;
	for (int s = 0; s < steps; s += beat) {
		const int x = 8 + s * w / steps, e = 8 + (s + beat > steps ? steps : s + beat) * w / steps;
		gfx::rect(x, 82, e - x - 1, 12, s % bar() ? pal::mist : pal::lilac);
	}
	for (int s = 0; s < steps; s++) {
		bool any = false;
		if (drums) for (int d = 0; d < DRUMS; d++) any |= pat().drums[d][s] != 0;
		else for (int i = 0; i < roll().count; i++) any |= roll().notes[i].start == s;
		if (any) gfx::rect(9 + s * w / steps, 85, 3, 6, drums ? pal::coral : TRACK_COLOR[track]);
	}
	const bool playing = now.state == Play::Playing, here = playing && !now.lead && now.pattern == view;
	if (here) gfx::rect(7 + (now.step + now.phase / 256.0f) * w / steps, 80, 3, 16, recording ? pal::coral : pal::ink);

	// --- pads or piano. The dots show how loud each part of them is
	auto dots = [](int x, int y, int h, Color c, const Finger* f) {
		for (int i = 0; i < 3; i++) {
			const bool lit = f && f->level == i + 1;
			const int size = i + 1 + lit;
			gfx::rect(x - size / 2, y + h * (2 * i + 1) / 6 - size / 2, size, size, lit ? pal::ink : c);
		}
	};
	auto finger = [&](int what) -> const Finger* {
		for (const Finger& f : fingers) if (f.on && f.what == what) return &f;
		return nullptr;
	};
	if (drums) {
		for (int i = 0; i < DRUMS; i++) {
			const int d = DRUM_ROWS[i], x = PAD_X + i % 4 * 76, y = PAD_Y + i / 4 * 39;
			const Finger* f = finger(d);
			const float glow = flash[d] > (f ? 0.7f : 0) ? flash[d] : f ? 0.7f : 0;
			blob(x + 1, y + 3, 74, 35, 4, pal::inkSoft);
			blob(x + 1, y + (f ? 2 : 0), 74, 35, 4, pal::ink);
			blob(x + 3, y + (f ? 4 : 2), 70, 31, 3, scenery::mix(DRUM_COLOR[d], pal::white, glow));
			textC(x + 36, y + 14 + (f ? 2 : 0), DRUM_NAME[d], pal::ink);
			text(x + 7, y + 6 + (f ? 2 : 0), PLAY_NAMES[i], pal::inkSoft);
			dots(x + 67, y + (f ? 4 : 2), 31, pal::inkSoft, f);
		}
		return;
	}
	auto sounding = [&](int p) { return finger(p) || (here && roll().at(now.step, p) >= 0); };
	blob(PAD_X - 2, PAD_Y - 1, w + 3, PAD_H + 2, 2, pal::ink);
	for (int i = 0; i < 10; i++) {
		const int x = PAD_X + i * w / 10, kw = PAD_X + (i + 1) * w / 10 - x - 1, p = white[i];
		if (p < 0) { gfx::rect(x, PAD_Y, kw, PAD_H, pal::mist); continue; }
		const bool on = sounding(p), root = proj.scale && p % 12 == proj.root;
		gfx::rect(x, PAD_Y, kw, PAD_H - (on ? 0 : 3), on ? TRACK_COLOR[track] : root ? pal::lemon : pal::white);
		if (!on) gfx::rect(x, PAD_Y + PAD_H - 3, kw, 3, pal::lilac);
		textC(x + kw / 2.0f, PAD_Y + 79, noteLetter(p), pal::ink);
		textC(x + kw / 2.0f, PAD_Y + 105, PLAY_NAMES[i], pal::grey);
		dots(x + kw / 2, PAD_Y, PAD_H - 3, pal::lilac, finger(p));
	}
	for (int i = 0; i < 10; i++) {
		if (black[i] < 0) continue;
		const int x = PAD_X + (i + 1) * w / 10 - 11;
		const bool on = sounding(black[i]);
		gfx::rect(x, PAD_Y, 21, 68, pal::ink);
		gfx::rect(x + 2, PAD_Y, 17, on ? 65 : 62, on ? TRACK_COLOR[track] : pal::inkSoft);
		dots(x + 10, PAD_Y, 62, pal::lilac, finger(black[i]));
	}
}

// Over the top screen's waveform: the count-in, as big as it gets.
void App::drawCountIn() {
	if (!recording || (!now.lead && !jamWait)) return;
	const int beat = proj.beatSteps(), left = now.lead ? (now.lead + beat - 1) / beat : bar() / beat;
	const int into = now.lead ? (beat - (now.lead - 1) % beat - 1) : 0;
	char b[8];
	snprintf(b, sizeof b, "%d", left);
	const int size = into == 0 ? 8 : 7;
	textOutlined(166 - textW(b, size) / 2, 74 - size * 7 / 2, b, pal::lemon, pal::coral, pal::white, pal::violet, size);
}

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

static constexpr int PAD_X = 8, PAD_Y = 98, PAD_H = 117;
static const uint32_t PLAY_KEYS[12] = {key::Left, key::Down, key::Up, key::Right, key::Y, key::B, key::X, key::A, key::L, key::R, key::ZL, key::ZR};
static const char* const PLAY_NAMES[12] = {"<", "V", "^", ">", "Y", "B", "X", "A", "L", "R", "ZL", "ZR"};

// ---------------------------------------------------------------- time
float App::jamTime() { // where the music is, in steps; negative during the count-in
	const float in = now.phase / 256.0f - proj.bpm * 0.001f; // what is touched now was meant about 15 ms ago
	return now.lead ? in - now.lead : jamLoops * pat().steps() + now.step + in;
}
int App::jamSnap(float t, int grid) { // nearest grid line, counted from each bar line; -1 = too early to count
	if (t < 0) return t > -0.25f - grid * 0.5f ? 0 : -1;
	const int at = int(t), len = bar(), from = at - at % pat().steps() + at % pat().steps() / len * len;
	const int line = int((t - from) / grid + 0.5f) * grid;
	return from + (line < len ? line : len);
}

// ---------------------------------------------------------------- recording
void App::jamRecord() {
	if (recording) { jamStop(); return; }
	if (!audio::ok()) { playPause(); return; }
	flush();
	recording = true;
	jamTaken = jamLoops = 0;
	jamPass = -1;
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
}
void App::jamSettle() { // lets every finger go and writes down what is still waiting
	for (Finger& f : fingers) jamUp(f);
	for (int i = 0; i < takeCount; i++) jamWrite(takes[i]);
	takeCount = 0;
}
void App::jamForget() { // undone before it was even written
	takeCount = 0;
	jamPass = -1;
	for (Finger& f : fingers) f.start = -1;
}
void App::jamWrite(const Take& t) {
	const int steps = pat().steps(), pass = t.start / steps, at = t.start % steps;
	if (pass != jamPass) { remember(view, pat()); jamPass = pass; } // undo takes back one time round
	const bool ok = t.drum || roll().add({uint8_t(at), t.what, uint8_t(at + t.len > steps ? steps - at : t.len), t.level});
	if (t.drum) pat().drums[t.what][at] = t.level;
	patDirty = touched();
	if (ok) jamTaken++;
	else toast("THIS PATTERN IS FULL", pal::peach);
}
void App::jamKeep(Finger& f) { // the finger's note is complete
	if (f.start < 0) return;
	const int steps = pat().steps(), end = (f.start / steps + 1) * steps;
	int len = jamSnap(jamTime(), 1) - f.start;
	if (len > end - f.start) len = end - f.start; // notes don't cross the end of the pattern
	if (takeCount == TAKES) { jamWrite(takes[0]); memmove(takes, takes + 1, --takeCount * sizeof(Take)); }
	takes[takeCount++] = {f.start, len < 1 ? 1 : len, f.what, uint8_t(level), track == T_DRUMS};
	f.start = -1;
}

// ---------------------------------------------------------------- playing
void App::jamDown(Finger& f, int what) {
	jamUp(f);
	const bool rolling = recording && !jamWait && now.state == Play::Playing;
	f.on = true;
	f.what = uint8_t(what);
	f.start = rolling ? jamSnap(jamTime(), 1 << jamGrid) : -1;
	if (track == T_DRUMS) {
		hearDrum(what);
		jamKeep(f); // drums have no length
		return;
	}
	flush();
	audio::send({Command::HoldNote, uint8_t(track - 1), uint8_t(what), uint8_t(level)});
}
void App::jamUp(Finger& f) {
	if (!f.on) return;
	f.on = false;
	if (track == T_DRUMS) return;
	audio::send({Command::LetGo, uint8_t(track - 1), f.what});
	jamKeep(f);
}

void App::updateJam() { // once per frame, wherever the user is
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
void App::jamKeys(uint32_t down, uint32_t heldKeys) {
	if (down & key::Start) jamRecord();
	if (down & key::Select) { jamStop(); jamSettle(); tab = Tab::Edit; return; }
	int white[10], black[10];
	const bool drums = track == T_DRUMS;
	if (!drums) {
		if (down & key::ZL) jamOctave(-1);
		if (down & key::ZR) jamOctave(1);
		jamPiano(white, black);
	}
	for (int i = 0; i < (drums ? DRUMS : 10); i++) {
		Finger& f = fingers[1 + i];
		if (f.on && !(heldKeys & PLAY_KEYS[i])) jamUp(f);
		const int what = drums ? DRUM_ROWS[i] : white[i];
		if ((down & PLAY_KEYS[i]) && what >= 0) jamDown(f, what);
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
	static const char* const loud[] = {"SOFT", "MID", "LOUD"};
	if (button(201, 56, 40, 22, pal::lemon, loud[level - 1])) level = level % 3 + 1;
	int white[10], black[10];
	if (!drums) {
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

	// --- pads or piano. One finger at a time on this screen, so sliding from key to key plays them all
	const bool touching = startedIn(PAD_X, PAD_Y, w, PAD_H) && touchHeld() && touchX() >= PAD_X && touchX() < PAD_X + w && touchY() >= PAD_Y && touchY() < PAD_Y + PAD_H;
	int hit = -1;
	if (drums) {
		for (int i = 0; i < DRUMS; i++) {
			const int d = DRUM_ROWS[i], x = PAD_X + i % 4 * 76, y = PAD_Y + i / 4 * 39;
			if (touching && touchX() >= x && touchX() < x + 76 && touchY() >= y && touchY() < y + 39) hit = d;
			const bool down = hit == d || fingers[1 + i].on;
			const float glow = flash[d] > (down ? 0.7f : 0) ? flash[d] : down ? 0.7f : 0;
			blob(x + 1, y + 3, 74, 35, 4, pal::inkSoft);
			blob(x + 1, y + (down ? 2 : 0), 74, 35, 4, pal::ink);
			blob(x + 3, y + (down ? 4 : 2), 70, 31, 3, scenery::mix(DRUM_COLOR[d], pal::white, glow));
			textC(x + 38, y + 14 + (down ? 2 : 0), DRUM_NAME[d], pal::ink);
			text(x + 7, y + 6 + (down ? 2 : 0), PLAY_NAMES[i], pal::inkSoft);
		}
	} else {
		auto sounding = [&](int p) {
			for (const Finger& f : fingers) if (f.on && f.what == p) return true;
			return here && roll().at(now.step, p) >= 0;
		};
		if (touching) {
			const int k = (touchX() - PAD_X) * 10 / w;
			hit = white[k];
			for (int i = 0; i < 10; i++) if (black[i] >= 0 && touchY() < PAD_Y + 68 && abs(touchX() - (PAD_X + (i + 1) * w / 10)) < 11) hit = black[i];
		}
		blob(PAD_X - 2, PAD_Y - 1, w + 3, PAD_H + 2, 2, pal::ink);
		for (int i = 0; i < 10; i++) {
			const int x = PAD_X + i * w / 10, kw = PAD_X + (i + 1) * w / 10 - x - 1, p = white[i];
			if (p < 0) { gfx::rect(x, PAD_Y, kw, PAD_H, pal::mist); continue; }
			const bool on = sounding(p), root = proj.scale && p % 12 == proj.root;
			gfx::rect(x, PAD_Y, kw, PAD_H - (on ? 0 : 3), on ? TRACK_COLOR[track] : root ? pal::lemon : pal::white);
			if (!on) gfx::rect(x, PAD_Y + PAD_H - 3, kw, 3, pal::lilac);
			textC(x + kw / 2.0f, PAD_Y + 90, noteLetter(p), pal::ink);
			textC(x + kw / 2.0f, PAD_Y + 103, PLAY_NAMES[i], pal::grey);
		}
		for (int i = 0; i < 10; i++) {
			if (black[i] < 0) continue;
			const int x = PAD_X + (i + 1) * w / 10 - 11;
			const bool on = sounding(black[i]);
			gfx::rect(x, PAD_Y, 21, 68, pal::ink);
			gfx::rect(x + 2, PAD_Y, 17, on ? 65 : 62, on ? TRACK_COLOR[track] : pal::inkSoft);
		}
	}
	Finger& f = fingers[0];
	if (hit < 0) jamUp(f);
	else if (!f.on || f.what != hit) jamDown(f, hit);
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

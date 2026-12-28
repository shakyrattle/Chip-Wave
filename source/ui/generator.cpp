// The chord and beat generator page.
#include "app.h"
#include "../platform/audio.h"
#include <cstdio>
#include <cstring>

using namespace ui;

void App::openGenerator() {
	if (held.mode != Grab::None) drop();
	genBase = pat();
	genPlaying = false;
	genBars = pat().bars;
	openMenu(Page::Generate);
	if (track != T_DRUMS) {
		// Low instruments get a bass line; the progression stays, so it matches the chords made before.
		const bool low = PRESET[proj.synth[track - 1].kind].low < 45;
		if (low) chordGen.voices = 1;
		else if (chordGen.voices == 1) chordGen.voices = 3;
		bool fresh = true;
		for (const NoteList& l : pat().synth) fresh &= !l.count;
		if (fresh && genBars * chordGen.perBar < 4) genBars = 4 / chordGen.perBar; // room for all four chords, unless other notes already set the length
	}
	regenerate();
}
void App::regenerate() {
	pat() = genBase;
	pat().setBars(genBars);
	clampView();
	if (track == T_DRUMS) drumGen.apply(pat(), proj);
	else {
		chordGen.useKey(proj);
		chordGen.apply(pat(), track - 1, proj);
	}
	patDirty = true;
	idle = 0;
}
void App::rollDice() {
	drumGen.seed = drumGen.seed * 31 + ticks;
	if (track != T_DRUMS) {
		if (chordGen.locked == 15) toast("ALL FOUR CHORDS ARE LOCKED", pal::peach);
		chordGen.useKey(proj);
		chordGen.roll(ticks);
	}
	regenerate();
}
void App::playChord(int i) {
	uint8_t pitches[4][4];
	flush();
	chordGen.voice(PRESET[proj.synth[track - 1].kind].low + 7, pitches);
	for (int k = 0; k < chordGen.voices; k++) hearNote(pitches[i][k]);
}
void App::rerollChord(int i) {
	chordGen.rollOne(i, ticks);
	regenerate();
	if (now.state != Play::Playing) playChord(i);
}
void App::listen() {
	if (!audio::ok()) { playPause(); return; }
	if (now.state == Play::Playing) { audioStop(); return; }
	flush();
	audio::send({Command::Stop});
	audio::send({Command::PlayPattern, uint8_t(view)});
	genPlaying = true;
}
void App::closeGenerator(bool keep) {
	if (genPlaying && (songMode || !keep)) audioStop();
	genPlaying = false;
	menuOpen = false;
	patDirty = true;
	if (!keep) {
		pat() = genBase;
		clampView();
		return;
	}
	remember(view, genBase); // one undo step brings back what was there
	touched();
	if (page == Page::Vary) { toast("VARIATION KEPT!", pal::mint); return; }
	if (track != T_DRUMS) { frameNotes(); buildRows(); showPitch(); }
	toast(track == T_DRUMS ? "NEW BEAT ADDED!" : "NEW NOTES ADDED!", pal::mint);
}

void App::generatorKeys(uint32_t down, int dx, int dy) {
	if (down & key::A) { closeGenerator(true); return; }
	if (down & key::X) rollDice();
	if (down & key::Y) listen();
	const bool drums = track == T_DRUMS;
	const int rowsHere = drums ? 4 : 6;
	focus = (focus + dy + rowsHere) % rowsHere;
	if (!drums && focus == 3 && chordGen.rhythm < FIRST_ARP) focus += dy < 0 ? -1 : 1; // speed is only for arpeggios
	if (!dx) return;
	auto turn = [&](uint8_t& v, int n) { v = (v + dx + n) % n; };
	if (focus == (drums ? 2 : 4)) genBars = (genBars - 1 + dx + MAX_BARS) % MAX_BARS + 1;
	else if (drums) {
		if (focus == 0) turn(drumGen.style, STYLES);
		else if (focus == 1) {
			int e = drumGen.energy + dx;
			drumGen.energy = e < 0 ? 0 : e > 10 ? 10 : e;
		} else drumGen.fill = !drumGen.fill;
	} else if (focus == 0) {
		turn(chordGen.mood, MOODS);
		rollDice();
	} else if (focus == 1) turn(chordGen.rhythm, RHYTHMS);
	else if (focus == 2) {
		const int v = chordGen.voices;
		chordGen.voices = dx > 0 ? (v == 1 ? 3 : v == 3 ? 4 : 1) : (v == 1 ? 4 : v == 3 ? 1 : 3);
	} else if (focus == 3) chordGen.speed = dx > 0 ? (chordGen.speed > 1 ? chordGen.speed / 2 : 4) : (chordGen.speed < 4 ? chordGen.speed * 2 : 1);
	else chordGen.perBar = 3 - chordGen.perBar;
	regenerate();
}

void App::drawGenerator() {
	const bool drums = track == T_DRUMS, f = keysLast;
	bool changed = false;
	char b[48];
	const int titleW = drums ? 308 : 200;
	if (lesson == Lesson::Off) card(6, 5, titleW, 26, pal::mint, pal::violet);
	if (lesson == Lesson::Off) textC(6 + titleW / 2, 11, drums ? "BEAT GENERATOR" : chordGen.voices == 1 ? "BASS GENERATOR" : "CHORD GENERATOR", pal::ink, 2);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	const int h = drums ? 19 : 17;
	auto choice = [&](int x, int y, int w, const char* label, bool sel, int row) {
		bool hit = button(x, y, w, h, sel ? pal::lemon : pal::paper, label, -1, sel ? Selected : Normal, f && focus == row && sel);
		return hit && !sel;
	};
	auto barChoice = [&](int y, int row, int left, int stride) {
		text(14, y + h / 2 - 3, "BARS", pal::inkSoft);
		for (int i = 1; i <= MAX_BARS; i++) {
			snprintf(b, sizeof b, "%d", i);
			if (choice(left + (i - 1) * stride, y, stride - 2, b, genBars == i, row)) { genBars = i; changed = true; }
		}
	};

	if (drums) {
		for (int i = 0; i < STYLES; i++)
			if (choice(13 + i % 4 * 74, 43 + i / 4 * 23, 71, STYLE_NAME[i], drumGen.style == i, 0)) { drumGen.style = i; changed = true; }
		int v;
		text(14, 95, "ENERGY", pal::inkSoft);
		if (slider(61, 94, 242, drumGen.energy, 10, pal::pink, &v, 5)) { drumGen.energy = v; changed = true; }
		if (f && focus == 1) focusRing(57, 90, 250, 17);
		if (button(198, 109, 109, 19, drumGen.fill ? pal::lemon : pal::paper, drumGen.fill ? "ENDING FILL ON" : "ENDING FILL OFF", -1, drumGen.fill ? Selected : Normal, f && focus == 3)) {
			drumGen.fill = !drumGen.fill;
			changed = true;
		}
		barChoice(109, 2, 55, 33);
		// the whole beat, one line per drum
		const int steps = pat().steps();
		auto px = [&](int s) { return 14 + s * 292 / steps; };
		for (int s = 0; s < steps; s += proj.beatSteps()) {
			if (s / proj.beatSteps() % 2 == 0) {
				const int end = s + proj.beatSteps() < steps ? s + proj.beatSteps() : steps;
				gfx::rect(px(s), 133, px(end) - px(s), 64, pal::mist);
			}
			if (s % bar() == 0 && s) gfx::rect(px(s) - 1, 133, 1, 64, pal::violet);
		}
		if (now.state == Play::Playing && now.pattern == view && now.step < steps) gfx::rect(px(now.step), 133, px(now.step + 1) - px(now.step), 64, pal::lilac);
		for (int d = 0; d < DRUMS; d++)
			for (int s = 0; s < steps; s++)
				if (const int l = hitLevel(pat().drums[d][s])) {
					const int w = px(s + 1) - px(s) - 1;
					gfx::rect(px(s), 135 + drumLine(d) * 5, w > 1 ? w : 1, 4, l == LEVEL_SOFT ? pal::violet : l == LEVEL_MID ? pal::inkSoft : pal::coral);
				}
	} else {
		// the progression: tap a chord to swap it for the next one in the key
		uint8_t tones[4];
		snprintf(b, sizeof b, "KEY: %s %.6s", noteLetter(chordGen.root), SCALE[chordGen.scale].name);
		if (button(212, 5, 102, 25, proj.scale ? pal::lemon : pal::paper, b)) { page = Page::Key; focus = 0; keyFromGen = true; return; }
		const bool live = now.state == Play::Playing && now.pattern == view;
		const int half = (bar() / proj.beatSteps() + 1) / 2 * proj.beatSteps();
		const int current = live ? (now.step / bar() * chordGen.perBar + (chordGen.perBar == 2 && now.step % bar() >= half)) % 4 : -1;
		for (int i = 0; i < 4; i++) { // tap to hear; below, another chord for this spot, and a lock against ROLL
			const int x = 13 + i * 74;
			const bool used = i < genBars * chordGen.perBar; // a short pattern ends before the later chords
			const bool lock = chordGen.locked >> i & 1;
			if (button(x, 41, 71, 33, current == i ? pal::white : patternColor(chordGen.degree[i]), nullptr, -1, !used ? Dim : current == i ? Selected : Normal)) playChord(i);
			const int sink = startedIn(x, 41, 71, 33) ? 2 : 0;
			chordGen.tones(i, tones);
			textC(x + 36, 44 + sink, noteLetter(chordGen.root + tones[0]), used ? pal::ink : pal::grey, 2);
			textC(x + 36, 62 + sink, chordGen.quality(i), used ? pal::ink : pal::grey);
			if (button(x, 76, 34, 17, pal::aqua, nullptr, S_REPEAT, lock ? Dim : Normal) && !lock) rerollChord(i);
			if (button(x + 37, 76, 34, 17, lock ? pal::lemon : pal::paper, nullptr, S_LOCK, lock ? Selected : Normal)) chordGen.locked ^= 1 << i;
		}
		text(14, 101, "MOOD", pal::inkSoft);
		for (int i = 0; i < MOODS; i++)
			if (choice(50 + i * 43, 96, 41, MOOD_NAME[i], chordGen.mood == i, 0)) {
				chordGen.mood = i;
				chordGen.useKey(proj);
				chordGen.roll(ticks);
				changed = true;
			}
		text(12, 122, "RHYTHM", pal::inkSoft);
		for (int i = 0; i < RHYTHMS; i++)
			if (choice(50 + i % 6 * 43, 117 + i / 6 * 19, 41, RHYTHM_NAME[i], chordGen.rhythm == i, 1)) { chordGen.rhythm = i; changed = true; }
		static const char* const names[] = {"BASS", "TRIAD", "7TH"};
		static const uint8_t counts[] = {1, 3, 4};
		text(14, 163, "NOTES", pal::inkSoft);
		for (int i = 0; i < 3; i++)
			if (choice(50 + i * 43, 158, 41, names[i], chordGen.voices == counts[i], 2)) { chordGen.voices = counts[i]; changed = true; }
		if (chordGen.rhythm >= FIRST_ARP) {
			static const char* const speeds[] = {"1/4", "1/8", "1/16"};
			text(186, 163, "SPEED", pal::inkSoft);
			for (int i = 0; i < 3; i++)
				if (choice(220 + i * 29, 158, 28, speeds[i], chordGen.speed == 4 >> i, 3)) { chordGen.speed = 4 >> i; changed = true; }
		}
		barChoice(179, 4, 50, 32);
		text(186, 184, "PER BAR", pal::inkSoft);
		for (int i = 1; i <= 2; i++)
			if (choice(239 + (i - 1) * 34, 179, 33, i == 1 ? "1" : "2", chordGen.perBar == i, 5)) { chordGen.perBar = i; changed = true; }
	}

	if (button(6, 208, 70, 25, pal::paper, "CANCEL")) { closePage(); return; }
	if (button(82, 208, 74, 25, pal::aqua, "ROLL", S_REPEAT)) { rollDice(); changed = false; }
	const bool on = now.state == Play::Playing;
	if (button(162, 208, 74, 25, on ? pal::pink : pal::coral, on ? "STOP" : "LISTEN", on ? S_STOP : S_PLAY)) listen();
	if (changed) regenerate();
	if (button(242, 208, 72, 25, pal::mint, "KEEP", S_CHECK)) closeGenerator(true);
}

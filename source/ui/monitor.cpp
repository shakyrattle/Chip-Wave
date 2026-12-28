// Top screen of the studio: the monitor.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cstdio>
#include <cstring>

using namespace ui;

void App::drawMonitor() {
	char b[64];
	backdrop(400);
	bool isPlaying = now.state == Play::Playing;
	const bool rec = recording, ready = rec && (now.lead || jamWait);

	// --- header
	scenery::logo(10, 9, 2);
	card(126, 4, 184, 24, pal::paper, pal::pink);
	snprintf(b, sizeof b, "%s%s", proj.name, dirty ? "*" : "");
	textC(218, 12, b, pal::ink);
	bool audioOk = audio::ok(), paused = now.state == Play::Paused;
	card(316, 4, 78, 24, !audioOk ? pal::peach : ready ? pal::lemon : rec ? ticks / 20 % 2 ? pal::coral : pal::pink : isPlaying ? pal::mint : paused ? pal::lemon : pal::paper, pal::lilac);
	if (audioOk) icon(isPlaying ? S_PLAY : paused ? S_PAUSE : S_STOP, 328, 15.5f, isPlaying && now.step % 4 == 0 ? pal::coral : pal::ink);
	textC(audioOk ? 361 : 355, 12, !audioOk ? "NO SOUND" : ready ? "READY?" : rec ? "ON AIR" : isPlaying ? "PLAYING" : paused ? "PAUSED" : "STOPPED", pal::ink);

	// --- visualiser and track meters
	blob(8, 37, 388, 78, 5, pal::violet);
	blob(6, 34, 388, 78, 5, pal::ink);
	drawScope(14, 38, 304, 70, 76);
	drawCountIn();
	if (liveTrack >= 0) { // the Circle Pad is sweeping
		blob(14, 92, 148, 14, 3, pal::inkDeep);
		text(20, 96, "FILTER", pal::lemon);
		gfx::rect(62, 97, 94, 5, pal::ink);
		gfx::rectH(62, 97, liveSent * 94 / 250, 5, pal::violet, pal::lemon);
	}
	const int gap = 68 / proj.tracks(), mw = gap - (gap > 12 ? 4 : 2);
	for (int t = 0; t < proj.tracks(); t++) {
		int x = 322 + t * gap, lit = int(meter[t] * 13 + 0.5f);
		for (int i = 0; i < 9; i++) gfx::rect(x, 93 - i * 6, mw, 4, i < lit ? TRACK_COLOR[t] : pal::inkDeep);
		char n[2] = {trackName(t)[0], 0};
		textC(x + mw / 2.0f, 101, n, t == track ? pal::white : pal::grey);
	}
	if (proj.scale) {
		snprintf(b, sizeof b, "%s %s", noteLetter(proj.root), SCALE[proj.scale].name);
		gfx::rect(12, 37, textW(b) + 5, 12, pal::ink); // keeps loud waves off the text
		text(14, 40, b, pal::lilac);
	}

	if (lesson != Lesson::Off) { drawCoach(); return; }

	// --- readouts
	card(6, 118, 64, 78, pal::paper, pal::aqua);
	textC(38, 125, "TEMPO", pal::inkSoft);
	snprintf(b, sizeof b, "%d", proj.bpm);
	textC(39, 143, b, pal::aqua, 3);
	textC(38, 142, b, pal::ink, 3);
	snprintf(b, sizeof b, proj.swing ? "%d/%d SWING" : "%d/%d", METER[proj.meter].beats, METER[proj.meter].unit);
	if (textW(b) > 52) b[strlen(b) - 3] = 0; // "12/8 SW"
	textC(38, 178, b, pal::inkSoft);

	card(76, 118, 64, 78, pal::paper, pal::lemon);
	textC(108, 125, "PATTERN", pal::inkSoft);
	snprintf(b, sizeof b, "%d", view + 1);
	textC(109, 143, b, pal::lemon, 3);
	textC(108, 142, b, pal::ink, 3);
	if (isPlaying && now.pattern != view) {
		snprintf(b, sizeof b, "%d NOW", now.pattern + 1);
		textC(108, 178, b, pal::coral);
	} else {
		snprintf(b, sizeof b, "OF %d", proj.patternCount);
		textC(108, 178, b, pal::inkSoft);
	}

	card(146, 118, 74, 78, pal::paper, pal::pink);
	textC(183, 125, "BAR.BEAT", pal::inkSoft);
	const int len = bar(), beat = proj.beatSteps(), inBar = now.step % len;
	int barNo = now.step / len;
	if (now.song && now.state != Play::Stopped) barNo += proj.barsBefore(now.slot);
	snprintf(b, sizeof b, "%d.%d", barNo + 1, inBar / beat + 1);
	int sc = strlen(b) > 3 ? 2 : 3;
	textC(184, 146 - sc, b, pal::pink, sc);
	textC(183, 145 - sc, b, pal::ink, sc);
	for (int s = 0; s < len; s++) {
		bool lit = now.state != Play::Stopped && s <= inBar;
		int x = 152 + s * 63 / len, w = 152 + (s + 1) * 63 / len - x - 1;
		gfx::rect(x, s % beat ? 170 : 168, w, s % beat ? 5 : 7, lit ? pal::coral : pal::mist);
	}
	if (songMode) {
		snprintf(b, sizeof b, "PART %d/%d", now.slot + 1, proj.slots());
		textC(183, 181, b, pal::inkSoft);
	} else textC(183, 181, "LOOP", pal::inkSoft);

	card(226, 118, 168, 78, pal::paper, pal::mint);
	drawOverview(230, 123, 160, 66);

	// --- advice from Blip
	blob(48, 204, 346, 28, 4, pal::ink);
	blob(49, 205, 344, 26, 3, pal::paper);
	gfx::rect(44, 216, 5, 4, pal::ink);
	gfx::rect(45, 217, 5, 2, pal::paper);
	text(56, 214, "BLIP:", pal::coral);
	text(90, 214, hint(b, sizeof b), pal::ink);
	scenery::chip(5, 200 - (bounce ? 2 : 0), 2, bounce, ticks % 220 < 8);
}

// Real samples from the block being heard, aligned to a rising edge so the wave holds still.
void App::drawScope(int x, int y, int w, int h, int cols) {
	int at = 0, mid = y + h / 2, half = h / 2 - 1, cw = w / cols, stride = (BLOCK - 104) / cols;
	for (int i = 1; i < 104; i++)
		if (now.scope[i - 1] < 0 && now.scope[i] >= 0) { at = i; break; }
	for (int c = 0; c < cols; c++) {
		int s = now.scope[at + c * stride] * (half * 5 / 3) / 32768;
		s = s > half ? half : s < -half ? -half : s;
		int px = x + c * cw, g = ghost[c]; // previous frame, as phosphor afterglow
		if (g) gfx::rect(px, g > 0 ? mid - g : mid, cw - 1, g > 0 ? g : -g, pal::inkSoft);
		gfx::rect(px, s > 0 ? mid - s : mid, cw - 1, (s > 0 ? s : -s) + 1, scenery::sunset(c / float(cols - 1)));
		ghost[c] = s ? s : g * 3 / 4;
	}
}

// The whole pattern at a glance: drum lanes on top, every melodic track below.
void App::drawOverview(int x, int y, int w, int h) {
	int steps = pat().steps(), bars = pat().bars;
	auto px = [&](int s) { return x + s * w / steps; };
	const int beats = bar() / proj.beatSteps(), beat = proj.beatSteps();
	int page = step / bar();
	gfx::rect(px(page * bar()), y - 2, w / bars, h + 4, bars > 1 ? rgb(0xF1ECFD) : pal::paper);
	for (int b = 0; b < bars * beats; b++) gfx::rect(px(b * beat), y, 1, h, b % beats ? pal::mist : pal::lilac);
	if (now.state != Play::Stopped && now.pattern == view) gfx::rect(px(now.step), y - 2, px(1) - x > 2 ? px(1) - x : 2, h + 4, pal::pink);
	int dw = px(1) - x - 1;
	if (dw < 2) dw = 2;
	bool drumsOn = proj.audible(T_DRUMS);
	for (int d = 0; d < DRUMS; d++)
		for (int s = 0; s < steps; s++)
			if (pat().drums[d][s]) gfx::rect(px(s), y + drumLine(d) * 3, dw, 2, drumsOn && !proj.drum[d].mute ? (d == HAT || d == OPEN_HAT ? pal::peach : pal::coral) : pal::mist);
	int ny = y + 39, nh = h - 40;
	gfx::rect(x, ny - 2, w, 1, pal::lilac);
	int lo = NOTE_MAX, hi = NOTE_MIN;
	for (auto& l : pat().synth)
		for (int i = 0; i < l.count; i++) {
			if (l.notes[i].pitch < lo) lo = l.notes[i].pitch;
			if (l.notes[i].pitch > hi) hi = l.notes[i].pitch;
		}
	if (hi - lo < 12) hi = lo + 12;
	for (int t = 0; t < proj.synths; t++)
		for (int i = 0; i < pat().synth[t].count; i++) {
			const Note& n = pat().synth[t].notes[i];
			int a = px(n.start), b = px(n.start + n.len);
			gfx::rect(a, ny + (hi - n.pitch) * (nh - 2) / (hi - lo), b - a > 2 ? b - a - 1 : 2, 2, proj.audible(t + 1) ? TRACK_COLOR[t + 1] : pal::mist);
		}
	if (pat().empty()) {
		blob(x + 26, y + 24, 108, 17, 3, pal::lemon);
		textC(x + 80, y + 29, "NOTHING HERE YET", pal::ink);
	}
}

const char* App::hint(char* b, int size) {
	if (toastTime) return toastMsg;
	if (!audio::ok()) return "SOUND CAN'T START. SEE HELP, THEN FIX IT.";
	if (menuOpen) switch (page) {
		case Page::Main: return cardOk ? "SAVE OFTEN, SLEEP WELL!" : "NO SD CARD. MUSIC LASTS UNTIL YOU QUIT.";
		case Page::Load:
		case Page::Details:
		case Page::Export: break; // these have the top screen to themselves
		case Page::Timing: return "SWING MAKES A BEAT LEAN BACK AND GROOVE.";
		case Page::Share: return "SONGS ARE MORE FUN WITH FRIENDS!";
		case Page::Transpose: return "SING ALONG! FIND THE HEIGHT THAT FITS.";
		case Page::Generate: return track != T_DRUMS && !keysLast ? (ticks / 300 % 2 ? "LOCK THE CHORDS YOU LOVE, THEN ROLL." : "TAP A CHORD TO HEAR IT.") : "X ROLLS THE DICE, Y PLAYS, A KEEPS IT.";
		case Page::Vary: return "X ROLLS THE DICE, Y PLAYS, A KEEPS IT.";
		case Page::Key: return proj.scale ? "EVERY NOTE IN THE KEY WILL SOUND RIGHT!" : "NO KEY: USE ANY NOTE YOU LIKE.";
		case Page::Part: return "FILLS LEAD IN, FADES EASE OUT. LAYER IT UP!";
		case Page::Instruments: return erasing ? "BE SURE! THIS ONE HAS NO UNDO." : bank ? "YOUR SOUNDS, READY FOR EVERY SONG!" : adding ? "PICK A NEW FRIEND FOR THE BAND!" : "SAME NOTES, NEW SOUND. TRY A FEW!";
		case Page::Help: break; // it has the top screen to itself
		case Page::Confirm: return "NO RUSH, TAKE A SECOND TO DECIDE.";
		case Page::Patterns: return "COPY A PATTERN TO MAKE A VARIATION OF IT.";
	}
	if (tab == Tab::Edit && selecting) {
		if (chosen.count && ticks / 240 % 2) { snprintf(b, size, "%d %s CHOSEN.", chosen.count, selNames(chosen.count)); return b; }
		if (keysLast) return !chosen.count ? "HOLD Y AND USE THE D-PAD TO DRAW A BOX." : ticks / 480 % 2 ? "HOLD A: X COPIES, Y PASTES, B DELETES." : "HOLD A AND USE THE D-PAD TO MOVE IT.";
		return !chosen.count ? "DRAW A BOX AROUND WHAT YOU WANT." : ticks / 480 % 2 ? "VARY CHANGES IT A LITTLE. TRY IT!" : "DRAG IT TO MOVE IT, OR COPY AND PASTE.";
	}
	if (held.mode != Grab::None || (tab == Tab::Edit && track != T_DRUMS && !keysLast && touchHeld())) {
		int i = roll().at(step, pitch());
		snprintf(b, size, "%s%d%s", noteLetter(pitch()), noteOctave(pitch()), i >= 0 ? "" : " ");
		if (i >= 0) snprintf(b, size, "%s%d, %d STEP%s LONG", noteLetter(pitch()), noteOctave(pitch()), roll().notes[i].len, roll().notes[i].len == 1 ? "" : "S");
		return b;
	}
	if (!settings.tips) {
		int notes = 0;
		for (auto& l : pat().synth) notes += l.count;
		snprintf(b, size, "PATTERN %d: %d BAR%s, %d NOTE%s", view + 1, pat().bars, pat().bars == 1 ? "" : "S", notes, notes == 1 ? "" : "S");
		return b;
	}
	int turn = ticks / 420;
	switch (tab) {
	case Tab::Mixer: return turn % 4 == 3 ? "NO STYLUS? HOLD X TO REACH EVERY SLIDER." : turn % 3 == 2 ? "D-PAD PICKS A TRACK AND SETS ITS VOLUME." : turn % 3 ? "THE TOP SLIDERS PAN FROM LEFT TO RIGHT." : "THE BLUE SLIDERS SEND A TRACK TO THE ECHO!";
	case Tab::Song: return turn % 3 == 2 ? "EDIT PART MUTES TRACKS, FADES AND FILLS." : turn % 3 ? "HOLD A PART, THEN DRAG IT TO MOVE IT." : "LINE UP PATTERNS TO BUILD A WHOLE SONG!";
	case Tab::Sound: if (soundView == MOVE) return track == T_DRUMS ? "PICK ANOTHER TRACK TO MAKE IT PUMP." : turn % 3 == 2 ? "A SLOW PITCH WOBBLE SOUNDS LIKE OLD TAPE." : turn % 3 ? "WOBBLE FOLLOWS THE BEAT. PICK ITS SPEED." : "PUMP MAKES ROOM FOR EVERY KICK!";
		if (soundView == FILTER) return turn % 3 == 2 ? "IN JAM, THE CIRCLE PAD SWEEPS THE FILTER!" : turn % 3 ? "TAP WAVE AGAIN FOR A FASTER WOBBLE." : "DRAW IN THE BOX TO OPEN AND CLOSE THE SOUND.";
		return track == T_DRUMS ? turn % 2 ? "TRY ANOTHER KIT! YOUR BEAT STAYS THE SAME." : "TONE CHANGES THE PITCH, DECAY THE LENGTH." : turn % 3 == 2 ? "OCTAVE MOVES THE NOTES YOU ALREADY HAVE." : turn % 2 ? "MORE PLUCK MAKES NOTES SHORT AND BOUNCY." : "LONG ATTACK AND RELEASE SOUND DREAMY.";
	case Tab::Jam: {
		if (recording) return now.lead || jamWait ? "HERE WE GO! COME IN ON THE NEXT BAR." : turn % 2 ? "KEEP GOING! EVERY ROUND ADDS MORE." : "OOPS? UNDO TAKES BACK THE LAST ROUND.";
		static const char* drumTips[] = {"SWEEP THE FILTER WITH THE CIRCLE PAD!", "PLAY THE PADS, OR USE ALL THE BUTTONS!", "START RECORDS. SELECT GOES BACK TO EDIT.", "HIT A PAD LOW FOR LOUD, HIGH FOR SOFT."};
		static const char* keyTips[] = {"PUSH THE CIRCLE PAD LEFT TO SWEEP THE FILTER!", "PRESS A KEY LOW FOR LOUD, HIGH FOR SOFT.", "START RECORDS. SELECT GOES BACK TO EDIT.", "TURN ON SLIDE, THEN DRAG ACROSS THE KEYS.", "SET A KEY AND NO NOTE CAN SOUND WRONG!"};
		return track == T_DRUMS ? drumTips[turn % 4] : keyTips[turn % 5];
	}
	case Tab::Edit: break;
	}
	if (track == T_DRUMS) {
		if (pat().empty()) return "FRESH PATTERN! TAP A STEP TO DROP A BEAT.";
		if (hitOpen) return turn % 2 ? "A LATE SNARE FEELS LAZY, AN EARLY ONE HURRIES." : "ROLLS MAKE HATS RATTLE. X3 IS TRAP STYLE!";
		static const char* tips[] = {"HOLD A STEP FOR ROLLS AND TIMING!", "DRAG ALONG A ROW TO PAINT LOTS OF STEPS.", "TAP + BAR TO MAKE THIS PATTERN LONGER.",
			"TAP THE TEMPO FOR SWING AND TIME SIGNATURE.", "OOPS? THE CURLED ARROWS UNDO AND REDO.",
			"SELECT LETS YOU MOVE AND COPY MANY AT ONCE.", "HOLD X TO REACH EVERY BUTTON WITH THE D-PAD."};
		return tips[turn % 7];
	}
	static const char* tips[] = {"TAP TO ADD A NOTE, DRAG SIDEWAYS TO STRETCH IT.", "TAP A NOTE TO REMOVE IT, DRAG IT TO MOVE IT.",
		"TAP KEY TO SHOW ONLY NOTES THAT FIT TOGETHER.", "NEED AN IDEA? TAP GEN AND I'LL HELP!", "HOLD A AND USE THE D-PAD TO SHAPE A NOTE.", "SLIDE BENDS A NOTE IN FROM THE ONE BEFORE.",
		"THE DOTTED BOX LETS YOU COPY MANY NOTES.", "HOLD X TO REACH EVERY BUTTON WITH THE D-PAD."};
	return tips[turn % 8];
}

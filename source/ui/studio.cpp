// Bottom screen of the studio: transport, editors, sound, mixer and song arrangement.
#include "app.h"
#include "../platform/audio.h"
#include <cstdio>
#include <cstring>

using namespace ui;

static constexpr int PANEL_Y = 51, PANEL_H = 168;
static constexpr int DRUM_X = 53, ROWS_Y = 60, DRUM_Y = 57, DRUM_ROW = 12, CELL_H = 11;
static constexpr int ROLL_X = 28, ROLL_ROW = 10;

// Drum cells and note columns are sized so one bar of any time signature fills the panel.
static int barLen = 16, beatLen = 4, cellPitch = 16, CELL_W = 14, ROLL_W = 18;
static void measure(const ProjectHead& p) {
	barLen = p.barSteps();
	beatLen = p.beatSteps();
	cellPitch = (264 - (barLen - 1) / beatLen * 2) / barLen;
	CELL_W = cellPitch - 2;
	ROLL_W = 288 / barLen;
}
static int cellX(int s) { return DRUM_X + s * cellPitch + s / beatLen * 2; }

Box App::drumCell(int d, int s) const { return {cellX(s), DRUM_Y + drumLine(d) * DRUM_ROW, CELL_W, CELL_H}; }
Box App::rollCell(int p, int s, int len) const { return {ROLL_X + s * ROLL_W, ROWS_Y + (bottomRow() + ROLL_ROWS - 1 - rowOf(p)) * ROLL_ROW, len * ROLL_W, ROLL_ROW}; }

static void panel() {
	blob(2, PANEL_Y, 316, PANEL_H, 4, pal::ink);
	blob(4, PANEL_Y + 2, 312, PANEL_H - 4, 2, pal::paper);
}

void App::drawStudio() {
	measure(proj);
	if (tab != Tab::Edit || track != T_DRUMS || (lesson != Lesson::Off && lesson != Lesson::Hold && lesson != Lesson::Roll)) hitOpen = false;
	if (tab != Tab::Edit || lesson != Lesson::Off) { if (selecting) selStop(); }
	else if (selecting) { if (touchStarted() && selKeys) selDrop(); selCheck(); }
	if (hitOpen) ui::enable(false); // only the pop-up answers
	if (tab != Tab::Song) songPress = songDrag = -1;
	drawHeader();
	switch (tab) {
	case Tab::Jam: drawTracks(); panel(); drawJam(); break;
	case Tab::Edit:
		drawTracks();
		panel();
		track == T_DRUMS ? drawDrums() : drawRoll();
		drawTools();
		break;
	case Tab::Sound: drawTracks(); panel(); drawSound(); break;
	case Tab::Mixer: drawMixer(); break;
	case Tab::Song: panel(); drawSong(); break;
	}
	static const char* names[] = {"JAM", "EDIT", "SOUND", "MIXER", "SONG"};
	static const int icons[] = {S_KICK, S_PENCIL, S_LEAD, S_MIXER, S_SONG};
	for (int i = 0; i < 5; i++) {
		bool sel = int(tab) == i;
		if (button(2 + i * 64, 221, 60, 16, sel ? pal::lemon : pal::paper, names[i], icons[i], sel ? Selected : Normal) && !sel) tab = Tab(i);
	}
	if (!hitOpen) return;
	ui::enable(!menuOpen && intro >= 1);
	drawHit();
}

void App::drawHeader() {
	bool isPlaying = now.state == Play::Playing;
	if (button(3, 3, 34, 26, isPlaying ? pal::pink : pal::coral, nullptr, isPlaying ? S_PAUSE : S_PLAY)) playPause();
	if (lesson != Lesson::Off) { drawLessonBar(); return; }
	if (button(39, 3, 22, 26, pal::paper, nullptr, S_STOP)) stop();
	if (button(63, 3, 38, 26, songMode ? pal::mint : pal::paper, songMode ? "SONG" : "LOOP", -1, songMode ? Selected : Normal)) {
		setSongMode(!songMode);
		toast(songMode ? "PLAYS THE WHOLE SONG" : "LOOPS THIS PATTERN", pal::mint);
	}

	// tempo, time signature, swing and metronome all live behind this one
	char b[16];
	const bool open = button(105, 3, 50, 26, pal::aqua, nullptr);
	const int sink = startedIn(105, 3, 50, 26) ? 2 : 0;
	snprintf(b, sizeof b, "%d BPM", proj.bpm);
	textC(130.5f, 8 + sink, b, pal::ink);
	snprintf(b, sizeof b, "%d/%d", METER[proj.meter].beats, METER[proj.meter].unit);
	textC(130.5f, 18 + sink, b, pal::ink);
	if (metronome) gfx::rect(147, 19 + sink, 4, 4, isPlaying && now.step % bar() % proj.beatSteps() == 0 ? pal::white : pal::coral);
	if (open) openMenu(Page::Timing);

	int n = proj.patternCount;
	if (button(159, 3, 18, 26, pal::paper, "<", -1, view ? Normal : Dim) && view) selectPattern(view - 1);
	bool waiting = isPlaying && !now.song && now.queued != now.pattern && ticks / 8 % 2;
	snprintf(b, sizeof b, "%d", view + 1);
	if (button(179, 3, 26, 26, waiting ? pal::white : patternColor(view), b)) openMenu(Page::Patterns);
	bool last = view == n - 1;
	if (button(207, 3, 18, 26, pal::paper, last ? "+" : ">")) last ? addPattern(false) : selectPattern(view + 1);

	if (button(229, 3, 26, 26, pal::paper, nullptr, S_UNDO, historyCount ? Normal : Dim)) undo();
	if (button(257, 3, 26, 26, pal::paper, nullptr, S_REDO, redoCount ? Normal : Dim)) redo();
	if (button(288, 3, 29, 26, pal::paper, nullptr, S_MENU)) openMenu(Page::Main);
}

void App::drawTracks() {
	// The selected track shows its whole name; the others share what is left.
	const int n = proj.tracks();
	const bool more = proj.synths < SYNTHS;
	int rest = (316 - 56 - (more ? 20 : 0)) / (n - 1) - 2;
	if (rest > 54) rest = 54;
	int x = 3;
	for (int t = 0; t < n; t++) {
		bool sel = t == track, off = !proj.audible(t);
		int w = sel ? 54 : rest;
		char name[16];
		snprintf(name, sizeof name, "%s", trackName(t));
		int fit = (w - 3) / 6;
		if (fit < int(strlen(name))) {
			char last = name[strlen(name) - 1];
			name[fit] = 0;
			if (last >= '2' && last <= '9' && fit > 1) name[fit - 1] = last; // keep the number of a twin
		}
		if (button(x, 33, w, 14, sel ? TRACK_COLOR[t] : off ? pal::mist : pal::paper, name, -1, sel ? Selected : Normal)) selectTrack(t);
		if (!sel) gfx::rect(x + 4, 44, w - 8, 1, off ? pal::grey : TRACK_COLOR[t]);
		x += w + 2;
	}
	if (more && button(x, 33, 18, 14, pal::paper, "+")) { adding = true; openMenu(Page::Instruments); }
}

// ---------------------------------------------------------------- drum steps
void App::drawDrums() {
	bool live = now.state != Play::Stopped && now.pattern == view && now.step / bar() == step / bar();
	int page = step / bar() * bar(), col = step % bar(), head = now.step % bar();
	if (live) {
		gfx::rect(cellX(head) - 1, 53, CELL_W + 2, 144, pal::lilac);
		gfx::rect(cellX(head) + 2, 55, CELL_W - 4, 2, pal::coral);
	}
	for (int s = 0; s < barLen; s += beatLen) gfx::rect(cellX(s), 55, 3, 2, pal::inkSoft);

	auto erase = [&] { // takes away the filled step that was touched
		if (eraseTick && ticks - eraseTick <= 2 && lesson != Lesson::Hold) setDrum(paintRow, step, LEVEL_OFF);
		eraseTick = 0;
	};
	if (touchHeld()) { // tap a step, or drag along a row to paint
		int x = touchX(), y = touchY(), row = y >= DRUM_Y - 2 ? (y - DRUM_Y) / DRUM_ROW : -1, hit = -1;
		row = row < 0 || row >= DRUMS ? -1 : DRUM_ROWS[row]; // from screen line to drum
		for (int s = 0; s < barLen; s++)
			if (x >= cellX(s) - 1 && x < cellX(s) + CELL_W + 1) hit = s;
		if (touchStarted()) {
			paint = -1;
			if (selecting && row >= 0 && x < DRUM_X - 2) { drumRow = row; selBox(page, drumLine(row), page + barLen - 1, drumLine(row)); } // the whole row
			else if (selecting) { if (row >= 0 && hit >= 0) { drumRow = row; selTouch(page + hit, drumLine(row)); } }
			else if (row >= 0 && x < DRUM_X - 2) { drumRow = row; hearDrum(row); }
			else if (row >= 0 && hit >= 0) {
				drumRow = paintRow = row;
				step = page + hit;
				paint = pat().drums[row][step] ? LEVEL_OFF : level;
				hitHold = 0;
				eraseTick = paint ? 0 : ticks;
				if (paint) setDrum(row, step, paint);
				if (paint && quiet()) hearDrum(row);
			}
		} else if (selMode != Sel::None) {
			const int line = (y - DRUM_Y) / DRUM_ROW;
			for (int s = 0; s < barLen && hit < 0; s++) if (x < cellX(s) + CELL_W + 2) hit = s;
			selDrag(page + (hit < 0 ? barLen - 1 : hit), y < DRUM_Y ? 0 : line >= DRUMS ? DRUMS - 1 : line);
		} else if (eraseTick) eraseTick = ticks;
		if (!touchStarted() && paint >= 0 && hit >= 0 && page + hit != step && step / bar() * bar() == page) {
			erase();
			hitHold = -1;
			// A quick swipe jumps several cells between frames: fill in the ones it crossed.
			for (int to = page + hit, dir = to > step ? 1 : -1; step != to;) {
				step += dir;
				if (!pat().drums[paintRow][step] != !paint) setDrum(paintRow, step, paint);
			}
			if (paint && quiet()) hearDrum(paintRow);
		} else if (!touchStarted() && paint >= 0 && hitHold >= 0 && (lesson == Lesson::Off || lesson == Lesson::Hold)) { // resting on it opens its pop-up
			if (row != paintRow) hitHold = -1;
			else if (++hitHold > 20) openHit();
		}
		col = step % bar();
	} else {
		if (selMode != Sel::None && !selKeys) selDrop();
		if (paint == LEVEL_OFF) erase();
		paint = hitHold = -1;
	}

	bool trackOn = proj.audible(T_DRUMS);
	for (int d = 0; d < DRUMS; d++) {
		int y = DRUM_Y + drumLine(d) * DRUM_ROW;
		bool sel = d == drumRow, off = proj.drum[d].mute || !trackOn;
		Color c = off ? pal::mist : DRUM_COLOR[d];
		if (sel) gfx::rect(5, y, 46, CELL_H, c);
		gfx::rect(5, y, 3, CELL_H, sel ? pal::ink : c);
		text(11, y + 2 - (flash[d] > 0.4f), DRUM_NAME[d], off ? pal::grey : pal::ink);
		for (int s = 0; s < barLen; s++) {
			const int v = pat().drums[d][page + s], lv = hitLevel(v);
			int x = cellX(s);
			bool hot = live && head == s;
			if (hitWhen(v)) { // stands a little to the side of its place
				gfx::rect(x, y, CELL_W, CELL_H, pal::lilac);
				x += hitWhen(v) == EARLY ? -2 : 2;
			}
			if (lv) {
				int g = hot && flash[d] > 0.5f;
				const bool mine = selecting && selHit[d][page + s];
				blob(x - g, y - g, CELL_W + 2 * g, CELL_H + 2 * g, 2, mine ? pal::coral : pal::ink);
				gfx::rect(x + 2 - g, y + 2 - g, CELL_W - 4 + 2 * g, CELL_H - 4 + 2 * g, mine || (hot && flash[d] > 0.3f) ? pal::white : c);
				for (int l = 0; l < lv; l++) gfx::rect(x + 3 + l * (CELL_W < 12 ? 2 : 3), y + CELL_H - 4, CELL_W < 12 ? 1 : 2, 2, pal::ink); // loudness pips
				for (int k = 1, n = hitTimes(v); k < n; k++) gfx::rect(x + k * CELL_W / n, y + 1, 1, CELL_H - 2, pal::ink); // cut into its hits
			} else {
				gfx::rect(x, y, CELL_W, CELL_H, s / beatLen % 2 ? pal::mist : pal::lilac);
				gfx::rect(x + 1, y + 1, CELL_W - 2, CELL_H - 2, s / beatLen % 2 ? pal::paper : pal::mist);
			}
		}
	}
	if (selMode == Sel::Box) {
		int s0 = (selS < selS1 ? selS : selS1) - page, s1 = (selS < selS1 ? selS1 : selS) - page, r0 = selR < selR1 ? selR : selR1, r1 = selR < selR1 ? selR1 : selR;
		if (s0 < 0) s0 = 0;
		if (s1 >= barLen) s1 = barLen - 1;
		drawSelBox(cellX(s0) - 1, DRUM_Y + r0 * DRUM_ROW - 1, cellX(s1) + CELL_W - cellX(s0) + 2, (r1 - r0 + 1) * DRUM_ROW + 1);
	} else if (!selecting || keysLast) focusRing(cellX(col), DRUM_Y + drumLine(drumRow) * DRUM_ROW, CELL_W, CELL_H);
}

// ---------------------------------------------------------------- piano roll
void App::drawRoll() {
	const int page = step / bar() * bar();
	const int gridH = ROLL_ROWS * ROLL_ROW;
	buildRows();
	const int bottom = bottomRow(); // rows are counted from the bottom, screen lines from the top
	bool live = now.state != Play::Stopped && now.pattern == view && now.step / bar() == step / bar();
	int head = now.step % bar();

	// --- touch
	if (touchHeld()) {
		int x = touchX(), y = touchY();
		int col = x >= ROLL_X ? (x - ROLL_X) / ROLL_W : -1, row = (y - ROWS_Y + 100) / ROLL_ROW - 10;
		int at = bottom + ROLL_ROWS - 1 - row;
		int p = rows[at < 0 ? 0 : at >= rowCount ? rowCount - 1 : at], s = page + (col < 0 ? 0 : col >= barLen ? barLen - 1 : col);
		if (touchStarted()) {
			scrollKeys = false;
			if (row >= 0 && row < ROLL_ROWS && y >= ROWS_Y - 1) {
				if (col < 0) { // keyboard: tap to hear, drag to scroll
					scrollKeys = true;
					scrollFrom = bottom;
					scrollY = y;
					soundingKey = p;
					pitch() = p;
					hearNote(p);
				} else if (col < barLen && selecting) { pitch() = p; selTouch(s, rowOf(p)); }
				else if (col < barLen) {
					int i = roll().at(s, p);
					step = s;
					pitch() = p;
					if (i < 0) grab(Grab::Fresh, s, p, false);
					else {
						const Note& n = roll().notes[i];
						level = n.level; // new notes continue like the one you touched
						sliding = n.slide;
						lastLen = n.len;
						grab(n.len > 1 && s == n.start + n.len - 1 ? Grab::Resize : Grab::Move, s, p, false);
					}
				}
			}
		} else if (scrollKeys) {
			int d = (y - scrollY) / ROLL_ROW;
			scrollRoll(scrollFrom + d);
			if (d) soundingKey = -1;
		} else if (selMode != Sel::None) selDrag(s, rowOf(p));
		else if (held.mode != Grab::None && !held.keys) {
			int dp = p - held.pitch, ds = s - held.step;
			switch (held.mode) {
			case Grab::Fresh: {
				// Sideways sets the length; the first cell keeps the usual one.
				int len = held.notes[0].len;
				bool sized = ds != 0 || held.dLen != 0;
				drag(0, dp, sized ? (ds < 0 ? 0 : ds) + 1 - len : 0);
				break;
			}
			case Grab::Move: drag(ds, dp, 0); break;
			case Grab::Resize: drag(0, 0, ds); break;
			default: break;
			}
		}
	} else {
		if (held.mode != Grab::None && !held.keys) drop();
		if (selMode != Sel::None && !selKeys) selDrop();
		scrollKeys = false;
		soundingKey = -1;
	}

	// --- grid
	const int topRow = bottomRow() + ROLL_ROWS - 1;
	const bool folded = rowCount < NOTE_MAX - NOTE_MIN + 1;
	const int home = proj.scale ? proj.root : 0; // the note that gets a label and a stronger line
	for (int r = 0; r < ROLL_ROWS; r++) {
		int p = rows[topRow - r], y = ROWS_Y + r * ROLL_ROW;
		bool black = isBlackKey(p), isHome = p % 12 == home;
		// without a key: shade the black notes; with one: tint its root and shade what is outside it
		if (proj.scale ? !proj.inScale(p) : black) gfx::rect(ROLL_X, y, barLen * ROLL_W, ROLL_ROW, rgb(proj.scale ? 0xE2DBF6 : 0xEFEAFC));
		else if (proj.scale && isHome) gfx::rect(ROLL_X, y, barLen * ROLL_W, ROLL_ROW, rgb(0xFFF6D6));
		gfx::rect(ROLL_X, y + ROLL_ROW - 1, barLen * ROLL_W, 1, isHome ? pal::lilac : pal::mist);
		// keyboard
		bool on = p == soundingKey, cur = p == pitch();
		gfx::rect(5, y, 22, ROLL_ROW - 1, on ? pal::pink : black ? pal::inkSoft : pal::white);
		gfx::rect(5, y + ROLL_ROW - 1, 22, 1, pal::lilac);
		if (black && !on && !folded && !isHome) gfx::rect(20, y, 7, ROLL_ROW - 1, pal::mist);
		if (cur && !on) gfx::rect(23, y + 1, 4, ROLL_ROW - 3, pal::coral);
		if (isHome || folded) {
			char b[8];
			snprintf(b, sizeof b, "%s%d", noteLetter(p), noteOctave(p));
			text(6, y + 1, b, black && !on ? pal::white : pal::ink);
		}
	}
	gfx::rect(27, ROWS_Y, 1, gridH, pal::ink);
	for (int s = 0; s < barLen; s++) {
		gfx::rect(ROLL_X + (s + 1) * ROLL_W - 1, ROWS_Y, 1, gridH, s % beatLen == beatLen - 1 ? pal::lilac : pal::mist);
		if (s % beatLen == 0) gfx::rect(ROLL_X + s * ROLL_W, 55, 3, 2, pal::inkSoft);
	}
	if (live) {
		gfx::rect(ROLL_X + head * ROLL_W, ROWS_Y, ROLL_W - 1, gridH, fade(TRACK_COLOR[track], 0.35f));
		gfx::rect(ROLL_X + head * ROLL_W + 4, 55, ROLL_W - 9, 2, pal::coral);
	}

	// --- notes
	const NoteList& l = roll();
	bool above = false, below = false, on = proj.audible(track);
	for (int i = 0; i < l.count; i++) {
		const Note& n = l.notes[i];
		int a = n.start - page, b = a + n.len;
		if (b <= 0 || a >= barLen) continue;
		if (n.pitch > rows[topRow]) { above = true; continue; }
		if (n.pitch < rows[topRow - ROLL_ROWS + 1]) { below = true; continue; }
		bool cutL = a < 0, cutR = b > barLen;
		if (cutL) a = 0;
		if (cutR) b = barLen;
		int x = ROLL_X + a * ROLL_W, w = (b - a) * ROLL_W - 1, y = ROWS_Y + (topRow - rowOf(n.pitch)) * ROLL_ROW;
		bool sounding = live && now.step >= n.start && now.step < n.start + n.len;
		const bool mine = selecting && isChosen(n);
		gfx::rect(x, y, w, ROLL_ROW - 1, mine ? pal::coral : pal::ink);
		Color c = mine ? pal::white : !on ? pal::mist : sounding ? pal::white : TRACK_COLOR[track];
		gfx::rect(x + (cutL ? 0 : 1), y + 1, w - (cutL ? 0 : 1) - (cutR ? 0 : 1), ROLL_ROW - 3, c);
		for (int k = 0; k < n.level && !cutL && 5 + k * 3 < w - 1; k++) gfx::rect(x + 3 + k * 3, y + 4, 2, 2, pal::ink);
		if (n.slide && !cutL) { // a little ramp from the side the slide comes from
			const Note* from = nullptr;
			for (int k = 0; k < l.count; k++) {
				const Note& o = l.notes[k];
				if (o.start < n.start && (!from || o.start > from->start || (o.start == from->start && abs(o.pitch - n.pitch) < abs(from->pitch - n.pitch)))) from = &o;
			}
			const int up = !from || from->pitch == n.pitch ? 0 : from->pitch < n.pitch ? 1 : -1;
			for (int k = 1; k <= 4; k++) gfx::rect(x + 1 - k * 2, y + 3 + up * k * 2, 3, 3, pal::ink);
			for (int k = 1; k <= 3; k++) gfx::rect(x + 1 - k * 2, y + 4 + up * k * 2, 2, 1, c);
		}
		if (n.len > 1 && !cutR) gfx::rect(x + w - 4, y + 2, 1, ROLL_ROW - 5, pal::ink); // resize grip
	}
	if (above) { blob(296, 61, 18, 10, 2, pal::coral); textC(305, 63, "^", pal::white); }
	if (below) { blob(296, 189, 18, 10, 2, pal::coral); textC(305, 190, "V", pal::white); }
	if (selMode == Sel::Box) {
		int s0 = (selS < selS1 ? selS : selS1) - page, s1 = (selS < selS1 ? selS1 : selS) - page, r0 = topRow - (selR < selR1 ? selR1 : selR), r1 = topRow - (selR < selR1 ? selR : selR1);
		if (s0 < 0) s0 = 0;
		if (s1 >= barLen) s1 = barLen - 1;
		if (r0 < 0) r0 = 0;
		if (r1 >= ROLL_ROWS) r1 = ROLL_ROWS - 1;
		drawSelBox(ROLL_X + s0 * ROLL_W, ROWS_Y + r0 * ROLL_ROW, (s1 - s0 + 1) * ROLL_W, (r1 - r0 + 1) * ROLL_ROW);
	}
	int r = topRow - rowOf(pitch());
	if (r >= 0 && r < ROLL_ROWS && selMode != Sel::Box && (!selecting || keysLast)) focusRing(ROLL_X + step % bar() * ROLL_W, ROWS_Y + r * ROLL_ROW, ROLL_W - 1, ROLL_ROW - 1);
}

// ---------------------------------------------------------------- one drum step: how often, and exactly when
void App::openHit() {
	hitOpen = true;
	hitHold = keyHold = paint = -1;
	eraseTick = 0;
	keyErase = false;
	hitRow = 0;
}
void App::setHit(int times, int when) {
	const uint8_t was = pat().drums[drumRow][step], v = hitMake(hitLevel(was), times, when);
	if (v == was || !was) return;
	setDrum(drumRow, step, v);
	if (quiet()) { flush(); rollLast = v; rollLeft = times; rollWait = 0; }
}
bool App::hitKeys(uint32_t down, int dx, int dy) { // true: that button was for the pop-up
	const int v = pat().drums[drumRow][step];
	if (down & (key::A | key::B | key::Select)) { hitOpen = false; return true; }
	if (dy) hitRow ^= 1;
	static const uint8_t order[] = {1, 0, 2}, whens[] = {EARLY, ON_TIME, LATE};
	if (dx && !hitRow) setHit(hitTimes(v) + dx < 1 ? 1 : hitTimes(v) + dx > ROLL_MAX ? ROLL_MAX : hitTimes(v) + dx, hitWhen(v));
	if (dx && hitRow) { const int at = order[hitWhen(v)] + dx; if (at >= 0 && at < 3) setHit(hitTimes(v), whens[at]); }
	if (down & key::Start) return false;
	return true;
}
Box App::hitBox() const {
	const int w = 196, h = 82, cy = DRUM_Y + drumLine(drumRow) * DRUM_ROW, x = cellX(step % bar()) + CELL_W / 2 - w / 2;
	return {x < 6 ? 6 : x > 314 - w ? 314 - w : x, cy < 118 ? cy + CELL_H + 7 : cy - h - 7, w, h}; // never over the step itself
}
void App::drawHit() {
	const int v = pat().drums[drumRow][step];
	if (!v) { hitOpen = false; return; } // undone, or painted over
	const auto [x, y, w, h] = hitBox();
	const int cx = cellX(step % bar()), cy = DRUM_Y + drumLine(drumRow) * DRUM_ROW, tip = cy < y ? y - 4 : y + h;
	const bool outside = lesson == Lesson::Off && touchStarted() && !(touchX() >= x && touchX() < x + w && touchY() >= y && touchY() < y + h);
	focusRing(cx, cy, CELL_W, CELL_H);
	card(x, y, w, h, pal::paper, pal::inkSoft);
	gfx::rect(cx + CELL_W / 2 - 3, tip, 7, 4, pal::ink);
	char b[32];
	snprintf(b, sizeof b, "%s, STEP %d", DRUM_NAME[drumRow], step % bar() + 1);
	text(x + 9, y + 9, b, pal::ink);
	const bool done = button(x + w - 28, y + 5, 22, 16, pal::mint, nullptr, S_CHECK);
	static const char* const hits[] = {"ONCE", "X2", "X3", "X4"};
	text(x + 9, y + 34, "ROLL", pal::inkSoft);
	for (int i = 1; i <= ROLL_MAX; i++)
		if (button(x + 41 + (i - 1) * 37, y + 28, 34, 18, hitTimes(v) == i ? pal::lemon : pal::paper, hits[i - 1], -1, hitTimes(v) == i ? Selected : Normal)) setHit(i, hitWhen(v));
	static const char* const whens[] = {"EARLY", "ON TIME", "LATE"};
	static const uint8_t when[] = {EARLY, ON_TIME, LATE};
	text(x + 9, y + 61, "TIME", pal::inkSoft);
	for (int i = 0; i < 3; i++)
		if (button(x + 41 + i * 50, y + 55, i == 2 ? 45 : 47, 18, hitWhen(v) == when[i] ? pal::aqua : pal::paper, whens[i], -1, hitWhen(v) == when[i] ? Selected : Normal)) setHit(hitTimes(v), when[i]);
	if (keysLast) hitRow ? focusRing(x + 41, y + 55, 145, 18) : focusRing(x + 41, y + 28, 145, 18);
	if (done || outside) hitOpen = false;
}

void App::drawTools() {
	const int y = 202, h = 13;
	static const char* lv[] = {"SOFT", "MID", "LOUD"};
	const bool drums = track == T_DRUMS;
	if (!selecting) {
	if (button(6, y, drums ? 34 : 20, h, pal::lemon, drums ? lv[level - 1] : nullptr)) setLevel(level % 3 + 1);
	if (!drums) // dots, as on the notes
		for (int i = 0; i < 3; i++) gfx::rect(10 + i * 4, y + 5 + (startedIn(6, y, 20, h) ? 2 : 0), 3, 3, i < level ? pal::ink : pal::grey);
	const int from = step / bar() * bar();
	if (track != T_DRUMS) {
		// With a key set, chords come from the key, so major or minor picks itself.
		static const char* names[] = {"NOTE", "MAJOR", "MINOR", "7TH"};
		if (proj.scale && stamp == Stamp::Minor) stamp = Stamp::Seventh;
		bool chord = stamp != Stamp::Note;
		if (button(28, y, 33, h, chord ? pal::violet : pal::paper, proj.scale && stamp == Stamp::Major ? "CHORD" : names[int(stamp)], -1, chord ? Selected : Normal))
			stamp = Stamp((int(stamp) + 1) % int(Stamp::Count));
		char b[12] = "KEY";
		if (proj.scale) snprintf(b, sizeof b, "KEY %s", noteLetter(proj.root));
		if (button(63, y, 38, h, proj.scale ? pal::lemon : pal::paper, b)) openMenu(Page::Key);
	} else if (button(42, y, 44, h, pal::paper, "FILL")) { // every 4th step, then every 2nd, then all of them
		const uint8_t* row = pat().drums[drumRow] + from;
		int hits = 0;
		for (int s = 0; s < barLen; s++) hits += row[s] != 0;
		int every = hits == (barLen + 3) / 4 && row[0] && row[4] ? 2 : hits == barLen / 2 && row[0] && row[2] ? 1 : 4;
		editPattern();
		for (int s = 0; s < barLen; s++) pat().drums[drumRow][from + s] = s % every ? LEVEL_OFF : level;
	}
	// clears what you are looking at: one drum row, or one track, in this bar
	if (button(drums ? 88 : 103, y, drums ? 35 : 33, h, pal::paper, "CLEAR")) {
		editPattern();
		if (track == T_DRUMS) memset(pat().drums[drumRow] + from, 0, barLen);
		else
			for (int i = 0; i < roll().count; i++)
				if (roll().notes[i].start >= from && roll().notes[i].start < from + barLen) roll().removeAt(i--);
	}

	if (button(drums ? 125 : 138, y, drums ? 31 : 22, h, pal::mint, "GEN")) { openGenerator(); return; }
	if (!drums && button(162, y, 33, h, sliding ? pal::aqua : pal::paper, "SLIDE", -1, sliding ? Selected : Normal)) toggleSlide();
	if (button(drums ? 158 : 197, y, drums ? 60 : 21, h, pal::paper, drums ? "SELECT" : nullptr, S_SELECT) && lesson == Lesson::Off) { selStart(); walk = false; }
	} else {
		drawSelTools();
		if (menuOpen) return;
	}

	// bars of this pattern: tap to turn the page
	const int bars = pat().bars;
	if (bars == 1) {
		if (button(264, y, 50, h, pal::paper, "+ BAR")) addBar();
		return;
	}
	int x = 315 - (bars < MAX_BARS ? bars + 2 : bars + 1) * 19;
	for (int i = 0; i < bars; i++, x += 19) {
		char b[2] = {char('1' + i), 0};
		bool sel = step / bar() == i;
		if (button(x, y, 17, h, sel ? pal::lemon : pal::paper, b, -1, sel ? Selected : Normal)) step = i * bar() + step % bar();
		if (now.state != Play::Stopped && now.pattern == view && now.step / bar() == i) gfx::rect(x + 4, y + h - 3, 9, 2, pal::coral);
	}
	if (bars < MAX_BARS) {
		if (button(x, y, 17, h, pal::paper, "+")) addBar();
		x += 19;
	}
	if (button(x, y, 17, h, pal::paper, nullptr, S_TRASH)) { // the bar on screen
		selClear();
		int gone = step / bar();
		if (held.mode != Grab::None) drop();
		editPattern();
		pat().removeBar(gone);
		clampView();
		char b[32];
		snprintf(b, sizeof b, "BAR %d REMOVED", gone + 1);
		toast(b, pal::peach);
	}
}

// ---------------------------------------------------------------- sound
bool App::knob(int x, int y, int w, const char* name, uint8_t& p, Color c, int def) {
	char n[8];
	int v;
	text(x, y, name, pal::inkSoft);
	snprintf(n, sizeof n, "%d", p);
	text(x + w - textW(n), y, n, pal::ink);
	if (!slider(x + 3, y + 12, w - 6, p, PARAM_MAX, c, &v, def)) return false;
	p = v;
	return true;
}

void App::drawSound() {
	bool moved = false;
	static const char* const views[] = {"TONE", "FILTER", "MOVE"};
	for (int i = 0; i < 3; i++)
		if (button(152 + i * 54, 55, 50, 16, soundView == i ? pal::lemon : pal::paper, views[i], -1, soundView == i ? Selected : Normal)) soundView = i;
	const bool small = soundView != TONE; // makes room for the picture below
	if (track == T_DRUMS) {
		for (int i = 0; i < DRUMS; i++) { // twelve pads to play and choose from
			int d = DRUM_ROWS[i], x = 9 + i % 3 * 45, y = small ? 56 + i / 3 * 21 : 58 + i / 3 * 39;
			bool sel = d == drumRow;
			if (button(x, y, 42, small ? 18 : 34, flash[d] > 0.5f ? pal::white : proj.drum[d].mute ? pal::mist : DRUM_COLOR[d], DRUM_NAME[d], -1, sel ? Selected : Normal)) {
				drumRow = d;
				hearDrum(d);
			}
			if (walkAt(x, y)) drumRow = d;
			if (sel && !small) gfx::rect(x + 6, y + 29, 30, 2, pal::ink);
		}
		if (small) { soundView == FILTER ? drawFilter() : drawMove(); return; }
		DrumSound& s = proj.drum[drumRow];
		const DrumSound& def = DRUM_DEFAULT[drumRow];
		textShadow(152, 77, DRUM_NAME[drumRow], pal::ink, DRUM_COLOR[drumRow], 2);
		if (button(262, 75, 48, 17, s.mute ? pal::coral : pal::paper, s.mute ? "MUTED" : "MUTE", -1, s.mute ? Selected : Normal)) {
			s.mute ^= 1;
			editedHead();
		}
		moved |= knob(152, 99, 158, "TONE", s.tone, pal::aqua, def.tone);
		moved |= knob(152, 126, 158, "DECAY", s.decay, pal::pink, def.decay);
		moved |= knob(152, 153, 158, "VOLUME", s.volume, pal::lemon, def.volume);
		text(152, 194, "KIT", pal::inkSoft);
		if (button(174, 187, 18, 22, pal::lemon, "<")) pickKit(proj.kit + KITS - 1);
		if (button(195, 187, 94, 22, pal::coral, KIT_NAME[proj.kit])) pickKit(proj.kit + 1);
		if (button(292, 187, 18, 22, pal::lemon, ">")) pickKit(proj.kit + 1);
	} else {
		SynthSound& s = proj.synth[track - 1];
		const SynthSound& def = PRESET[s.kind].sound;
		// which instrument this track is: step through them, or tap the name to see them all
		if (button(9, 56, 18, 22, pal::lemon, "<")) pickPreset((s.kind + PRESETS - 1) % PRESETS);
		if (button(30, 56, 88, 22, TRACK_COLOR[track], trackName(track))) { adding = false; openMenu(Page::Instruments); }
		if (button(121, 56, 18, 22, pal::lemon, ">")) pickPreset((s.kind + 1) % PRESETS);
		static const uint8_t order[] = {WAVE_SQUARE, WAVE_PULSE, WAVE_THIN, WAVE_SAW, WAVE_TRIANGLE, WAVE_SOFT, WAVE_ORGAN, WAVE_NOISE};
		for (int i = 0; i < WAVE_COUNT; i++) {
			int w = order[i];
			bool sel = s.wave == w;
			if (!button(9 + i % 4 * 33, 84 + i / 4 * 28, 31, 24, sel ? TRACK_COLOR[track] : pal::paper, nullptr, S_SQUARE + w, sel ? Selected : Normal)) continue;
			if (!sel) { s.wave = w; editedHead(); }
			hearNote(pitch());
		}
		if (small) { soundView == FILTER ? drawFilter() : drawMove(); return; }
		text(10, 147, "OCTAVE", pal::inkSoft);
		if (button(54, 142, 41, 19, pal::paper, "DOWN")) shiftOctave(-1);
		if (button(98, 142, 41, 19, pal::paper, "UP")) shiftOctave(1);
		moved |= knob(152, 75, 158, "ATTACK", s.attack, pal::aqua, def.attack);
		moved |= knob(152, 98, 158, "PLUCK", s.pluck, pal::lemon, def.pluck);
		moved |= knob(152, 121, 158, "RELEASE", s.release, pal::pink, def.release);
		moved |= knob(152, 144, 158, "VIBRATO", s.vibrato, pal::mint, def.vibrato);
		// one-octave keyboard to try the sound with, sliding allowed
		static const uint8_t white[] = {0, 2, 4, 5, 7, 9, 11}, black[] = {1, 3, 0, 6, 8, 10};
		const int px = 9, py = 169, kw = 43, kh = 45, bw = 24, bh = 27;
		int base = pitch() / 12 * 12, hot = -1;
		if (proj.scale) { drawScaleKeys(); if (moved) soundMoved(); return; }
		if (startedIn(px, py, 7 * kw, kh)) {
			int tx = touchX() - px, ty = touchY() - py;
			if (tx >= 0 && tx < 7 * kw && ty >= -8 && ty < kh + 8) {
				hot = white[tx / kw];
				if (ty < bh)
					for (int i = 0; i < 6; i++)
						if (black[i] && tx >= (i + 1) * kw - bw / 2 && tx < (i + 1) * kw + bw / 2) hot = black[i];
			}
		}
		if (hot >= 0 && hot != soundingKey) hearNote(base + hot);
		soundingKey = hot;
		blob(px - 2, py - 1, 7 * kw + 3, kh + 2, 2, pal::ink);
		for (int i = 0; i < 7; i++) {
			gfx::rect(px + i * kw, py, kw - 1, kh, white[i] == hot ? pal::pink : pal::white);
			textC(px + i * kw + kw / 2.0f, py + kh - 12, noteLetter(white[i]), pal::grey);
		}
		for (int i = 0; i < 6; i++) {
			if (!black[i]) continue;
			int x = px + (i + 1) * kw - bw / 2 - 1;
			gfx::rect(x, py, bw, bh, pal::ink);
			gfx::rect(x + 2, py, bw - 4, bh - 4, black[i] == hot ? pal::pink : pal::inkSoft);
		}
	}
	if (moved) soundMoved();
}

// Moves the notes this track already has, in every pattern.
void App::shiftOctave(int dir) {
	if (held.mode != Grab::None) drop();
	const int t = track - 1;
	if (!proj.canShift(t, dir)) { toast(dir > 0 ? "THE HIGHEST NOTE CAN'T GO UP" : "THE LOWEST NOTE CAN'T GO DOWN", pal::peach); return; }
	rememberAll(10 + track);
	proj.shiftOctave(t, dir);
	const int p = pitch() + dir * 12, to = low() + dir * 12;
	if (p >= NOTE_MIN && p <= NOTE_MAX) pitch() = p;
	low() = to < NOTE_MIN ? NOTE_MIN : to > NOTE_MAX - 13 ? NOTE_MAX - 13 : to;
	buildRows();
	pitch() = rows[rowOf(pitch())];
	showPitch();
	allDirty = touched();
	toast(dir > 0 ? "ONE OCTAVE UP" : "ONE OCTAVE DOWN", pal::mint);
	if (quiet()) { flush(); hearNote(pitch()); }
}
void App::soundMoved() {
	editedHead();
	if (quiet()) track == T_DRUMS ? hearDrum(drumRow) : hearNote(pitch());
}

// With a key set, the little piano has only its notes: one octave, root to root.
void App::drawScaleKeys() {
	const int px = 9, py = 169, kh = 45, w = 301;
	int base = pitch();
	while (base % 12 != proj.root) base--;
	if (base < NOTE_MIN) base += 12;
	uint8_t notes[13];
	int n = 0, hot = -1;
	for (int i = 0; i <= 12; i++)
		if (proj.inScale(base + i)) notes[n++] = base + i;
	auto edge = [&](int i) { return px + i * w / n; };
	if (startedIn(px, py, w, kh) && touchY() >= py - 8 && touchY() < py + kh + 8)
		for (int i = 0; i < n; i++)
			if (touchX() >= edge(i) && touchX() < edge(i + 1)) hot = notes[i];
	if (hot >= 0 && hot != soundingKey) hearNote(hot);
	soundingKey = hot;
	blob(px - 2, py - 1, w + 3, kh + 2, 2, pal::ink);
	for (int i = 0; i < n; i++) {
		const int x = edge(i), kw = edge(i + 1) - x - 1;
		const bool root = notes[i] % 12 == proj.root, down = notes[i] == hot;
		gfx::rect(x, py, kw, kh, down ? pal::pink : root ? pal::lemon : pal::white);
		if (isBlackKey(notes[i])) gfx::rect(x, py, kw, 6, pal::inkSoft); // a sharp, on a real piano
		textC(x + kw / 2.0f, py + kh - 12, noteLetter(notes[i]), pal::ink);
	}
}

// ---------------------------------------------------------------- mixer
// One channel strip per track, side by side; even nine of them fit without scrolling.
void App::drawMixer() {
	blob(2, 33, 316, 186, 4, pal::ink);
	blob(4, 35, 312, 182, 2, pal::paper);
	const int n = proj.tracks();
	const bool more = proj.synths < SYNTHS;
	int w = (308 - (more ? 26 : 0)) / n;
	if (w > 62) w = 62;
	int x = 6;
	for (int t = 0; t < n; t++, x += w) {
		Channel& c = proj.mix[t];
		int v;
		const bool on = proj.audible(t), sel = t == track;
		const Color color = on ? TRACK_COLOR[t] : pal::mist;
		if (sel) { gfx::rect(x, 35, w, 158, pal::mist); stripX = x; }
		if (t) gfx::rect(x, 40, 1, 152, pal::lilac);
		char name[16];
		snprintf(name, sizeof name, "%s", trackName(t));
		if (int((w - 7) / 6) < int(strlen(name))) name[(w - 7) / 6] = 0;
		if (button(x + 3, 38, w - 5, 15, color, name, -1, sel ? Selected : Normal)) selectTrack(t);
		// pan: a small balance slider with its centre marked
		if (slider(x + 8, 59, w - 15, c.pan, PARAM_MAX, pal::mist, &v, PAN_CENTRE)) { c.pan = v; editedHead(); selectTrack(t); }
		gfx::rect(x + 8 + (w - 15) / 2, 69, 1, 2, pal::inkSoft);
		// echo: how much of this track goes to it
		if (slider(x + 8, 76, w - 15, c.echo, PARAM_MAX, pal::aqua, &v, 0)) { c.echo = v; editedHead(); selectTrack(t); }
		if (fader(x + 1, 97, w - 1, 70, c.volume, PARAM_MAX, color, meter[t], &v, 8)) { c.volume = v; editedHead(); selectTrack(t); }
		const int half = (w - 6) / 2;
		const bool words = half >= 26;
		if (button(x + 3, 177, half, 14, c.mute ? pal::coral : pal::paper, words ? "MUTE" : "M", -1, c.mute ? Selected : Normal)) { c.mute ^= 1; editedHead(); }
		if (button(x + 4 + half, 177, half, 14, c.solo ? pal::lemon : pal::paper, words ? "SOLO" : "S", -1, c.solo ? Selected : Normal)) { c.solo ^= 1; editedHead(); }
	}
	if (more && button(x + 5, 38, 18, 15, pal::paper, "+")) { adding = true; openMenu(Page::Instruments); }
	if (more) { // room for names
		text(x + 3, 60, "PAN", pal::inkSoft);
		text(x + 3, 77, "ECHO", pal::inkSoft);
	}
	// the one echo all tracks share
	gfx::rect(6, 194, 308, 1, pal::lilac);
	static const char* const times[ECHO_STEPS] = {"1/16", "1/8", "3/16", "1/4"};
	int v;
	bool used = false;
	for (int t = 0; t < n; t++) used |= proj.mix[t].echo != 0;
	text(12, 202, "ECHO", used ? pal::ink : pal::grey);
	if (button(42, 197, 64, 16, pal::aqua, nullptr)) { proj.echoTime = proj.echoTime % ECHO_STEPS + 1; editedHead(); }
	char b[16];
	snprintf(b, sizeof b, "EVERY %s", times[proj.echoTime - 1]);
	textC(74, 202 + (startedIn(42, 197, 64, 16) ? 2 : 0), b, pal::ink);
	text(116, 202, "FADES", used ? pal::ink : pal::grey);
	text(150, 202, "FAST", pal::inkSoft);
	if (slider(184, 201, 90, proj.echoFade, PARAM_MAX, pal::aqua, &v, 4)) { proj.echoFade = v; editedHead(); }
	text(286, 202, "SLOW", pal::inkSoft);
}

// ---------------------------------------------------------------- song arrangement
void App::drawSong() {
	char b[48];
	int n = proj.slots(), bars = proj.songBars(), secs = bars * bar() * 15 / proj.bpm;
	textShadow(10, 33, "SONG", pal::ink, pal::mint, 2);
	snprintf(b, sizeof b, "%d BAR%s  %d:%02d", bars, bars == 1 ? "" : "S", secs / 60, secs % 60);
	text(316 - textW(b), 37, b, pal::ink);
	bool full = n >= MAX_SLOTS;
	int total = full ? n : n + 1; // the last cell is "+"
	if (songCursor >= total) songCursor = total - 1;
	int rows = (total + 7) / 8;
	if (songScroll > rows - 4) songScroll = rows > 4 ? rows - 4 : 0;

	// Hold a part to pick it up; the others make room as it is carried over them.
	if (!touchHeld()) songPress = songDrag = -1;
	else if (songPress >= 0 && songDrag < 0) {
		int mx = touchX() - pressX, my = touchY() - pressY;
		if (mx * mx + my * my > 100) songPress = -1; // a swipe, not a hold
		else if (++songHold > 16 && n > 1) {
			proj.arrange();
			songDrag = songPress;
			editedHead();
		}
	}
	if (songDrag >= proj.songLen) songDrag = -1;
	if (songDrag >= 0) {
		if (++songHold % 14 == 0) { // resting at the edge scrolls a long song
			if (touchY() < 57 && songScroll) songScroll--;
			if (touchY() > 164 && songScroll + 4 < rows) songScroll++;
		}
		int col = (touchX() - 8) / 36, row = (touchY() - 57) / 27;
		col = col < 0 ? 0 : col > 7 ? 7 : col;
		row = row < 0 ? 0 : row > 3 ? 3 : row;
		int to = (songScroll + row) * 8 + col;
		if (to >= proj.songLen) to = proj.songLen - 1;
		if (to != songDrag) {
			proj.movePart(songDrag, to);
			songDrag = to;
			editedHead();
		}
		songCursor = songDrag;
	}

	for (int i = songScroll * 8; i < total && i < (songScroll + 4) * 8; i++) {
		int x = 8 + i % 8 * 36, y = 57 + (i / 8 - songScroll) * 27;
		bool plus = i == n, here = !plus && now.song && now.state != Play::Stopped && now.slot == i;
		bool hit = startedIn(x, y, 33, 24);
		int p = plus ? 0 : proj.slot(i);
		if (i == songDrag) { // the space it will land in
			blob(x, y, 33, 24, 3, pal::lilac);
			blob(x + 1, y + 1, 31, 22, 2, pal::mist);
			continue;
		}
		blob(x, y, 33, 24, 3, plus ? pal::lilac : pal::ink);
		blob(x + 1, y + 1, 31, 22, 2, plus ? pal::paper : here && now.step % 4 < 2 ? pal::white : patternColor(p));
		if (plus) textC(x + 17, y + 9, "+", pal::inkSoft);
		else {
			snprintf(b, sizeof b, "%d", p + 1);
			textC(x + 17, y + 6, b, pal::ink);
			for (int k = 0; k < proj.patterns[p].bars; k++) gfx::rect(x + 9 + k * 4, y + 17, 3, 3, pal::ink); // length in bars
		}
		if (const int bits = plus ? 0 : proj.partOf(i)) { // what the song does with it, in miniature
			if (bits & PART_TRACKS) // the tracks that play, and gaps for those that don't
				for (int t = 0, w = 27 / proj.tracks(); t < proj.tracks(); t++) if (!(bits >> t & 1)) gfx::rect(x + 3 + t * w, y + 2, w - 1, 2, pal::ink);
			for (int k = 0; k < 3; k++) {
				if (bits & PART_FADE_IN) gfx::rect(x + 3 + k * 2, y + 14 - k * 2, 2, 2 + k * 2, pal::ink);
				if (bits & PART_FADE_OUT) gfx::rect(x + 28 - k * 2, y + 14 - k * 2, 2, 2 + k * 2, pal::ink);
			}
			if (bits & PART_FILL) { gfx::rect(x + 26, y + 17, 4, 4, pal::ink); gfx::rect(x + 27, y + 18, 2, 2, pal::coral); }
		}
		if (here) gfx::rect(x + 3, y + 2, 27, 2, pal::coral);
		if (hit && touchStarted()) {
			songCursor = i;
			if (plus) { proj.arrange(); proj.insertPart(proj.songLen, view); editedHead(); songCursor = i + 1; }
			else {
				selectPattern(p);
				songPress = i;
				songHold = 0;
				pressX = touchX();
				pressY = touchY();
			}
		}
		if (i == songCursor) focusRing(x, y, 33, 24);
	}
	if (songDrag >= 0) { // drawn last, above everything, with a shadow
		const int p = proj.song[songDrag], x = touchX() - 19, y = touchY() - 24;
		blob(x + 4, y + 6, 38, 28, 3, fade(pal::ink, 0.3f));
		blob(x, y, 38, 28, 3, pal::ink);
		blob(x + 1, y + 1, 36, 26, 2, patternColor(p));
		snprintf(b, sizeof b, "%d", p + 1);
		textC(x + 19, y + 7, b, pal::ink);
		for (int k = 0; k < proj.patterns[p].bars; k++) gfx::rect(x + 12 + k * 4, y + 19, 3, 3, pal::ink);
	}
	if (rows > 4 && songDrag < 0) scrollbar(297, 58, 15, 104, songScroll, rows, 4);

	bool on = songCursor < n;
	if (songDrag >= 0) text(10, 168, "DROP IT WHERE YOU LIKE", pal::inkSoft);
	else if (!proj.songLen) text(10, 168, "ALL PATTERNS IN ORDER. TAP + TO ARRANGE.", pal::inkSoft);
	else if (on) {
		snprintf(b, sizeof b, "PART %d PLAYS PATTERN %d", songCursor + 1, proj.slot(songCursor) + 1);
		text(10, 168, b, pal::inkSoft);
	} else {
		snprintf(b, sizeof b, "TAP + TO ADD PATTERN %d", view + 1);
		text(10, 168, b, pal::inkSoft);
	}
	Style st = on ? Normal : Dim;
	if (button(8, 182, 24, 28, pal::lemon, "<", -1, st) && on && proj.slot(songCursor) > 0) {
		proj.arrange();
		selectPattern(--proj.song[songCursor]);
		editedHead();
	}
	if (button(35, 182, 24, 28, pal::lemon, ">", -1, st) && on && proj.slot(songCursor) + 1 < proj.patternCount) {
		proj.arrange();
		selectPattern(++proj.song[songCursor]);
		editedHead();
	}
	if (button(63, 182, 42, 28, pal::mint, "COPY", -1, on && !full ? Normal : Dim) && on && !full) {
		proj.arrange();
		const uint16_t bits = proj.part[songCursor];
		proj.insertPart(songCursor + 1, proj.song[songCursor]);
		proj.part[++songCursor] = bits;
		editedHead();
	}
	if (button(108, 182, 50, 28, pal::pink, "REMOVE", -1, on && n > 1 ? Normal : Dim) && on && n > 1) {
		proj.arrange();
		proj.removePart(songCursor);
		editedHead();
	}
	if (button(161, 182, 74, 28, pal::aqua, "EDIT PART", -1, st) && on) openMenu(Page::Part);
	if (button(238, 182, 74, 28, pal::coral, "PLAY", S_PLAY)) playSongFrom(on ? songCursor : 0);
}

// ---------------------------------------------------------------- buttons
void App::studioKeys(uint32_t down, uint32_t rep, uint32_t heldKeys) {
	if (tab == Tab::Jam) { jamKeys(down, heldKeys); return; } // every button is an instrument
	if (down & key::Start) playPause();
	if (held.mode != Grab::None && held.keys) { // A is holding a note: the D-pad shapes it
		if (!(heldKeys & key::A)) { drop(); return; }
		int dl = (rep & key::Right ? 1 : 0) - (rep & key::Left ? 1 : 0);
		int dp = (rep & key::Up ? 1 : 0) - (rep & key::Down ? 1 : 0);
		if (dp) { // one row, which may be more than a semitone when folded
			int r = rowOf(pitch()) + dp;
			dp = r < 0 || r >= rowCount ? 0 : rows[r] - pitch();
		}
		int len = held.notes[0].len + held.dLen + dl;
		if (len < 1 || held.notes[0].start + len > pat().steps()) dl = 0;
		if (dl || dp) drag(0, held.dPitch + dp, held.dLen + dl);
		showPitch();
		return;
	}
	const int hx = (rep & key::Right ? 1 : 0) - (rep & key::Left ? 1 : 0), hy = (rep & key::Down ? 1 : 0) - (rep & key::Up ? 1 : 0);
	if (!keysLast) soundWalk = false;
	if (tab == Tab::Sound && !walk) { // here the D-Pad always goes from one thing to the next
		const bool used = hx || hy || down & key::A;
		if (used && !soundWalk) { seedSound(); ui::walk(track == T_DRUMS ? hx : 0, track == T_DRUMS ? hy : 0, down & key::A && track == T_DRUMS); }
		else if (soundWalk) ui::walk(hx, hy, down & key::A);
		if (down & key::A && ui::walkOnSlider()) track == T_DRUMS ? hearDrum(drumRow) : hearNote(pitch());
	} else soundWalk = false;
	if (walk) {
		if (down & key::B) { walk = false; return; }
		ui::walk(hx, hy, down & key::A);
		down &= ~(key::A | key::Y);
		rep &= ~(key::Left | key::Right | key::Up | key::Down);
	} else if (tab == Tab::Edit && lesson == Lesson::Off && !hitOpen && !touchHeld() && selHand(down, heldKeys, hx, hy)) return;
	if (tab != Tab::Edit) boxing = 0;
	if (hitOpen && hitKeys(down, (rep & key::Right ? 1 : 0) - (rep & key::Left ? 1 : 0), (rep & key::Down ? 1 : 0) - (rep & key::Up ? 1 : 0))) return;
	if (down & key::Select) { openMenu(Page::Main); return; }
	if (down & key::B) stop();
	if (down & key::Y && tab != Tab::Edit) toggleMetronome(); // in EDIT, when it is let go of
	if (down & key::X) selectPattern((view + 1) % proj.patternCount);
	if (down & key::L) selectTrack((track + proj.tracks() - 1) % proj.tracks());
	if (down & key::R) selectTrack((track + 1) % proj.tracks());
	if (down & key::ZL) tab = Tab((int(tab) + 4) % 5);
	if (down & key::ZR) tab = tab == Tab::Song ? Tab::Edit : Tab(int(tab) + 1); // not into JAM, where ZR is a drum
	if (rep & key::PadLeft) setBpm(proj.bpm - 1);
	if (rep & key::PadRight) setBpm(proj.bpm + 1);
	int dx = (rep & key::Right ? 1 : 0) - (rep & key::Left ? 1 : 0);
	int dy = (rep & key::Down ? 1 : 0) - (rep & key::Up ? 1 : 0);

	if (tab == Tab::Song) {
		int n = proj.slots(), total = n < MAX_SLOTS ? n + 1 : n;
		int to = songCursor + dx + dy * 8;
		if ((dx || dy) && to >= 0 && to < total) {
			songCursor = to;
			if (to < n) selectPattern(proj.slot(to));
			if (to / 8 < songScroll) songScroll = to / 8;
			if (to / 8 > songScroll + 3) songScroll = to / 8 - 3;
		}
		if (down & key::A) {
			if (songCursor < n) tab = Tab::Edit; // open the part you are on
			else if (n < MAX_SLOTS) { proj.arrange(); proj.insertPart(proj.songLen, view); songCursor++; editedHead(); }
		}
		return;
	}
	if (tab != Tab::Edit) {
		if (tab == Tab::Mixer) {
			Channel& c = proj.mix[track];
			int v = c.volume - dy;
			if (dy && v >= 0 && v <= PARAM_MAX) { c.volume = v; editedHead(); }
			const int send = c.echo + (rep & key::PadUp ? 1 : 0) - (rep & key::PadDown ? 1 : 0);
			if (send != c.echo && send >= 0 && send <= PARAM_MAX) { c.echo = send; editedHead(); }
			if (down & key::A) { c.mute ^= 1; editedHead(); }
			if (dx) selectTrack((track + dx + proj.tracks()) % proj.tracks());
		}
		return;
	}
	if (track == T_DRUMS && !touchHeld()) { // a filled step goes when A is let go of; holding A opens its pop-up
		if (down & key::A) {
			keyHold = 0;
			keyErase = pat().drums[drumRow][step] != 0;
			if (!keyErase) { setDrum(drumRow, step, level); if (quiet()) hearDrum(drumRow); }
		} else if (keyHold >= 0) {
			const bool off = dx || dy || !(heldKeys & key::A);
			if (off && keyErase) setDrum(drumRow, step, LEVEL_OFF);
			if (off) { keyHold = -1; keyErase = false; }
			else if (++keyHold > 20 && lesson == Lesson::Off) { openHit(); return; }
		}
	}
	if (dx) selectStep(step + dx);
	if (track == T_DRUMS) {
		if (dy) drumRow = DRUM_ROWS[(drumLine(drumRow) + dy + DRUMS) % DRUMS];
		return;
	}
	int by = (rep & key::PadUp ? 1 : 0) - (rep & key::PadDown ? 1 : 0); // circle pad scrolls the roll
	if (by) {
		scrollRoll(bottomRow() + by * 2);
		int r = rowOf(pitch()), lo = bottomRow();
		if (r < lo) pitch() = rows[lo];
		if (r > lo + ROLL_ROWS - 1) pitch() = rows[lo + ROLL_ROWS - 1];
	}
	if (dy) {
		int r = rowOf(pitch()) - dy;
		pitch() = rows[r < 0 ? 0 : r >= rowCount ? rowCount - 1 : r];
		showPitch();
	}
	if (down & key::A) grab(roll().at(step, pitch()) >= 0 ? Grab::Move : Grab::Fresh, step, pitch(), true);
}

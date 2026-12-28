// Overlay pages: project menu, song list, pattern picker, help and confirmations.
#include "app.h"
#include "../platform/audio.h"
#include <cstdio>
#include <cstring>

using namespace ui;
static constexpr int HELP_PAGES = 4;

void App::openMenu(Page p) {
	menuOpen = true;
	fromMenu = picked = false;
	page = p;
	focus = scroll = 0;
	meterBase = keyFromGen = false;
	if (p == Page::Transpose) { // always worked out from these, so trying things out loses nothing
		if (held.mode != Grab::None) drop();
		memcpy(static_cast<void*>(spare.patterns), proj.patterns, sizeof spare.patterns);
		moved = 0;
		movedRoot = proj.root;
		jumped = 0;
	}
	if (p == Page::Instruments) erasing = bank = false;
	if (p == Page::Instruments) focus = adding ? 0 : proj.synth[track - 1].kind;
	if (p == Page::Patterns) { focus = view; scroll = view / 8 > 3 ? view / 8 - 3 : 0; }
	else cardOk = storage::ready();
}
void App::closePage() {
	if (page == Page::Export) { if (exportState == Export::Running) endExport(false); exportState = Export::Idle; page = picked ? Page::Details : Page::Share; focus = picked ? 1 : 0; return; }
	if (page == Page::Share && picked) { page = Page::Details; focus = 1; return; }
	if (page == Page::Details) { hushPick(); picked = false; page = Page::Load; showItem(loadIndex); return; }
	if (page == Page::Transpose) { openMenu(Page::Key); return; }
	if (page == Page::Key && keyFromGen) { page = Page::Generate; keyFromGen = false; focus = 0; regenerate(); return; }
	if (page == Page::Generate) closeGenerator(false);
	if (scene != Scene::Studio || page == Page::Main || page == Page::Patterns || !fromMenu) menuOpen = false;
	else {
		focus = page == Page::Load ? 3 : page == Page::Share ? 4 : 5;
		page = Page::Main;
	}
}
void App::startLesson() { // from HELP
	if (scene == Scene::Studio && dirty) ask(Ask::LessonUnsaved);
	else todo = Todo::Lesson;
}
void App::ask(Ask a) {
	asking = a;
	askFrom = page;
	page = Page::Confirm;
	focus = 0; // the safe choice
}

void App::answer(bool yes) {
	if (asking == Ask::OpenGift) { menuOpen = false; if (yes) openGift(); return; }
	page = askFrom;
	focus = asking == Ask::DeletePattern ? view : asking == Ask::DeleteFile ? 3 : asking == Ask::DeleteSound ? soundAt : asking == Ask::RemoveTrack ? proj.synth[track - 1].kind : 0;
	if (!yes) return;
	switch (asking) {
	case Ask::NewUnsaved: todo = Todo::NewProject; break;
	case Ask::LoadUnsaved: todo = Todo::Load; break;
	case Ask::TitleUnsaved: todo = Todo::Title; break;
	case Ask::Overwrite: todo = Todo::Overwrite; break;
	case Ask::DeleteFile: todo = Todo::DeleteFile; break;
	case Ask::RemoveTrack: removeTrack(); break;
	case Ask::OpenGift: break;
	case Ask::DeleteSound:
		for (int i = soundAt; i + 1 < soundCount; i++) sounds[i] = sounds[i + 1];
		soundCount--;
		erasing = false;
		if (writeSounds()) toast("SOUND DELETED", pal::mint);
		else toast("NO SD CARD - GONE UNTIL YOU QUIT", pal::peach);
		break;
	case Ask::LessonUnsaved: todo = Todo::Lesson; break;
	case Ask::DeletePattern: {
		int gone = view;
		audioStop();
		proj.deletePattern(gone);
		forgetHistory(); // snapshots refer to the old numbering
		allDirty = touched();
		view = gone < proj.patternCount ? gone : proj.patternCount - 1;
		flush();
		selectPattern(view);
		focus = view;
		toast("PATTERN DELETED", pal::mint);
		break;
	}
	}
}

void App::moveList(int dx, int dy, int rows) {
	if (!dx && !dy) return;
	int n = listCount();
	if (dy) focus = (focus + dy + n) % n;
	focus += dx * rows;
	focus = focus < 0 ? 0 : focus >= n ? n - 1 : focus;
	if (focus < scroll) scroll = focus;
	if (focus >= scroll + rows) scroll = focus - rows + 1;
}

void App::menuKeys(uint32_t down, uint32_t rep) {
	activate = down & key::A;
	bool back = down & (key::B | key::Select);
	if ((down & key::Start) && scene == Scene::Studio && !picked && page != Page::Load && page != Page::Export) page == Page::Generate ? listen() : playPause();
	int dx = (rep & (key::Right | key::PadRight) ? 1 : 0) - (rep & (key::Left | key::PadLeft) ? 1 : 0);
	int dy = (rep & (key::Down | key::PadDown) ? 1 : 0) - (rep & (key::Up | key::PadUp) ? 1 : 0);
	if (back) {
		page == Page::Confirm ? answer(false) : closePage();
		return;
	}
	switch (page) {
	case Page::Main:
		if (dx) focus ^= 1;
		focus = (focus + dy * 2 + 8) % 8;
		break;
	case Page::Load: shelfKeys(down, dx, dy); break;
	case Page::Details: detailKeys(down, dx, dy); break;
	case Page::Share: focus = picked ? (focus + (dy != 0)) % 2 : (focus + dy + 3) % 3; break;
	case Page::Export: break;
	case Page::Timing:
		if (down & key::Y) toggleMetronome();
		focus = (focus + dy + 4) % 4;
		if (!dx) break;
		if (focus == 0) setBpm(proj.bpm + dx);
		else if (focus == 1) setMeter((proj.meter + dx + METERS) % METERS);
		else if (focus == 2 && proj.swing + dx >= 0 && proj.swing + dx <= 10) { proj.swing += dx; editedHead(); }
		else if (focus == 3) { proj.swingWide ^= 1; editedHead(); }
		break;
	case Page::Key:
		focus = (focus + dy + 3) % 3;
		if (focus == 0 && dx) setKey((proj.root + dx + 12) % 12, proj.scale);
		if (focus == 1 && dx) setKey(proj.root, (proj.scale + dx + SCALES) % SCALES);
		if (focus == 2 && (dx || (down & key::A))) { proj.fold ^= 1; editedHead(); }
		break;
	case Page::Transpose: if (dx + dy * -12) setTranspose(moved + dx - dy * 12); break;
	case Page::Generate: generatorKeys(down, dx, dy); break;
	case Page::Part: partKeys(down, dx, dy); break;
	case Page::Instruments:
		if (down & key::Y) { bank ^= 1; erasing = false; focus = 0; }
		if ((down & key::X) && bank && soundCount) erasing ^= 1;
		if (dx || dy) focus = (focus + dx + dy * 4 + PRESETS) % PRESETS;
		break;
	case Page::Help:
		if (down & key::A) dx = 1;
		if (down & key::X) { startLesson(); break; }
		helpPage = (helpPage + dx + HELP_PAGES) % HELP_PAGES;
		break;
	case Page::Confirm:
		if (dx || dy) focus ^= 1;
		break;
	case Page::Patterns: {
		int to = focus + dx + dy * 8;
		if (to >= 0 && to < proj.patternCount && to != focus) {
			focus = to;
			if (to / 8 < scroll) scroll = to / 8;
			if (to / 8 > scroll + 3) scroll = to / 8 - 3;
			selectPattern(to);
		}
		if (down & key::A) menuOpen = false;
		break;
	}
	}
}

static void title(const char* s, Color c) {
	card(6, 5, 308, 26, c, pal::violet);
	textC(160, 11, s, pal::ink, 2);
}

// The files on the card, then the demos, for the music player.
int App::songList(int y, int rows, int current) {
	const bool act = activate;
	activate = false;
	int n = listCount(), pick = -1;
	card(6, y, 308, rows * 26 + 6, pal::paper, pal::inkSoft);
	for (int i = 0; i < rows && scroll + i < n; i++) {
		int k = scroll + i, ry = y + 4 + i * 26;
		bool pressed = startedIn(10, ry, 268, 25), sel = pressed || (keysLast && focus == k);
		if (i) gfx::rect(12, ry - 1, 264, 1, pal::mist);
		if (sel || k == current) blob(10, ry, 268, 24, 3, pressed ? pal::pink : k == current ? pal::mint : pal::lemon);
		if (sel && k == current && !pressed) focusRing(12, ry + 2, 264, 20);
		icon(k == current ? S_PLAY : isDemo(k) ? S_LEAD : S_DISK, 24, ry + 12, isDemo(k) ? pal::coral : pal::inkSoft);
		text(38, ry + 9, listName(k), pal::ink);
		if (isDemo(k)) text(272 - textW("DEMO"), ry + 9, "DEMO", pal::coral);
		if ((pressed && touchStarted()) || (act && focus == k)) pick = k;
	}
	int bh = rows * 13 - 5;
	bool up = scroll > 0, dn = scroll + rows < n;
	if (n > rows) {
		if (button(284, y + 6, 24, bh, pal::aqua, "^", -1, up ? Normal : Dim) && up) scroll--;
		if (button(284, y + 10 + bh, 24, bh, pal::aqua, "V", -1, dn ? Normal : Dim) && dn) scroll++;
	}
	if (pick >= 0) focus = pick;
	return pick;
}

void App::drawPatterns() {
	title("PATTERNS", pal::lemon);
	card(6, 38, 308, 120, pal::paper, pal::inkSoft);
	int n = proj.patternCount, rows = (n + 7) / 8;
	char b[32];
	for (int i = scroll * 8; i < n && i < (scroll + 4) * 8; i++) {
		int x = 13 + i % 8 * 34, y = 44 + (i / 8 - scroll) * 28;
		const Pattern& p = proj.patterns[i];
		blob(x, y, 31, 24, 3, pal::ink);
		blob(x + 1, y + 1, 29, 22, 2, p.empty() ? pal::mist : patternColor(i));
		snprintf(b, sizeof b, "%d", i + 1);
		textC(x + 16, y + 6, b, pal::ink);
		for (int k = 0; k < p.bars; k++) gfx::rect(x + 8 + k * 4, y + 17, 3, 3, pal::ink);
		if (startedIn(x, y, 31, 24) && touchStarted()) { focus = i; selectPattern(i); }
		if (i == view) focusRing(x, y, 31, 24);
	}
	bool up = scroll > 0, dn = scroll + 4 < rows;
	if (rows > 4) {
		if (button(287, 43, 21, 52, pal::aqua, "^", -1, up ? Normal : Dim) && up) scroll--;
		if (button(287, 99, 21, 52, pal::aqua, "V", -1, dn ? Normal : Dim) && dn) scroll++;
	}
	auto reveal = [&] { focus = view; if (focus / 8 > scroll + 3) scroll = focus / 8 - 3; };

	bool room = n < MAX_PATTERNS;
	if (button(6, 167, 74, 28, pal::mint, "NEW", -1, room ? Normal : Dim)) { addPattern(false); reveal(); }
	if (button(84, 167, 74, 28, pal::aqua, "COPY", -1, room ? Normal : Dim)) { addPattern(true); reveal(); }
	if (button(162, 167, 74, 28, pal::peach, "CLEAR", -1, pat().empty() ? Dim : Normal) && !pat().empty()) {
		editPattern();
		pat().clear(pat().bars);
		toast("CLEARED. UNDO BRINGS IT BACK", pal::mint);
	}
	if (button(240, 167, 74, 28, pal::pink, "DELETE", -1, n > 1 ? Normal : Dim) && n > 1) ask(Ask::DeletePattern);
	const int bars = pat().bars;
	text(10, 216, "LENGTH", pal::inkSoft);
	if (button(52, 206, 26, 26, pal::paper, "-", -1, bars > 1 ? Normal : Dim) && bars > 1) {
		editPattern();
		pat().removeLastBar();
		clampView();
	}
	snprintf(b, sizeof b, "%d BAR%s", bars, bars == 1 ? "" : "S");
	blob(82, 207, 48, 24, 3, pal::paper);
	textC(106, 216, b, pal::ink);
	if (button(134, 206, 26, 26, pal::paper, "+", -1, bars < MAX_BARS ? Normal : Dim) && bars < MAX_BARS) addBar();
	if (button(200, 206, 114, 26, pal::paper, "DONE")) menuOpen = false;
}

// ---------------------------------------------------------------- timing
void App::setMeter(int m) {
	if (m == proj.meter) return;
	if (!meterBase) { // convert from these every time, so trying a short bar on the way costs nothing
		memcpy(static_cast<void*>(spare.patterns), proj.patterns, sizeof spare.patterns);
		meterBase = true;
	}
	proj.meter = m;
	for (int i = 0; i < MAX_PATTERNS; i++) proj.patterns[i].rebar(spare.patterns[i], proj.barSteps());
	forgetHistory(); // the snapshots are in the old meter
	held.mode = Grab::None;
	step = 0;
	allDirty = touched();
}

void App::drawTiming() {
	const bool f = keysLast;
	char b[24];
	int v;
	title("TIMING", pal::lilac);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	text(16, 47, "TEMPO", pal::inkSoft);
	snprintf(b, sizeof b, "%d BPM", proj.bpm);
	text(304 - textW(b), 47, b, pal::ink);
	if (holdButton(14, 58, 24, 18, pal::aqua, "-")) setBpm(proj.bpm - 1);
	if (slider(50, 63, 220, proj.bpm - BPM_MIN, BPM_MAX - BPM_MIN, pal::aqua, &v, BPM_DEFAULT - BPM_MIN)) setBpm(BPM_MIN + v);
	if (holdButton(282, 58, 24, 18, pal::aqua, "+")) setBpm(proj.bpm + 1);
	if (f && focus == 0) focusRing(48, 58, 224, 18);

	text(16, 86, "TIME SIGNATURE", pal::inkSoft);
	static const uint8_t order[METERS] = {2, 1, 0, 3, 5, 4, 6, 7, 8}; // shown short to long
	for (int i = 0; i < METERS; i++) {
		int m = order[i], x = 13 + i * 33;
		snprintf(b, sizeof b, "%d/%d", METER[m].beats, METER[m].unit);
		if (button(x, 97, 31, 20, proj.meter == m ? pal::lemon : pal::paper, b, -1, proj.meter == m ? Selected : Normal)) setMeter(m);
		if (f && focus == 1 && proj.meter == m) focusRing(x, 97, 31, 20);
	}

	text(16, 128, "SWING", pal::inkSoft);
	snprintf(b, sizeof b, proj.swing ? "%d%%" : "OFF", proj.swing * 10);
	text(199 - textW(b), 128, b, pal::ink);
	if (slider(19, 142, 176, proj.swing, 10, pal::pink, &v, 0)) { proj.swing = v; editedHead(); }
	if (f && focus == 2) focusRing(15, 137, 184, 18);
	for (int w = 0; w < 2; w++)
		if (button(212 + w * 48, 132, 45, 20, proj.swingWide == w ? pal::lemon : pal::paper, w ? "1/8" : "1/16", -1, proj.swingWide == w ? Selected : Normal) && proj.swingWide != w) {
			proj.swingWide = w;
			editedHead();
		}
	if (f && focus == 3) focusRing(212, 132, 93, 20);

	// one bar as it will be played: late steps sit to the right of their grid line
	const int n = proj.barSteps(), beat = proj.beatSteps(), W = 284;
	for (int s = 0, at = 0; s < n; s++) {
		int x = 18 + at * W / (n * 20);
		bool on = now.state == Play::Playing && now.step % n == s;
		gfx::rect(18 + s * W / n, 163, 1, 14, pal::mist);
		gfx::rect(x, s % beat ? 167 : 163, 5, s % beat ? 8 : 12, on ? pal::coral : s % beat ? pal::lilac : pal::violet);
		at += proj.stepUnits(s);
	}
	textC(160, 185, "SHORTER BARS CUT STEPS THAT DON'T FIT", pal::grey);
	if (button(6, 208, 150, 25, metronome ? pal::lemon : pal::paper, metronome ? "METRONOME ON" : "METRONOME OFF", S_METRO, metronome ? Selected : Normal)) toggleMetronome();
	if (button(164, 208, 150, 25, pal::paper, "BACK")) closePage();
}

// ---------------------------------------------------------------- key
void App::setKey(int root, int scale) {
	if (scale && !proj.scale) proj.fold = 1; // showing only the key's notes is the point of choosing one
	proj.root = root;
	proj.scale = scale;
	editedHead();
	if (track != T_DRUMS) { buildRows(); pitch() = rows[rowOf(pitch())]; showPitch(); }
	if (keyFromGen) regenerate(); // hear the same idea in the new key
	if (quiet()) { flush(); audio::send({Command::HitNote, 0, uint8_t(60 + root), LEVEL_MID}); }
}

void App::drawKey() {
	const bool f = keysLast;
	title("KEY", pal::lilac);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	for (int i = 0; i < 12; i++) {
		int x = 12 + i * 25;
		bool sel = proj.scale && proj.root == i, in = proj.scale && proj.inScale(60 + i);
		if (button(x, 44, 22, 24, sel ? pal::coral : in ? pal::lemon : isBlackKey(i) ? pal::lilac : pal::paper, noteLetter(i), -1, sel ? Selected : Normal)) setKey(i, proj.scale ? proj.scale : 1);
		if (f && focus == 0 && proj.root == i) focusRing(x, 44, 22, 24);
	}
	for (int i = 0; i < SCALES; i++) {
		int x = 12 + i % 3 * 100, y = 76 + i / 3 * 24;
		bool sel = proj.scale == i;
		if (button(x, y, 96, 19, sel ? pal::mint : pal::paper, i ? SCALE[i].name : "NO KEY", -1, sel ? Selected : Normal)) setKey(proj.root, i);
		if (f && focus == 1 && sel) focusRing(x, y, 96, 19);
	}
	bool on = proj.scale && proj.fold;
	text(16, 181, "SHOW ONLY NOTES IN THE KEY", proj.scale ? pal::ink : pal::grey);
	if (button(236, 174, 72, 20, on ? pal::lemon : pal::mist, on ? "ON" : "OFF", -1, proj.scale ? Normal : Dim) && proj.scale) { proj.fold ^= 1; editedHead(); }
	if (f && focus == 2) focusRing(236, 174, 72, 20);
	if (keyFromGen) { // the generator is trying notes out in the pattern right now
		if (button(110, 208, 100, 25, pal::paper, "BACK")) closePage();
		return;
	}
	if (button(6, 208, 150, 25, pal::aqua, "TRANSPOSE SONG", S_LEAD)) { openMenu(Page::Transpose); return; }
	if (button(164, 208, 150, 25, pal::paper, "BACK")) closePage();
}

// ---------------------------------------------------------------- transpose
void App::setTranspose(int by) {
	by = by < -12 ? -12 : by > 12 ? 12 : by;
	if (by == moved) return;
	moved = by;
	jumped = proj.transpose(spare.patterns, movedRoot, by);
	forgetHistory(); // the snapshots are in the old key
	allDirty = touched();
	const int was = track;
	for (track = T_LEAD; track < proj.tracks(); track++) { buildRows(); frameNotes(); buildRows(); showPitch(); }
	track = was;
	if (track != T_DRUMS) buildRows();
}
void App::drawTranspose() {
	char b[64];
	title("TRANSPOSE SONG", pal::aqua);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	textC(160, 48, "MOVES EVERY NOTE IN EVERY PATTERN.", pal::inkSoft);
	textC(160, 60, "THE DRUMS STAY AS THEY ARE.", pal::inkSoft);
	snprintf(b, sizeof b, moved > 0 ? "+%d" : "%d", moved);
	textC(161, 80, b, pal::aqua, 3);
	textC(160, 79, b, pal::ink, 3);
	textC(160, 106, moved == 1 || moved == -1 ? "SEMITONE" : "SEMITONES", pal::inkSoft);
	if (holdButton(66, 78, 40, 32, pal::lemon, "-1")) setTranspose(moved - 1);
	if (holdButton(214, 78, 40, 32, pal::lemon, "+1")) setTranspose(moved + 1);
	if (button(16, 78, 44, 32, pal::paper, "-12", -1, moved > -12 ? Normal : Dim)) setTranspose(moved - 12);
	if (button(260, 78, 44, 32, pal::paper, "+12", -1, moved < 12 ? Normal : Dim)) setTranspose(moved + 12);
	int v;
	if (slider(28, 128, 264, moved + 12, 24, pal::aqua, &v, 12)) setTranspose(v - 12);
	gfx::rect(160, 141, 1, 4, pal::inkSoft);
	if (proj.scale) {
		if (moved % 12) snprintf(b, sizeof b, "KEY: %s %s, WAS %s", noteLetter(proj.root), SCALE[proj.scale].name, noteLetter(movedRoot));
		else snprintf(b, sizeof b, "KEY: %s %s", noteLetter(proj.root), SCALE[proj.scale].name);
	} else snprintf(b, sizeof b, "NO KEY SET");
	textC(160, 154, b, pal::ink);
	int names = 0;
	b[0] = 0;
	for (int t = 0; t < proj.synths; t++)
		if (jumped >> t & 1 && names++ < 3) snprintf(b + strlen(b), sizeof b - strlen(b), "%s%s", names > 1 ? ", " : "", trackName(1 + t));
	if (names > 3) snprintf(b, sizeof b, "%d TRACKS", names);
	if (names) {
		textC(160, 172, b, pal::coral);
		textC(160, 184, "SWITCHED OCTAVE TO STAY IN RANGE", pal::coral);
	} else textC(160, 178, "DOUBLE TAP THE SLIDER TO GO BACK TO 0", pal::grey);
	const bool on = now.state == Play::Playing;
	if (button(6, 208, 150, 25, on ? pal::pink : pal::coral, on ? "PAUSE" : "LISTEN", on ? S_PAUSE : S_PLAY)) playPause();
	if (button(164, 208, 150, 25, pal::mint, "DONE", S_CHECK)) closePage();
}

// ---------------------------------------------------------------- instruments
void App::pickPreset(int k, const MySound* own) {
	auto dress = [&] { // in a sound of your own, or back in a plain one
		const int t = track - 1;
		if (own) { proj.synth[t] = own->sound; proj.filter[track] = own->filter; }
		else if (proj.label[t][0]) proj.filter[track] = FILTER_OPEN;
		memset(proj.label[t], 0, sizeof proj.label[t]);
		if (own) strcpy(proj.label[t], own->name);
	};
	if (adding) {
		if (proj.synths >= SYNTHS) return;
		if (held.mode != Grab::None) drop();
		flush();
		proj.addSynth(k);
		allDirty = touched();
		forgetHistory(); // older snapshots know nothing about this track
		track = proj.synths;
		dress();
		rowCount = 0;
		frameNotes();
		selectTrack(track);
		menuOpen = adding = false;
		toast("NEW TRACK ADDED", pal::mint);
	} else {
		proj.synth[track - 1] = PRESET[k].sound;
		dress();
		editedHead();
	}
	if (now.state != Play::Playing) hearNote(pitch());
}
void App::removeTrack() {
	audioStop();
	proj.removeSynth(track - 1);
	for (int i = track - 1; i + 1 < SYNTHS; i++) { pitchOf[i] = pitchOf[i + 1]; lowOf[i] = lowOf[i + 1]; }
	forgetHistory();
	allDirty = touched();
	menuOpen = false;
	rowCount = 0;
	selectTrack(track > proj.synths ? proj.synths : track);
	toast("TRACK REMOVED", pal::mint);
}

void App::drawInstruments() {
	const int current = track == T_DRUMS ? 0 : track - 1; // still drawn while sliding away, when any track may be selected
	title(erasing ? "DELETE WHICH ONE?" : bank ? "MY SOUNDS" : adding ? "ADD INSTRUMENT" : "INSTRUMENT", adding ? pal::mint : TRACK_COLOR[1 + current]);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	const bool act = activate;
	activate = false;
	for (int i = 0; i < PRESETS; i++) {
		int x = 13 + i % 4 * 74, y = 45 + i / 4 * 38;
		if (bank) {
			const bool mine = i < soundCount, save = i == soundCount && !adding && !erasing;
			const bool sel = mine && !adding && !strcmp(proj.label[current], sounds[i].name);
			if (!mine && !save) { // still free
				if (!soundCount && i > 3) continue; // the advice goes here
				blob(x + 2, y + 2, 67, 28, 3, pal::mist);
				if (keysLast && focus == i) focusRing(x, y, 71, 32);
				continue;
			}
			const bool hit = button(x, y, 71, 32, save ? pal::mint : erasing ? pal::pink : sel ? pal::lemon : pal::paper, nullptr, -1, sel ? Selected : Normal, keysLast && focus == i);
			const int sink = startedIn(x, y, 71, 32) ? 2 : 0;
			if (save) { textC(x + 35.5f, y + 7 + sink, "+", pal::ink); textC(x + 35.5f, y + 19 + sink, "SAVE THIS", pal::ink); }
			else { icon(erasing ? S_TRASH : Spr(S_SQUARE + sounds[i].sound.wave), x + 35.5f, y + 10 + sink, pal::inkSoft); textC(x + 35.5f, y + 20 + sink, sounds[i].name, pal::ink); }
			if (!hit && !(act && focus == i)) continue;
			focus = i;
			if (save) todo = Todo::SaveSound;
			else if (erasing) { soundAt = i; ask(Ask::DeleteSound); }
			else pickSound(i);
			return;
		}
		bool sel = !adding && proj.synth[current].kind == i && !proj.label[current][0], hit = button(x, y, 71, 32, sel ? pal::lemon : pal::paper, nullptr, -1, sel ? Selected : Normal, keysLast && focus == i);
		int sink = startedIn(x, y, 71, 32) ? 2 : 0;
		icon(Spr(S_SQUARE + PRESET[i].sound.wave), x + 35.5f, y + 10 + sink, pal::inkSoft);
		textC(x + 35.5f, y + 20 + sink, PRESET[i].name, pal::ink);
		if (hit || (act && focus == i)) { focus = i; pickPreset(i); return; }
	}
	if (bank && !soundCount) textC(160, 120, adding ? "SAVE A SOUND FROM ANOTHER TRACK FIRST" : "KEEP THE SOUND OF THIS TRACK FOR ANY SONG", pal::inkSoft);
	if (button(6, 208, 92, 25, pal::paper, adding ? "BACK" : "DONE")) { closePage(); return; }
	if (button(102, 208, 100, 25, bank ? pal::paper : pal::aqua, bank ? "PRESETS" : "MY SOUNDS", S_LEAD)) { bank ^= 1; erasing = false; focus = 0; return; }
	if (bank) {
		if (button(206, 208, 108, 25, erasing ? pal::lemon : pal::pink, erasing ? "KEEP THEM" : "DELETE", S_TRASH, soundCount ? Normal : Dim) && soundCount) erasing ^= 1;
		return;
	}
	bool can = proj.synths > 1;
	if (!adding && button(206, 208, 108, 25, pal::pink, "REMOVE TRACK", S_TRASH, can ? Normal : Dim) && can) ask(Ask::RemoveTrack);
}

void App::drawMenu() {
	backdrop(320);
	const bool act = activate, f = keysLast;
	if (page != Page::Load) activate = false; // one press activates one thing, even if the page changes below

	switch (page) {
	case Page::Main: {
		title("PROJECT", pal::pink);
		card(6, 37, 308, 36, pal::paper, pal::inkSoft);
		text(16, 44, proj.name, pal::ink);
		char by[NAME_LEN + 8];
		snprintf(by, sizeof by, proj.artist[0] ? "BY %s" : "NO ARTIST YET", proj.artist);
		text(16, 58, by, proj.artist[0] ? pal::inkSoft : pal::grey);
		const char* st = !cardOk ? "NO SD CARD" : dirty ? unkept ? "UNSAVED CHANGES" : "NOT SAVED, BACKUP KEPT" : savedAs[0] ? "SAVED" : "NOT SAVED YET";
		text(304 - textW(st), 44, st, !cardOk || dirty ? pal::coral : pal::inkSoft);
		struct Item { const char* label; int icon; Color c; };
		static const Item items[] = {
			{"RENAME", S_PENCIL, pal::lemon}, {"ARTIST", S_LEAD, pal::lilac}, {"SAVE", S_DISK, pal::mint},
			{"MY PROJECTS", S_FOLDER, pal::aqua}, {"SHARE", S_SHARE, pal::pink}, {"HELP", S_HELP, pal::peach},
			{"NEW PROJECT", S_NEW, pal::paper}, {"TITLE SCREEN", S_HOME, pal::paper},
		};
		for (int i = 0; i < 8; i++) {
			int x = 6 + i % 2 * 158, y = 78 + i / 2 * 32;
			bool hit = button(x, y, 150, 28, items[i].c, items[i].label, items[i].icon, Normal, f && focus == i);
			if (!hit && !(act && focus == i)) continue;
			focus = i;
			switch (i) {
			case 0: todo = Todo::Rename; break;
			case 1: todo = Todo::Artist; break;
			case 2: todo = Todo::Save; break;
			case 3: todo = Todo::OpenList; fromMenu = true; break;
			case 4: page = Page::Share; focus = 0; fromMenu = true; break;
			case 5: page = Page::Help; fromMenu = true; helpPage = 0; break;
			case 7: if (dirty) ask(Ask::TitleUnsaved); else todo = Todo::Title; break;
			case 6: if (dirty) ask(Ask::NewUnsaved); else todo = Todo::NewProject; break;
			}
			break;
		}
		if (button(85, 208, 150, 25, pal::mint, "BACK TO THE MUSIC")) menuOpen = false;
		break;
	}
	case Page::Load: activate = act; drawShelf(); break;
	case Page::Details: activate = act; drawDetails(); break;
	case Page::Patterns: drawPatterns(); break;
	case Page::Share: activate = act; drawShare(); break;
	case Page::Export: activate = act; drawExport(); break;
	case Page::Timing: drawTiming(); break;
	case Page::Key: drawKey(); break;
	case Page::Transpose: drawTranspose(); break;
	case Page::Generate: drawGenerator(); break;
	case Page::Instruments: activate = act; drawInstruments(); break;
	case Page::Part: activate = act; drawPart(); break;
	case Page::Help: {
		static const char* titles[HELP_PAGES] = {"BUTTONS", "TOUCH", "MAKING A SONG", "TIPS"};
		title(titles[helpPage], pal::peach);
		card(6, 38, 308, 162, pal::paper, pal::inkSoft);
		static const char* const rows[3][9][2] = {
			{{"START", "PLAY / PAUSE"}, {"B", "STOP AND REWIND"}, {"A", "ADD OR REMOVE A STEP OR NOTE"},
			 {"A+D-PAD", "SHAPE THE NOTE YOU HOLD"}, {"D-PAD", "MOVE THE CURSOR"}, {"L R", "CHANGE TRACK"},
			 {"X  Y", "NEXT PATTERN, METRONOME"}, {"CIRCLE", "SCROLL NOTES, TEMPO"}, {"SELECT", "PROJECT MENU"}},
			{{"DRUMS", "TAP STEPS, DRAG TO PAINT"}, {"NOTES", "TAP EMPTY SPACE TO ADD"}, {"", "DRAG SIDEWAYS TO STRETCH"},
			 {"", "TAP A NOTE TO REMOVE IT, DRAG TO MOVE"}, {"JAM", "PLAY LIVE, AND RECORD WITH REC"}, {"KEYS", "TAP TO HEAR, DRAG TO SCROLL"},
			 {"NOTE", "SWITCHES TO WHOLE CHORDS"}, {"KEY", "NOTES THAT FIT, AND TRANSPOSE"}, {"GEN", "WRITES CHORDS OR BEATS FOR YOU"}},
			{{"BARS", "+ BAR MAKES A PATTERN LONGER"}, {"TEMPO", "TAP IT FOR SWING, 3/4, METRONOME"}, {"PATTERN", "> THEN + ADDS A NEW ONE"},
			 {"TRACKS", "+ ADDS UP TO 8 INSTRUMENTS"}, {"SONG", "TAP + TO LINE UP PATTERNS"}, {"", "HOLD A PART TO DRAG IT AROUND"},
			 {"LOOP", "SWITCH TO SONG TO HEAR IT ALL"}, {"SHARE", "SEND IT, OR EXPORT WAV AND MIDI"}, {"SLIDERS", "DOUBLE TAP TO RESET ONE"}},
		};
		static const char* tips[] = {
			"A PATTERN CHOSEN WHILE PLAYING DROPS IN", "ON THE NEXT BAR.", "",
			"PROJECTS ARE SAVED ON THE SD CARD IN", "/3DS/CHIPWAVE", "",
			"NO SOUND? DUMP THE DSP FIRMWARE ONCE:", "PRESS L + DOWN + SELECT FOR ROSALINA,", "THEN MISCELLANEOUS > DUMP DSP FIRMWARE.",
		};
		if (helpPage == 3) {
			for (int i = 0; i < 9; i++) text(18, 47 + i * 16, tips[i], i > 5 && !audio::ok() ? pal::coral : pal::ink);
		} else {
			static const Color badge[] = {pal::lemon, pal::mint, pal::aqua};
			for (int i = 0; i < 9; i++) {
				int y = 45 + i * 17;
				if (rows[helpPage][i][0][0]) {
					blob(13, y - 1, 52, 14, 3, pal::ink);
					blob(14, y, 50, 12, 2, badge[helpPage]);
					textC(39, y + 3, rows[helpPage][i][0], pal::ink);
				}
				text(74, y + 3, rows[helpPage][i][1], pal::ink);
			}
		}
		if (button(6, 208, 60, 25, pal::aqua, "<")) helpPage = (helpPage + HELP_PAGES - 1) % HELP_PAGES;
		if (button(254, 208, 60, 25, pal::aqua, ">")) helpPage = (helpPage + 1) % HELP_PAGES;
		if (button(72, 208, 60, 25, pal::paper, "BACK")) closePage();
		if (button(138, 208, 110, 25, pal::lemon, "X: FIRST SONG")) startLesson();
		break;
	}
	case Page::Confirm: {
		static const char* const lines[][3] = {
			{"START A NEW PROJECT?", "YOUR UNSAVED CHANGES WILL BE LOST.", "NEW PROJECT"},
			{"OPEN ANOTHER PROJECT?", "YOUR UNSAVED CHANGES WILL BE LOST.", "OPEN IT"},
			{"LEAVE THE STUDIO?", "YOUR UNSAVED CHANGES WILL BE LOST.", "LEAVE"},
			{"REPLACE SAVED FILE?", "A PROJECT WITH THIS NAME EXISTS.", "REPLACE"},
			{"DELETE THIS PATTERN?", "IT ALSO LEAVES THE SONG. NO UNDO.", "DELETE"},
			{"DELETE FOR GOOD?", "", "DELETE"},
			{"REMOVE THIS TRACK?", "ITS NOTES GO FROM EVERY PATTERN. NO UNDO.", "REMOVE"},
			{"OPEN THE NEW SONG?", "YOUR OWN UNSAVED CHANGES WILL BE LOST.", "OPEN IT"},
			{"START THE LESSON?", "YOUR UNSAVED CHANGES WILL BE LOST.", "START"},
			{"DELETE THIS SOUND?", "SONGS THAT USE IT KEEP THEIR OWN COPY.", "DELETE"},
		};
		const char* const* l = lines[int(asking)];
		card(16, 50, 288, 134, pal::paper, pal::inkSoft, 6);
		textShadow(160 - textW(l[0], 2) / 2, 68, l[0], pal::ink, pal::pink, 2);
		textC(160, 98, asking == Ask::DeleteFile ? spare.name : l[1], pal::inkSoft);
		bool no = button(30, 130, 122, 36, pal::mint, "GO BACK", -1, Normal, f && focus == 0) || (act && focus == 0);
		bool ok = button(168, 130, 122, 36, pal::coral, l[2], -1, Normal, f && focus == 1) || (act && focus == 1);
		if (no || ok) answer(ok && !no);
		break;
	}
	}
}

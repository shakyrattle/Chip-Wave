#include "app.h"
#include "../platform/audio.h"
#include <cstdio>
#include <cstring>

static bool blip = false; // set by any button press, turned into a sound once per frame

void tidyName(const char* from, char (&to)[NAME_LEN + 1]) {
	int n = 0;
	for (const char* c = from; *c && *c != '\n' && n < NAME_LEN; c++) {
		char u = *c >= 'a' && *c <= 'z' ? *c - 32 : *c;
		if (u >= 32 && u <= 95 && (n || u != ' ')) to[n++] = u;
	}
	while (n && to[n - 1] == ' ') n--;
	to[n] = 0;
}
bool App::typeName(char (&name)[NAME_LEN + 1], const char* hint, bool optional) {
	char typed[NAME_LEN + 1], clean[NAME_LEN + 1];
	strcpy(typed, name);
	if (!askName || !askName(typed, sizeof typed, hint, optional)) return false;
	tidyName(typed, clean);
	if (!clean[0] && !optional) { toast("NAME NOT CHANGED", pal::peach); return false; }
	strcpy(name, clean);
	return true;
}

void App::start() {
	cardOk = storage::ready();
	char text[320];
	Settings s;
	if (storage::readSettings(text, sizeof text) &&
	    sscanf(text, "1 %d %d %d %d %d", &s.theme, &s.sounds, &s.preview, &s.follow, &s.tips) == 5 &&
	    s.theme >= 0 && s.theme < 5) {
		settings = s;
		if (const char* a = strstr(text, "\nartist ")) { // missing in settings from before 0.7
			settings.asked = true;
			tidyName(a + 8, settings.artist);
		}
		const char* u = strstr(text, "\nupdates "); // from 0.10 on
		if (u && sscanf(u, "\nupdates %d %d %11s", &settings.updates, &settings.lookedOn, settings.news) < 2) settings.updates = 1;
		if (update::compare(settings.news, CHIPWAVE_VERSION) <= 0) settings.news[0] = 0;
		if (const char* h = strstr(text, "\nlearned ")) { // from 0.19 on
			h += 9;
			for (auto& bits : settings.learned) { char* end; bits = uint16_t(strtoul(h, &end, 16)); if (end == h) break; h = end; }
		}
		const char* v = strstr(text, "\nversion ");
		justUpdated = !v || strcspn(v + 9, "\n") != strlen(CHIPWAVE_VERSION) || strncmp(v + 9, CHIPWAVE_VERSION, strlen(CHIPWAVE_VERSION));
	}
	if (!storage::lastName(lastFile)) lastFile[0] = 0;
	rescueReady = findRescue();
	loadSounds();
	projectNew(proj, "NEW SONG"); // something valid to hold while on the title screen
	allDirty = restStale = true;
	ui::onPress = [] { blip = true; };
}

bool App::writeSettings() {
	char b[320];
	int n = snprintf(b, sizeof b, "1 %d %d %d %d %d\nartist %s\nupdates %d %d %s\nversion %s\n", settings.theme, settings.sounds, settings.preview, settings.follow, settings.tips,
		settings.artist, settings.updates, settings.lookedOn, settings.news, CHIPWAVE_VERSION);
	n += snprintf(b + n, sizeof b - n, "learned");
	for (int bits : settings.learned) n += snprintf(b + n, sizeof b - n, " %x", bits);
	snprintf(b + n, sizeof b - n, "\n");
	return storage::writeSettings(b);
}

// ---------------------------------------------------------------- project lifecycle
void App::adopt() {
	dropBackup(); // whatever was open is saved, or was given up on purpose
	if (lesson != Lesson::Off) endLesson();
	picked = listening = pickDirty = false;
	audio::send({Command::Stop});
	proj = spare;
	allDirty = true;
	dirty = false;
	savedAs[0] = 0;
	forgetHistory();
	held.mode = Grab::None;
	view = step = songCursor = songScroll = 0;
	drumRow = KICK;
	songMode = false;
	meterBase = false;
	audio::send({Command::SetPattern, 0});
}
void App::enterStudio() {
	scene = Scene::Studio;
	sceneTime = 0;
	intro = 0;
	menuOpen = false;
	menuAnim = 0;
	tab = Tab::Edit;
	for (track = T_LEAD; track < proj.tracks(); track++) frameNotes();
	track = T_DRUMS;
}

void App::flush() {
	if (allDirty) audio::publishAll(proj);
	else {
		if (patDirty) audio::publishPattern(view, pat());
		if (headDirty) audio::publishHead(proj);
	}
	allDirty = patDirty = headDirty = false;
}

// ---------------------------------------------------------------- editing
void App::remember(int pattern, const Pattern& before) {
	Snapshot& h = newSnapshot();
	h.kind = Snapshot::Notes;
	h.pattern = int16_t(pattern); // no temporaries: a pattern would strain the stack
	h.data = before;
}
App::Snapshot& App::newSnapshot() {
	Snapshot& h = history[historyTop];
	historyTop = (historyTop + 1) % UNDO;
	if (historyCount < UNDO) historyCount++;
	redoCount = 0; // a new idea replaces what was undone
	h.whole = -1;
	h.pattern = int16_t(restView);
	h.head = rest;
	snapTick = ui::ticks;
	headAt = allTag = -1;
	return h;
}
void App::dropSnapshot() {
	if (!historyCount) return;
	historyTop = (historyTop + UNDO - 1) % UNDO;
	historyCount--;
	gesture = false;
	snapTick = ~0u;
	headAt = allTag = -1;
}
void App::forgetHistory() {
	historyCount = redoCount = 0;
	restStale = true;
	snapTick = ui::ticks; // nothing done this frame can be taken back
	headAt = allTag = -1;
}
int App::headChange(const ProjectHead& a, const ProjectHead& b) const {
	const uint8_t *x = reinterpret_cast<const uint8_t*>(&a), *y = reinterpret_cast<const uint8_t*>(&b);
	for (size_t i = offsetof(ProjectHead, bpm); i < sizeof(ProjectHead); i++) if (x[i] != y[i]) return int(i);
	return -1;
}
const char* App::changeName(int at) const {
	static const struct { size_t from; const char* name; } parts[] = {
		{offsetof(ProjectHead, move), "MOVEMENT"}, {offsetof(ProjectHead, filter), "FILTER"}, {offsetof(ProjectHead, mix), "MIXER"}, {offsetof(ProjectHead, synth), "SOUND"},
		{offsetof(ProjectHead, drum), "DRUM SOUND"}, {offsetof(ProjectHead, kit), "DRUM KIT"}, {offsetof(ProjectHead, songLen), "SONG"}, {offsetof(ProjectHead, patternCount), "PATTERNS"},
		{offsetof(ProjectHead, synths), "TRACKS"}, {offsetof(ProjectHead, root), "KEY"}, {offsetof(ProjectHead, echoTime), "ECHO"}, {offsetof(ProjectHead, swing), "SWING"},
		{offsetof(ProjectHead, meter), "TIME SIGNATURE"}, {offsetof(ProjectHead, bpm), "TEMPO"}};
	if (at >= int(offsetof(ProjectHead, label))) return "SOUND";
	for (auto& p : parts) if (at >= int(p.from)) return p.name;
	return "NOTES";
}
void App::editedHead() {
	headDirty = touched();
	restStale = true;
	const int at = headChange(rest, proj);
	if (at < 0) return;
	const bool touch = ui::touchHeld(), again = headAt >= 0 && historyCount && (touch ? headTouch == touchId : headAt == at && !headTouch && ui::ticks - headTick < 40);
	if (!again && snapTick != ui::ticks) newSnapshot().kind = Snapshot::Head; // else it belongs to a step there already is
	if (!again && history[(historyTop + UNDO - 1) % UNDO].kind != Snapshot::Head) return;
	headAt = at;
	headTouch = touch ? touchId : 0;
	headTick = ui::ticks;
}
void App::rememberAll(int tag) {
	restStale = true;
	if (tag && tag == allTag && historyCount && (tag >= ONCE || ui::ticks - headTick < 60)) { headTick = ui::ticks; return; }
	Snapshot& h = newSnapshot();
	h.kind = Snapshot::All;
	h.pattern = int16_t(view);
	auto at = [&](int i) -> Snapshot& { return history[(historyTop + UNDO - 1 - i) % UNDO]; }; // 0 = this one
	int free = -1, oldest = 0;
	for (int w = 0; w < WHOLES; w++) {
		bool used = false;
		for (int i = 1; i < historyCount; i++) if (at(i).whole == w) { used = true; if (i > oldest) oldest = i; }
		if (!used) free = w;
	}
	if (free < 0) { free = at(oldest).whole; historyCount = oldest; } // makes room: the far past goes
	h.whole = int8_t(free);
	wholes[free] = proj;
	allTag = tag;
	headTick = ui::ticks;
}
void App::editPattern() {
	if (!gesture) {
		gesture = true;
		remember(view, pat());
	}
	patDirty = touched();
	idle = 0;
}
void App::undo() {
	if (!historyCount) { toast("NOTHING TO UNDO", pal::peach); return; }
	held.mode = Grab::None;
	selDrop();
	jamForget();
	historyTop = (historyTop + UNDO - 1) % UNDO;
	historyCount--;
	redoCount++;
	swapHistory(true);
}
void App::redo() {
	if (!redoCount) { toast("NOTHING TO REDO", pal::peach); return; }
	held.mode = Grab::None;
	selDrop();
	jamForget();
	swapHistory(false);
	historyTop = (historyTop + 1) % UNDO;
	historyCount++;
	redoCount--;
}
void App::swapHistory(bool back) { // the present and its snapshot trade places, so it works both ways
	Snapshot& h = history[historyTop];
	auto swap = [](void* p, void* q, size_t n) {
		uint8_t *a = static_cast<uint8_t*>(p), *b = static_cast<uint8_t*>(q);
		for (size_t i = 0; i < n; i++) { const uint8_t was = a[i]; a[i] = b[i]; b[i] = was; }
	};
	if (h.kind == Snapshot::All) jamStop();
	char names[2][NAME_LEN + 1]; // a song keeps its name
	memcpy(names[0], proj.name, sizeof names[0]);
	memcpy(names[1], proj.artist, sizeof names[1]);
	const int tracks = proj.synths, patterns = proj.patternCount, was = view;
	int at;
	if (h.kind == Snapshot::All) {
		swap(&proj, &wholes[h.whole], sizeof proj);
		at = headChange(proj, wholes[h.whole]);
		if (tracks != proj.synths || patterns != proj.patternCount) audioStop();
		allDirty = true;
	} else {
		if (h.kind == Snapshot::Notes) {
			if (h.pattern != view) selectPattern(h.pattern);
			swap(&pat(), &h.data, sizeof(Pattern));
			patDirty = true;
		}
		swap(static_cast<ProjectHead*>(&proj), &h.head, sizeof(ProjectHead));
		at = headChange(proj, h.head);
		headDirty = true;
	}
	memcpy(proj.name, names[0], sizeof names[0]);
	memcpy(proj.artist, names[1], sizeof names[1]);
	if (h.kind == Snapshot::All || patterns != proj.patternCount) { // back to the pattern it was about
		const int to = h.pattern;
		h.pattern = int16_t(was);
		view = to < proj.patternCount ? to : proj.patternCount - 1;
		flush();
		selectPattern(view);
	}
	gesture = meterBase = false;
	restStale = true;
	snapTick = ~0u;
	headAt = allTag = -1;
	touched();
	clampView();
	if (track > proj.synths) track = proj.synths;
	rowCount = 0;
	if (h.kind == Snapshot::All) { const int now = track; for (track = T_LEAD; track < proj.tracks(); track++) { buildRows(); frameNotes(); buildRows(); } track = now; }
	if (track != T_DRUMS) { buildRows(); pitch() = rows[rowOf(pitch())]; showPitch(); }
	char b[40];
	snprintf(b, sizeof b, "%s: %s", back ? "UNDONE" : "REDONE", changeName(at));
	if (at >= 0 || h.kind == Snapshot::All) toast(b, back ? pal::lilac : pal::mint);
}
void App::clampView() {
	if (view >= proj.patternCount) view = proj.patternCount - 1;
	if (step >= pat().steps()) step = pat().steps() - 1;
}
void App::setDrum(int d, int s, int lv) {
	if (pat().drums[d][s] == lv) return;
	editPattern();
	pat().drums[d][s] = uint8_t(lv);
}
void App::hearDrum(int d) {
	flush(); // the preview must use the newest sound
	audio::send({Command::HitDrum, uint8_t(d), uint8_t(level)});
}
void App::hearNote(int p) {
	flush();
	audio::send({Command::HitNote, uint8_t(track - 1), uint8_t(p), uint8_t(level)});
}
void App::selectPattern(int p) {
	jamStop(); // takes belong to the pattern being left
	if (held.mode != Grab::None) drop();
	selDrop();
	flush(); // patDirty belongs to the pattern being left
	view = p;
	clampView();
	idle = 0;
	audio::send({Command::SetPattern, uint8_t(p)});
}
void App::selectTrack(int t) {
	jamSettle();
	if (held.mode != Grab::None) drop();
	selDrop();
	track = t;
	if (t != T_DRUMS) {
		buildRows();
		pitch() = rows[rowOf(pitch())];
		showPitch();
	}
}
void App::selectStep(int s) {
	int n = pat().steps();
	step = (s + n) % n;
	idle = 0;
}
void App::addPattern(bool copy) {
	if (proj.patternCount >= MAX_PATTERNS) { toast("ALL 99 PATTERNS ARE USED", pal::peach); return; }
	jamStop();
	int from = view, at = proj.patternCount;
	flush();
	if (copy) proj.patterns[at] = proj.patterns[from];
	else proj.patterns[at].clear(pat().bars);
	proj.patternCount++;
	view = at;
	patDirty = true;
	editedHead();
	flush();
	selectPattern(at);
	char b[40];
	if (copy) snprintf(b, sizeof b, "PATTERN %d COPIED TO %d", from + 1, at + 1);
	else snprintf(b, sizeof b, "PATTERN %d ADDED", at + 1);
	toast(b, pal::mint);
}
void App::addBar() {
	if (pat().bars >= MAX_BARS) return;
	selDrop();
	editPattern();
	int from = pat().bars - 1;
	pat().bars++;
	pat().copyBar(from, from + 1); // a copy is a better starting point than silence
	step = (from + 1) * bar() + step % bar();
	toast("BAR ADDED, COPIED FROM THE LAST ONE", pal::mint);
}
void App::toggleSlide() { // like the loudness: for the note under the cursor, and the ones to come
	const int i = roll().at(step, pitch());
	sliding = i >= 0 ? !roll().notes[i].slide : !sliding;
	if (i >= 0) { editPattern(); roll().notes[i].slide = sliding; }
	toast(!sliding ? "NO SLIDE" : i >= 0 ? "SLIDES IN FROM THE NOTE BEFORE" : "NEW NOTES WILL SLIDE IN", pal::mint);
}
void App::setLevel(int l) {
	level = l;
	if (track == T_DRUMS) {
		if (const int v = pat().drums[drumRow][step]) setDrum(drumRow, step, hitMake(l, hitTimes(v), hitWhen(v)));
		if (quiet()) hearDrum(drumRow);
	} else {
		int i = roll().at(step, pitch());
		if (i >= 0 && roll().notes[i].level != l) { editPattern(); roll().notes[i].level = l; }
		if (quiet()) hearNote(pitch());
	}
}
void App::frameNotes() { // scroll the piano roll to where the notes are
	const NoteList* l = &roll();
	for (int p = 0; p < proj.patternCount && !l->count; p++) l = &proj.patterns[p].synth[track - 1];
	if (!l->count) { // nothing to frame: open where this instrument sounds best
		low() = PRESET[proj.synth[track - 1].kind].low;
		pitch() = proj.scaleMove(low() + 6, -1);
		return;
	}
	int lo = NOTE_MAX, hi = NOTE_MIN;
	for (int i = 0; i < l->count; i++) {
		if (l->notes[i].pitch < lo) lo = l->notes[i].pitch;
		if (l->notes[i].pitch > hi) hi = l->notes[i].pitch;
	}
	pitch() = lo;
	if (proj.fold && proj.scale) { low() = proj.scaleMove(lo, -2); return; }
	int base = hi - lo > 13 ? lo - 1 : (lo + hi) / 2 - 7;
	low() = base < NOTE_MIN ? NOTE_MIN : base > NOTE_MAX - 13 ? NOTE_MAX - 13 : base;
}

void App::buildRows() {
	if ((held.mode != Grab::None || selMode != Sel::None) && rowCount) return; // rows must not jump under a moving stylus
	bool fold = proj.fold && proj.scale;
	rowCount = 0;
	for (int p = NOTE_MIN; p <= NOTE_MAX; p++) {
		bool show = !fold || proj.inScale(p);
		for (int i = 0; !show && i < roll().count; i++) show = roll().notes[i].pitch == p; // never hide a note that plays
		if (show) rows[rowCount++] = p;
	}
}
int App::rowOf(int p) const {
	int r = 0;
	while (r < rowCount - 1 && rows[r] < p) r++;
	return r;
}
int App::bottomRow() const {
	int r = rowOf(lowOf[track - 1]);
	return r > rowCount - ROLL_ROWS ? rowCount - ROLL_ROWS : r;
}
void App::scrollRoll(int r) {
	r = r > rowCount - ROLL_ROWS ? rowCount - ROLL_ROWS : r;
	low() = rows[r < 0 ? 0 : r];
}
void App::showPitch() {
	int r = rowOf(pitch()), b = bottomRow();
	if (r < b) scrollRoll(r);
	if (r > b + ROLL_ROWS - 1) scrollRoll(r - ROLL_ROWS + 1);
}
const char* App::trackName(int t) {
	static char b[4][16];
	static int turn = 0;
	if (t == T_DRUMS) return "DRUMS";
	if (proj.label[t - 1][0]) return proj.label[t - 1];
	int kind = proj.synth[t - 1].kind, same = 1;
	for (int i = 0; i < t - 1; i++) same += proj.synth[i].kind == kind && !proj.label[i][0];
	if (same == 1) return PRESET[kind].name;
	turn = (turn + 1) % 4;
	snprintf(b[turn], sizeof b[turn], "%s %d", PRESET[kind].name, same);
	return b[turn];
}

// ---- dragging notes: every change is rebuilt from the original, so nothing is lost on the way
void App::grab(Grab g, int s, int p, bool keys) {
	held.mode = g;
	held.keys = keys;
	held.moved = false;
	held.step = s;
	held.pitch = p;
	held.dStep = held.dPitch = held.dLen = 0;
	held.base = roll();
	held.count = 0;
	if (g == Grab::Fresh) {
		static const int8_t shape[int(Stamp::Count)][4] = {{0, -1, -1, -1}, {0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}};
		int len = lastLen > pat().steps() - s ? pat().steps() - s : lastLen;
		for (int8_t o : shape[int(stamp)])
			if (o >= 0) {
				// In a key, chords are stacked from its own notes: root, third, fifth, seventh.
				int q = proj.scale && o ? proj.scaleMove(p, o == 10 ? 6 : o == 7 ? 4 : 2) : p + o;
				if (q <= NOTE_MAX) held.notes[held.count++] = {uint8_t(s), uint8_t(q), uint8_t(len), uint8_t(level), sliding};
			}
		if (held.base.count + held.count > MAX_NOTES) {
			held.mode = Grab::None;
			toast("THIS TRACK IS FULL", pal::peach);
			return;
		}
		editPattern();
		for (int i = 0; i < held.count; i++) roll().add(held.notes[i]);
		if (quiet())
			for (int i = 0; i < held.count; i++) hearNote(held.notes[i].pitch);
	} else {
		int i = held.base.at(s, p);
		if (i < 0) { held.mode = Grab::None; return; }
		held.notes[held.count++] = held.base.notes[i];
		held.base.removeAt(i);
		if (quiet()) hearNote(p);
	}
}
void App::drag(int dStep, int dPitch, int dLen) {
	if (dStep == held.dStep && dPitch == held.dPitch && dLen == held.dLen) return;
	bool newPitch = dPitch != held.dPitch;
	held.dStep = dStep;
	held.dPitch = dPitch;
	held.dLen = dLen;
	held.moved = true;
	// limit the move so a whole chord keeps its shape
	int lo = NOTE_MAX, hi = NOTE_MIN, n = pat().steps();
	for (int i = 0; i < held.count; i++) {
		if (held.notes[i].pitch < lo) lo = held.notes[i].pitch;
		if (held.notes[i].pitch > hi) hi = held.notes[i].pitch;
	}
	if (lo + dPitch < NOTE_MIN) dPitch = NOTE_MIN - lo;
	if (hi + dPitch > NOTE_MAX) dPitch = NOTE_MAX - hi;
	int degrees = 0; // chords move along the key, so they stay in it
	if (proj.scale && held.count > 1)
		for (int q = held.notes[0].pitch; q != held.notes[0].pitch + dPitch;) {
			q += dPitch < 0 ? -1 : 1;
			if (proj.inScale(q)) degrees += dPitch < 0 ? -1 : 1;
		}
	editPattern();
	roll() = held.base;
	for (int i = 0; i < held.count; i++) {
		Note x = held.notes[i];
		int s = x.start + dStep, len = x.len + dLen;
		s = s < 0 ? 0 : s > n - 1 ? n - 1 : s;
		len = len < 1 ? 1 : len > n - s ? n - s : len;
		x.start = s;
		x.len = len;
		x.pitch = proj.scale && held.count > 1 ? proj.scaleMove(x.pitch, degrees) : x.pitch + dPitch;
		roll().add(x);
		if (!i) {
			step = held.keys && dLen ? step : s;
			pitch() = x.pitch;
			if (dLen) lastLen = len;
		}
		if (newPitch && quiet()) hearNote(x.pitch);
	}
}
void App::drop() {
	if (held.mode != Grab::Fresh && held.mode != Grab::None && !held.moved) { // a plain tap removes the note
		editPattern();
		roll() = held.base;
	}
	held.mode = Grab::None;
}

// ---------------------------------------------------------------- transport
void App::setBpm(int bpm) {
	bpm = bpm < BPM_MIN ? BPM_MIN : bpm > BPM_MAX ? BPM_MAX : bpm;
	if (bpm == proj.bpm) return;
	proj.bpm = bpm;
	editedHead();
}
void App::playPause() {
	if (!audio::ok()) { toast("NO SOUND: SEE HELP, THEN FIX IT", pal::peach); return; }
	flush();
	if (now.state != Play::Stopped) audio::send({Command::TogglePause});
	else if (songMode) audio::send({Command::PlaySong, uint8_t(tab == Tab::Song && songCursor < proj.slots() ? songCursor : 0), 1});
	else audio::send({Command::PlayPattern, uint8_t(view)});
}
void App::audioStop() { audio::send({Command::Stop}); }
void App::playSongFrom(int slot) {
	if (!audio::ok()) { playPause(); return; }
	songMode = true;
	flush();
	audio::send({Command::PlaySong, uint8_t(slot), 1});
}
void App::setSongMode(bool song) {
	songMode = song;
	if (now.state == Play::Stopped) return;
	bool resume = now.state == Play::Playing;
	audioStop();
	if (resume) {
		flush();
		if (song) audio::send({Command::PlaySong, 0, 1});
		else audio::send({Command::PlayPattern, uint8_t(view)});
	}
}
void App::toggleMetronome() {
	metronome = !metronome;
	audio::send({Command::SetMetronome, uint8_t(metronome)});
}
void App::toast(const char* msg, Color c) {
	snprintf(toastMsg, sizeof toastMsg, "%s", msg);
	toastColor = c;
	toastTime = 110;
}
void App::backdrop(int w) {
	static const Color base[] = {pal::mist, rgb(0xCDF3E4), rgb(0xFFE3CE), rgb(0xCBEFF6), rgb(0x54366A)};
	static const Color check[] = {rgb(0xE8E1FB), rgb(0xD8F7EA), rgb(0xFFEAD9), rgb(0xD7F4F9), rgb(0x5C3D74)};
	ui::backdrop(w, 240, base[settings.theme], check[settings.theme]);
}

// ---------------------------------------------------------------- frame
void App::update(const Input& real) {
	Input in = real;
	if (restStale) { rest = proj; restStale = false; }
	restView = view;
	sceneTime++;
	if (scene == Scene::Splash) {
		static const uint8_t chime[] = {76, 81, 84, 88}; // played by the real synth
		int t = sceneTime - 60;
		if (t >= 0 && t % 7 == 0 && t / 7 < 4) audio::send({Command::HitNote, 0, chime[t / 7], LEVEL_MID});
		bool skip = sceneTime > 15 && (in.down || in.touching);
		in = Input{};
		in.touching = real.touching; // remembered, so the skipping tap presses nothing
		in.tx = in.ty = -1000;
		if (skip && sceneTime < 60) sceneTime = 60;
		else if (skip || sceneTime > 125) { scene = rescueReady ? Scene::Rescue : settings.asked || !cardOk ? Scene::Title : Scene::Welcome; // without a card the answer would be forgotten
			 intro = 0; }
	} else if (intro < 1) {
		intro += 0.07f;
		if (intro > 1) intro = 1;
	}
	activate = false;
	if (lesson != Lesson::Off) lessonInput(in);
	holdX(in);
	ui::frame(in);
	if (in.touching && !touching) touchId++;
	touching = in.touching;

	audio::poll(now);
	for (int d = 0; d < DRUMS; d++) {
		if (now.drumHits[d] != seenDrums[d]) { seenDrums[d] = now.drumHits[d]; flash[d] = 1; }
		flash[d] *= 0.86f;
	}
	for (int t = 0; t < TRACKS; t++) {
		float l = now.level[t] / 255.0f;
		meter[t] = l > meter[t] ? l : meter[t] * 0.90f;
	}
	updateJam();
	sweepLive(real.cx);
	if (rollLeft && --rollWait <= 0) { rollLeft--; rollWait = 900 / proj.bpm / hitTimes(rollLast) + 1; audio::send({Command::HitDrum, uint8_t(drumRow), uint8_t(hitLevel(rollLast))}); }
	if (kitBeat && --kitBeat % 9 == 0) audio::send({Command::HitDrum, uint8_t(kitBeat == 27 ? KICK : kitBeat == 9 ? SNARE : HAT), LEVEL_MID});
	if (lesson != Lesson::Off) updateLesson();
	bounce = now.state == Play::Playing && now.step % bar() % proj.beatSteps() < 2 ? 1 : 0;
	if (toastTime) toastTime--;
	if (picked) pickTime++;
	menuAnim += ((menuOpen ? 1.0f : 0.0f) - menuAnim) * 0.35f;
	if (menuAnim > 0.99f) menuAnim = 1;
	if (menuAnim < 0.01f) menuAnim = 0;

	if (in.touching) { keysLast = false; idle = 0; }
	if (in.down) { keysLast = true; idle = 0; }
	idle++;
	if (!in.touching && !(in.held & key::A)) gesture = false;

	if (scene == Scene::Splash) return;
	if ((in.down & key::A) && (menuOpen || scene != Scene::Studio)) blip = true;
	if (scene == Scene::Player && !menuOpen) updatePlayer();
	updateNews();
	if (scene == Scene::Link) updateLink();
	if (scene == Scene::Update) updateTrip();
	if (scene == Scene::Rescue) updateRescue();
	if (scene == Scene::Studio && track != T_DRUMS) buildRows();
	if (menuOpen) menuKeys(in.down, in.repeat);
	else switch (scene) {
		case Scene::Studio: studioKeys(in.down, in.repeat, in.held); break;
		case Scene::Title: titleKeys(in.down, in.repeat); break;
		case Scene::Player: playerKeys(in.down, in.repeat); break;
		case Scene::Settings: settingsKeys(in.down, in.repeat); break;
		case Scene::Welcome: welcomeKeys(in.down); break;
		case Scene::Link: linkKeys(in.down, in.repeat); break;
		case Scene::Update: tripKeys(in.down); break;
		case Scene::Rescue: rescueKeys(in.down); break;
		case Scene::Splash: break;
	}

	// Follow the playhead, but never pull the page away from someone who is editing.
	if (scene == Scene::Studio && settings.follow && idle > 150 && now.state == Play::Playing && held.mode == Grab::None && !selecting && !walk && !menuOpen) {
		if (now.song && now.pattern != view && now.pattern < proj.patternCount) { flush(); view = now.pattern; clampView(); }
		if (now.pattern == view && now.step / bar() != step / bar() && now.step < pat().steps()) step = now.step / bar() * bar() + step % bar();
		if (now.song && tab == Tab::Song) songScroll = now.slot / 8 >= 4 ? now.slot / 8 - 3 : 0;
	}
}

void App::drawTop() {
	if (menuOpen && page == Page::Export) { drawExportTop(); return; }
	if (menuOpen && (page == Page::Load || page == Page::Details || (picked && (page == Page::Share || page == Page::Confirm)))) { drawShelfTop(); return; }
	if (menuOpen && page == Page::Help) { drawHelpTop(); return; }
	switch (scene) {
	case Scene::Studio: drawMonitor(); break;
	case Scene::Player: drawPlayerTop(); break;
	case Scene::Welcome: drawWelcomeTop(); break;
	case Scene::Link: drawLinkTop(); break;
	case Scene::Update: drawUpdateTop(); break;
	case Scene::Rescue: drawRescueTop(); break;
	default: drawTitleTop(); break;
	}
}

void App::drawBottom() {
	if (scene == Scene::Splash) { drawSplashBottom(); return; }
	backdrop(320);
	if (menuAnim < 1) {
		gfx::offset(0, (1 - intro) * (1 - intro) * 240);
		ui::enable(!menuOpen && intro >= 1);
		switch (scene) {
		case Scene::Title: drawTitleBottom(); break;
		case Scene::Player: drawPlayerBottom(); break;
		case Scene::Settings: drawSettings(); break;
		case Scene::Welcome: drawWelcome(); break;
		case Scene::Link: drawLinkBottom(); break;
		case Scene::Update: drawUpdateBottom(); break;
		case Scene::Rescue: drawRescueBottom(); break;
		default:
			if (lesson == Lesson::Finale) ui::enable(false); // only the card answers
			drawStudio();
			ui::enable(!menuOpen && intro >= 1);
			if (lesson != Lesson::Off && !menuOpen) drawLesson();
			break;
		}
	}
	if (menuAnim > 0) {
		gfx::offset(0, (1 - menuAnim) * 240);
		ui::enable(menuOpen);
		drawMenu();
		if (lesson != Lesson::Off) drawLessonBar();
		if (lesson != Lesson::Off && menuOpen) drawLesson();
	}
	if (toastTime) {
		// Lands on title areas, so it never hides a button you might want next.
		float up = toastTime > 102 ? (110 - toastTime) / 8.0f : toastTime < 8 ? toastTime / 8.0f : 1;
		int w = ui::textW(toastMsg) + 24;
		gfx::offset(0, (1 - up) * -40);
		ui::card(160 - w / 2, 7, w, 22, toastColor, pal::inkSoft);
		ui::textC(160, 15, toastMsg, pal::ink);
	}
	gfx::offset(0, 0);
	ui::drawWalk();
	if (ui::touchHeld()) { // stylus sparkle: every touch is acknowledged
		float x = ui::touchX(), y = ui::touchY();
		int r = 5 + ui::ticks / 4 % 3;
		gfx::rect(x - 1, y - r - 3, 2, 3, pal::coral);
		gfx::rect(x - 1, y + r, 2, 3, pal::coral);
		gfx::rect(x - r - 3, y - 1, 3, 2, pal::coral);
		gfx::rect(x + r, y - 1, 3, 2, pal::coral);
	}
	if (blip && settings.sounds && (menuOpen || scene != Scene::Studio)) audio::send({Command::Blip, 84});
	blip = false;
	flush();
}

void App::report(FileResult r, const char* success) {
	switch (r) {
	case FileResult::Ok: toast(success, pal::mint); break;
	case FileResult::NoCard: toast("NO SD CARD - CAN'T DO THAT NOW", pal::peach); break;
	case FileResult::IoError: toast("SD CARD ERROR - NOT COMPLETED", pal::peach); break;
	case FileResult::NewerVersion: toast("MADE WITH A NEWER CHIP WAVE", pal::peach); break;
	case FileResult::NotAProject: toast("THAT ISN'T A CHIP WAVE FILE", pal::peach); break;
	case FileResult::Corrupt: toast("THAT PROJECT FILE IS DAMAGED", pal::peach); break;
	}
}

bool App::afterFrame() {
	pumpExport();
	if (pickDirty && (todo != Todo::None || page != Page::Details || !menuOpen)) keepPick(); // before `spare` is used for something else
	if (todo == Todo::None) keepSafe();
	Todo t = todo;
	todo = Todo::None;
	if (t != Todo::None) meterBase = false; // these may reuse `spare`
	if (settingsWaiting && t == Todo::None) { settingsWaiting = false; writeSettings(); }
	switch (t) {
	case Todo::None: break;
	case Todo::Quit: return false;
	case Todo::Restart: restart = true; return false;
	case Todo::ExportWav:
	case Todo::ExportMidi: cardOk = storage::ready(); beginExport(t == Todo::ExportWav); break;
	case Todo::KeepGift: keepGift(); break;
	case Todo::Pick: cardOk = storage::ready(); pickSong(); break;
	case Todo::RenamePick: renamePick(); break;
	case Todo::ArtistPick: {
		char artist[NAME_LEN + 1];
		strcpy(artist, spare.artist[0] ? spare.artist : settings.artist);
		if (!typeName(artist, "Who made this song?", true) || !strcmp(artist, spare.artist)) break;
		strcpy(spare.artist, artist);
		pickDirty = true;
		keepPick();
		break;
	}
	case Todo::Relist: cardOk = storage::ready(); relist(); break;
	case Todo::Rescue: {
		rescueReady = false;
		adopt();
		strcpy(savedAs, rescueFrom);
		touched(); // still unsaved, so the backup is made again right away
		sinceEdit = 1000;
		enterStudio();
		toast("WELCOME BACK! REMEMBER TO SAVE", pal::mint);
		break;
	}
	case Todo::Rename: {
		char name[NAME_LEN + 1];
		strcpy(name, proj.name);
		if (!typeName(name, "Name your project", false) || !strcmp(name, proj.name)) break;
		strcpy(proj.name, name);
		editedHead();
		break;
	}
	case Todo::Artist: {
		char artist[NAME_LEN + 1];
		strcpy(artist, proj.artist[0] ? proj.artist : settings.artist); // a head start for songs that have none
		if (!typeName(artist, "Who made this song?", true) || !strcmp(artist, proj.artist)) break;
		strcpy(proj.artist, artist);
		editedHead();
		break;
	}
	case Todo::DefaultArtist:
		typeName(settings.artist, "Your artist name", true);
		if (scene == Scene::Settings) todo = Todo::SaveSettings;
		break;
	case Todo::Save:
	case Todo::Overwrite: {
		cardOk = storage::ready();
		if (cardOk && t == Todo::Save && strcmp(savedAs, proj.name) && storage::exists(proj.name)) {
			ask(Ask::Overwrite);
			menuOpen = true; // the lesson saves without the menu
			break;
		}
		FileResult r = storage::save(proj);
		if (r == FileResult::Ok) { dirty = false; strcpy(savedAs, proj.name); dropBackup(); }
		report(r, "PROJECT SAVED!");
		break;
	}
	case Todo::OpenList:
	case Todo::OpenPlayer:
		cardOk = storage::ready();
		fileCount = storage::list(files, storage::LIST_MAX);
		focus = scroll = 0;
		picked = false;
		if (t == Todo::OpenList) { menuOpen = true; page = Page::Load; shelf = 0; break; }
		scene = Scene::Player;
		sceneTime = 0;
		intro = 0;
		playing = wanted = -1;
		gap = 0;
		break;
	case Todo::NewProject: {
		char name[NAME_LEN + 1] = "NEW SONG";
		for (int i = 2; i < 100 && storage::exists(name); i++) snprintf(name, sizeof name, "NEW SONG %d", i);
		projectNew(spare, name);
		strcpy(spare.artist, settings.artist);
		adopt();
		enterStudio();
		toast("FRESH START!", pal::mint);
		break;
	}
	case Todo::SaveSound: {
		char name[NAME_LEN + 1];
		snprintf(name, sizeof name, "%s", trackName(track));
		if (typeName(name, "Name this sound (11 letters)", false)) saveSound(name);
		break;
	}
	case Todo::Lesson: cardOk = storage::ready(); beginLesson(); break;
	case Todo::Continue:
	case Todo::Load: {
		FileResult r = FileResult::Ok;
		const char* file = t == Todo::Continue ? lastFile : listName(loadIndex);
		bool demo = t == Todo::Continue ? !lastFile[0] : isDemo(loadIndex);
		if (demo) projectDemo(spare, t == Todo::Continue ? 0 : loadIndex - fileCount);
		else r = storage::load(file, spare);
		if (r == FileResult::Ok) {
			adopt();
			// If the file was renamed on a PC the names differ, and saving will ask first.
			char own[NAME_LEN + 1];
			storage::fileName(proj.name, own);
			if (!demo && !strcmp(file, own)) strcpy(savedAs, proj.name);
			enterStudio();
		}
		report(r, demo ? "DEMO LOADED!" : "PROJECT LOADED!");
		break;
	}
	case Todo::PlayTrack: {
		FileResult r = FileResult::Ok;
		if (isDemo(wanted)) projectDemo(spare, wanted - fileCount);
		else r = storage::load(listName(wanted), spare, false);
		if (r != FileResult::Ok) { audioStop(); playing = -1; report(r, ""); break; }
		adopt();
		flush();
		playing = wanted;
		gap = 0;
		audio::poll(now);
		seenFinished = now.finished;
		audio::send({Command::PlaySong, 0, uint8_t(repeatOne)});
		break;
	}
	case Todo::DeleteFile: {
		char name[NAME_LEN + 1];
		strcpy(name, listName(loadIndex));
		const bool open = openInStudio(name);
		FileResult r = storage::erase(name);
		report(r, "PROJECT DELETED");
		if (open && r == FileResult::Ok) { savedAs[0] = 0; touched(); } // still open, no longer on the card
		picked = false;
		page = Page::Load;
		showItem(loadIndex);
		relist();
		break;
	}
	case Todo::Title:
		audioStop();
		dropBackup();
		dirty = false;
		if (metronome) toggleMetronome();
		if (!storage::lastName(lastFile)) lastFile[0] = 0;
		scene = Scene::Title;
		sceneTime = 1000;
		intro = 0;
		menuOpen = false;
		menuAnim = 0;
		break;
	case Todo::SaveSettings:
		if (!writeSettings()) toast("NO SD CARD - KEPT UNTIL YOU QUIT", pal::peach);
		break;
	}
	return true;
}

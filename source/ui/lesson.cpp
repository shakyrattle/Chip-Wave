// The first song: Blip points, the player taps, and a few minutes later there is a beat, a band and a whole song.
// It runs in the real studio on a real project. Only the glowing parts answer, so nothing can go wrong.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace ui;

static constexpr int KICKS[] = {0, 4, 8, 12}, SNARES[] = {4, 12};
static constexpr struct { uint8_t step, root; } CHORD[] = {{0, 57}, {8, 53}}; // A minor, F major
static constexpr Note BASS[] = {{0, 45, 2, LEVEL_MID}, {3, 45, 2, LEVEL_MID}, {6, 45, 2, LEVEL_SOFT}, {8, 41, 2, LEVEL_MID}, {11, 41, 2, LEVEL_MID}, {14, 43, 2, LEVEL_SOFT}};
static constexpr struct { uint8_t step, pitch; } IDEA[] = {{0, 76}, {4, 79}, {6, 81}, {8, 84}, {12, 81}, {10, 79}, {14, 76}, {2, 72}}; // what the A button plays
static constexpr int MELODY_NOTES = 5, HATS_ENOUGH = 12, SONG_PARTS = 6, CHEER = 45;
static constexpr Box GRID = {28, 60, 288, 140}, SKIP = {276, 3, 41, 26}, PLAY = {3, 3, 34, 26};

static bool in(const Box& b, int x, int y, int more = 0) { return x >= b.x - more && x < b.x + b.w + more && y >= b.y - more && y < b.y + b.h + more; }

static int lastHat(const Pattern& p) { int s = 15; while (s && !p.drums[HAT][s]) s--; return s; }
static constexpr Box KEEP = {242, 208, 72, 25};
static Box styleBox(int i) { return {13 + i % 4 * 74, 43 + i / 4 * 23, 71, 19}; } // as on the generator page
static Box partBox(int i) { return {8 + i % 8 * 36, 57, 33, 24}; }                  // as in the SONG tab
static int hatCount(const Pattern& p) { int n = 0; for (int s = 0; s < 16; s++) n += p.drums[HAT][s] != 0; return n; }

void App::beginLesson() { // `spare` becomes the song
	char name[NAME_LEN + 1] = "MY FIRST SONG";
	for (int i = 2; i < 100 && storage::exists(name); i++) snprintf(name, sizeof name, "MY FIRST SONG %d", i);
	projectNew(spare, name);
	strcpy(spare.artist, settings.artist);
	spare.bpm = 108;
	spare.root = 9;
	spare.scale = 2; // A minor, showing only its notes: a melody can't go wrong
	spare.fold = 1;
	spare.mix[T_LEAD].echo = 4;
	adopt();
	enterStudio();
	page = Page::Main;
	if (metronome) toggleMetronome();
	sliding = false;
	lessonTouch = Tap::None;
	robot = lessonWait = 0;
	drumGen = {};
	lessonGo(Lesson::Kick);
}
void App::skipLesson() {
	if (menuOpen && page == Page::Generate) closeGenerator(false);
	menuOpen = false;
	endLesson();
	toast("HAVE FUN! THE LESSON LIVES IN HELP", pal::mint);
}
void App::endLesson() {
	lesson = Lesson::Off;
	level = LEVEL_MID;
	stamp = Stamp::Note;
	lastLen = 2;
	robot = 0;
	if (held.mode != Grab::None) drop();
}
void App::lessonGo(Lesson l) {
	lesson = l;
	lessonTime = 0;
	poked = false;
	focus = 0;
	if (!lessonPage()) menuOpen = false;
	level = l == Lesson::Hats ? LEVEL_SOFT : LEVEL_MID;
	stamp = l == Lesson::Chords ? Stamp::Major : Stamp::Note; // "major" follows the key
	lastLen = l == Lesson::Chords ? 8 : 2;
	if (l == Lesson::Chords) { low() = 50; pitch() = CHORD[0].root; buildRows(); step = 0; }
	if (l == Lesson::Melody) { low() = 69; pitch() = IDEA[0].pitch; buildRows(); step = 0; }
	if (l == Lesson::LeadTab) { // Blip can't help joining in
		editPattern();
		for (const Note& n : BASS) pat().synth[T_BASS - 1].add(n);
	}
}

// What still has to be touched, and the part of the screen that stays bright.
int App::lessonSpots(Box (&spot)[8]) {
	int n = 0;
	switch (lesson) {
	case Lesson::Kick: for (int s : KICKS) if (!pat().drums[KICK][s]) spot[n++] = drumCell(KICK, s); break;
	case Lesson::Snare: for (int s : SNARES) if (!pat().drums[SNARE][s]) spot[n++] = drumCell(SNARE, s); break;
	case Lesson::Play: spot[n++] = PLAY; break;
	case Lesson::ChordTab: spot[n++] = {3 + T_CHORDS * 56, 33, 54, 14}; break;
	case Lesson::LeadTab: spot[n++] = {3 + T_LEAD * 56, 33, 54, 14}; break;
	case Lesson::Chords: for (auto& c : CHORD) if (roll().at(c.step, c.root) < 0) spot[n++] = rollCell(c.root, c.step, 8); break;
	case Lesson::Hold: spot[n++] = drumCell(HAT, lastHat(pat())); break;
	case Lesson::Roll: { const Box b = hitBox(); for (int i : {2, 1, 3}) spot[n++] = {b.x + 41 + i * 37, b.y + 28, 34, 18}; break; }
	case Lesson::Patterns: spot[n++] = {179, 3, 26, 26}; break;
	case Lesson::Copy: spot[n++] = {84, 167, 74, 28}; break;
	case Lesson::DrumTab: spot[n++] = {3, 33, 54, 14}; break;
	case Lesson::Gen: spot[n++] = {125, 202, 31, 13}; break;
	case Lesson::Style: for (int i = 0; i < STYLES; i++) spot[n++] = styleBox((i + 5) % STYLES); break;
	case Lesson::Keep: spot[n++] = KEEP; break;
	case Lesson::SongTab: spot[n++] = {258, 221, 60, 16}; break;
	case Lesson::Pick: spot[n++] = partBox(0); break;
	case Lesson::Parts: spot[n++] = partBox(proj.slots()); break;
	case Lesson::PlaySong: spot[n++] = {238, 182, 74, 28}; break;
	default: break;
	}
	return n;
}
Box App::lessonLight() {
	Box spot[8];
	if (lessonPage() != menuOpen) return {0, 31, menuOpen ? 320 : 0, menuOpen ? 209 : 0}; // a page is on its way in or out
	switch (lesson) {
	case Lesson::Hold: return {4, drumCell(HAT, 0).y - 2, 312, 15};
	case Lesson::Roll: { const Box b = hitBox(); return {b.x - 2, b.y - 6, b.w + 4, b.h + 9}; }
	case Lesson::Copy:
	case Lesson::Keep: return {4, 36, 312, 201};
	case Lesson::Style: return {8, 39, 304, 50};
	case Lesson::Pick:
	case Lesson::Parts: return {4, 53, 312, 112};
	case Lesson::Kick: return {4, drumCell(KICK, 0).y - 2, 312, 15};
	case Lesson::Snare: return {4, drumCell(SNARE, 0).y - 2, 312, 15};
	case Lesson::Hats: return {4, drumCell(HAT, 0).y - 2, 312, 15};
	case Lesson::Chords:
	case Lesson::Melody: return {4, 53, 312, 148};
	case Lesson::ChordTab:
	case Lesson::LeadTab:
	case Lesson::DrumTab:
	case Lesson::Gen:
	case Lesson::SongTab:
	case Lesson::PlaySong: if (lessonSpots(spot)) return {spot[0].x - 2, spot[0].y - 2, spot[0].w + 4, spot[0].h + 4}; break;
	default: break;
	}
	return {0, 31, 0, 0};
}

bool App::lessonDone() {
	Box spot[8];
	if (touchHeld() || held.mode != Grab::None) return false;
	switch (lesson) {
	case Lesson::Play: return now.state == Play::Playing || (poked && !audio::ok()); // no sound must not mean no lesson
	case Lesson::Hats: return hatCount(pat()) >= HATS_ENOUGH;
	case Lesson::ChordTab: return track == T_CHORDS;
	case Lesson::LeadTab: return track == T_LEAD;
	case Lesson::Melody: return roll().count >= MELODY_NOTES;
	case Lesson::Hold: return hitOpen;
	case Lesson::Roll: return hitTimes(pat().drums[drumRow][step]) > 1;
	case Lesson::Patterns: return menuOpen;
	case Lesson::Copy: return proj.patternCount > 1;
	case Lesson::DrumTab: return track == T_DRUMS;
	case Lesson::Gen: return menuOpen;
	case Lesson::Style: return poked;
	case Lesson::Keep: return !menuOpen;
	case Lesson::SongTab: return tab == Tab::Song;
	case Lesson::Pick: return poked && view == 0;
	case Lesson::Parts: return proj.slots() >= SONG_PARTS;
	case Lesson::PlaySong: return (now.state == Play::Playing && now.song) || (poked && !audio::ok());
	case Lesson::Finale: return false;
	default: return !lessonSpots(spot);
	}
}

// Before anything else sees the input: only the glowing parts get through, a near miss counts as a hit,
// and the A button becomes a tap on the next one.
void App::lessonInput(Input& i) {
	const uint32_t down = i.down;
	const bool touch = i.touching, idleHand = !lessonWait && intro >= 1 && menuAnim == (menuOpen ? 1 : 0);
	i.down = i.repeat = i.held = 0;
	Box spot[8];
	if (down & key::Select && lesson != Lesson::Finale) { skipLesson(); lessonTouch = Tap::None; if (touch) i.tx = i.ty = -1000; return; }
	else if (lesson == Lesson::Finale) {
		if (down & (key::Right | key::Down | key::PadRight | key::PadDown)) focus = (focus + 1) % 3;
		if (down & (key::Left | key::Up | key::PadLeft | key::PadUp)) focus = (focus + 2) % 3;
		if (down) keysLast = true;
		if (down & key::A && idleHand && !touch) activate = true;
		if (!touch) lessonTouch = Tap::None;
		else if (lessonTouch == Tap::None) lessonTouch = Tap::Free;
		if (lessonTouch != Tap::None && lessonTouch != Tap::Free) { i.tx = i.ty = -1000; }
		return;
	} else if ((down & key::A || (down & key::Start && (lesson == Lesson::Play || lesson == Lesson::PlaySong))) && idleHand && !touch && !robot) {
		robot = 5; // presses for three frames, then lets go
		int n = lessonSpots(spot);
		if (lesson == Lesson::Hold) robot = 30; // a long press
		if (lesson == Lesson::Parts && view != (proj.slots() > 3)) spot[0] = partBox(view ? 0 : 1); // first more of one pattern, then of the other
		if (n) { robotX = robotTo = spot[0].x + (lesson == Lesson::Chords ? 8 : spot[0].w / 2); robotY = spot[0].y + spot[0].h / 2; }
		else if (lesson == Lesson::Hats) {
			const Box a = drumCell(HAT, 0), z = drumCell(HAT, 15);
			robotY = a.y + 5;
			robot = 0;
			if (!hatCount(pat())) { robot = 26; robotX = a.x + 5; robotTo = z.x + 5; } // the whole swipe
			else for (int s = 0; s < 16; s++) if (!pat().drums[HAT][s]) { const Box c = drumCell(HAT, s); robotX = robotTo = c.x + 5; robot = 5; break; }
		} else if (lesson == Lesson::Melody) {
			robot = 0;
			for (auto& d : IDEA) if (roll().at(d.step, d.pitch) < 0) { const Box c = rollCell(d.pitch, d.step, 1); robotX = robotTo = c.x + 8; robotY = c.y + 4; robot = 5; break; }
		} else robot = 0;
		robotLen = robot;
	}
	if (robot) {
		robot--;
		if (touch) lessonTouch = Tap::Dead;
		poked = true;
		i.touching = robot > 1;
		i.tx = robotX + (robotTo - robotX) * (robotLen - 1 - robot) / (robotLen > 6 ? robotLen - 3 : 100);
		if (robotLen > 6 && i.tx > robotTo) i.tx = robotTo;
		i.ty = robotY;
		return;
	}
	if (!touch) { lessonTouch = Tap::None; return; }
	const Box row = drumCell(HAT, 0);
	if (lessonTouch == Tap::None) {
		lessonTouch = Tap::Dead;
		const int n = idleHand ? lessonSpots(spot) : 0;
		if (in(SKIP, i.tx, i.ty)) lessonTouch = Tap::Free;
		if (idleHand && lesson == Lesson::Parts) for (int k = 0; k <= proj.slots(); k++) if (in(partBox(k), i.tx, i.ty, 1)) lessonTouch = Tap::Free; // any part may be picked, or carried
		if (idleHand && lesson == Lesson::Keep && (in({8, 40, 304, 66}, i.tx, i.ty) || in({198, 109, 109, 19}, i.tx, i.ty) || in({82, 208, 74, 25}, i.tx, i.ty))) lessonTouch = Tap::Free; // more styles, energy, fill, ROLL
		for (int more : {0, 7}) // exact hits first, then near ones
			for (int k = 0; k < n && lessonTouch == Tap::Dead; k++)
				if (in(spot[k], i.tx, i.ty, more)) { lessonTouch = Tap::Spot; tapX = spot[k].x + (lesson == Lesson::Chords ? 8 : spot[k].w / 2); tapY = spot[k].y + spot[k].h / 2; break; }
		if (idleHand && lesson == Lesson::Melody && in(GRID, i.tx, i.ty)) lessonTouch = Tap::Free;
		if (idleHand && lesson == Lesson::Hats && in({row.x - 40, row.y - 7, 320, row.h + 14}, i.tx, i.ty)) { // start on a gap, or the swipe would erase
			int best = -1;
			for (int s = 0; s < 16; s++) {
				const int mid = drumCell(HAT, s).x + 6;
				if (!pat().drums[HAT][s] && (best < 0 || abs(mid - i.tx) < abs(drumCell(HAT, best).x + 6 - i.tx))) best = s;
			}
			if (best >= 0) { lessonTouch = Tap::Swipe; i.tx = drumCell(HAT, best).x + 6; i.ty = row.y + 5; return; }
		}
	}
	switch (lessonTouch) {
	case Tap::Spot: i.tx = tapX; i.ty = tapY; poked = true; break;
	case Tap::Swipe: { const int last = drumCell(HAT, 15).x + 6; i.tx = i.tx < row.x + 6 ? row.x + 6 : i.tx > last ? last : i.tx; i.ty = row.y + 5; break; }
	case Tap::Free: // a note may be stretched, but not off the grid
		if (lesson == Lesson::Melody && held.mode != Grab::None) {
			i.tx = i.tx < GRID.x ? GRID.x : i.tx > GRID.x + GRID.w - 1 ? GRID.x + GRID.w - 1 : i.tx;
			i.ty = i.ty < GRID.y ? GRID.y : i.ty > GRID.y + GRID.h - 1 ? GRID.y + GRID.h - 1 : i.ty;
		}
		break;
	default: i.tx = i.ty = -1000; break;
	}
}

void App::updateLesson() {
	lessonTime++;
	toastTime = 0; // Blip does the talking, and the bar has to stay readable
	if (lessonWait) {
		static const uint8_t yay[] = {76, 81, 88};
		if (settings.sounds && lessonWait > CHEER - 18 && (CHEER - lessonWait) % 6 == 0) audio::send({Command::Blip, yay[(CHEER - lessonWait) / 6]});
		if (!--lessonWait) lessonGo(Lesson(int(lesson) + 1));
	} else if (lessonDone()) {
		if (lesson == Lesson::Patterns || lesson == Lesson::Gen) lessonGo(Lesson(int(lesson) + 1)); // the page is already there
		else lessonWait = CHEER;
	}
}

// ---------------------------------------------------------------- bottom screen
static void arrow(int x, int y, bool up) { // points at the next thing to touch
	const int bob = abs(int(ticks / 4 % 8) - 4);
	y += up ? bob : -bob;
	for (int pass = 0; pass < 2; pass++)
		for (int k = 0; k < 7; k++) {
			const int w = (pass ? 1 : 3) + k * 2, yy = up ? y + k : y - k;
			gfx::rect(x - w / 2, yy - (pass ? 0 : 1), w, pass ? 1 : 3, pass ? pal::coral : pal::white);
		}
	gfx::rect(x - 3, up ? y + 7 : y - 13, 7, 7, pal::white);
	gfx::rect(x - 2, up ? y + 7 : y - 12, 5, 6, pal::coral);
}

void App::drawLessonBar() {
	static const char* const todoText[] = {"", "TAP THE 4 GLOWING BOXES", "PRESS PLAY", "TAP THE 2 GLOWING BOXES", "SWIPE ALONG THE WHOLE ROW", "HOLD DOWN THIS HI-HAT", "TAP X2, X3 OR X4", "TAP CHORDS", "TAP THE 2 GLOWING BARS",
		"TAP LEAD", "DRAW 5 NOTES, ANYWHERE", "TAP PATTERN 1", "TAP COPY", "TAP DRUMS", "TAP GEN", "TAP ANY STYLE", "TRY MORE, THEN TAP KEEP", "TAP SONG", "TAP THE FIRST PART", "", "PRESS PLAY", "THAT'S A SONG!"};
	static const char* const cheers[] = {"", "BOOM!", "HEAR THAT?", "GROOVY!", "SO SMOOTH!", "THERE IT IS!", "TRRRT!", "HERE WE GO!", "LOVELY!", "YOUR TURN!", "BRAVO!", "", "NOW THERE ARE TWO!", "BACK TO THE BEAT!", "", "NICE CHOICE!", "FRESH BEAT!", "THE BIG PICTURE!", "GOT IT!", "WHAT A LINE-UP!", "HERE IT COMES!", ""};
	char b[32];
	const bool narrow = lesson == Lesson::Patterns && !menuOpen; // the pattern button shows where it always is
	if (narrow && button(179, 3, 26, 26, patternColor(view), "1")) openMenu(Page::Patterns);
	const int w = narrow ? 134 : 231;
	blob(41, 3, w, 26, 4, pal::ink);
	blob(43, 5, w - 4, 22, 3, lessonWait ? pal::mint : pal::paper);
	const char* s = lessonWait ? cheers[int(lesson)] : todoText[int(lesson)];
	if (lesson == Lesson::Melody && !lessonWait && roll().count) {
		const int left = MELODY_NOTES - roll().count;
		snprintf(b, sizeof b, left > 1 ? "%d MORE NOTES" : "ONE MORE NOTE", left);
		s = b;
	}
	if (lesson == Lesson::Hold && !lessonWait && poked && !touchHeld() && !robot) s = "KEEP HOLDING, DON'T LET GO!";
	if (lesson == Lesson::Parts && !lessonWait) {
		const int left = SONG_PARTS - proj.slots();
		snprintf(b, sizeof b, left > 1 ? "TAP +  %d MORE PARTS" : "TAP +  ONE MORE PART", left);
		s = b;
	}
	textC(41 + w / 2, 13 - (lessonWait && lessonWait / 6 % 2), s, pal::ink);
	if (lesson != Lesson::Finale && button(SKIP.x, SKIP.y, SKIP.w, SKIP.h, pal::paper, "SKIP")) skipLesson();
}

void App::drawLesson() { // over the studio
	const Box l = lessonLight();
	const Color shade = fade(pal::inkDeep, 0.5f);
	const float glow = 0.45f + 0.35f * sinf(ticks * 0.12f);
	if (!l.w) gfx::rect(0, 31, 320, 209, shade);
	else {
		gfx::rect(0, 31, 320, l.y - 31, shade);
		gfx::rect(0, l.y + l.h, 320, 240 - l.y - l.h, shade);
		gfx::rect(0, l.y, l.x, l.h, shade);
		gfx::rect(l.x + l.w, l.y, 320 - l.x - l.w, l.h, shade);
	}
	if (lesson == Lesson::Finale) { drawFinale(); return; }
	if (lessonWait || lessonPage() != menuOpen) return;
	Box spot[8];
	const int n = lessonSpots(spot);
	for (int i = 0; i < n; i++) {
		const Box& s = spot[i];
		if (lesson == Lesson::Chords) {
			for (auto& c : CHORD) { // three ghosts: the notes one tap will add
				const Box r = rollCell(c.root, c.step, 8);
				if (r.x != s.x) continue;
				for (int k : {0, 2, 4}) { const Box g = rollCell(proj.scaleMove(c.root, k), c.step, 8); gfx::rect(g.x + 1, g.y + 1, g.w - 3, g.h - 2, fade(TRACK_COLOR[T_CHORDS], glow)); }
			}
		} else if (lesson == Lesson::Kick || lesson == Lesson::Snare) gfx::rect(s.x, s.y, s.w, s.h, fade(pal::coral, glow));
		if (lesson != Lesson::Style || i == int(ticks / 24 % STYLES)) focusRing(s.x, s.y, s.w, s.h); // one after the other: any of them will do
	}
	if (lesson == Lesson::Hold && hitHold > 0) gfx::rect(spot[0].x, spot[0].y - 5, spot[0].w * hitHold / 20, 3, pal::coral); // almost there
	if (n && lesson != Lesson::Style && !(lesson == Lesson::Hold && hitHold > 0)) arrow(spot[0].x + spot[0].w / 2, spot[0].y < 50 ? spot[0].y + spot[0].h + 5 : spot[0].y - 6, spot[0].y < 50);
	if (lesson == Lesson::Hats && !touchHeld()) { // a sparkle shows the way
		const Box a = drumCell(HAT, 0), z = drumCell(HAT, 15);
		const float k = (lessonTime % 80) / 55.0f;
		const int x = a.x + 6 + int((z.x - a.x) * (k > 1 ? 1 : k));
		for (int i = 0; i < 16; i++) if (!pat().drums[HAT][i] && drumCell(HAT, i).x <= x) { const Box c = drumCell(HAT, i); gfx::rect(c.x, c.y, c.w, c.h, fade(DRUM_COLOR[HAT], 0.8f)); }
		arrow(x, a.y + a.h + 5, true);
	}
}

void App::drawFinale() {
	const bool act = activate;
	activate = false;
	const float up = scenery::easeOutBack(lessonTime / 20.0f);
	const int y = 46 + int((1 - up) * 200);
	card(30, y, 260, 150, pal::paper, pal::violet, 6);
	textShadow(160 - textW("YOU MADE A SONG!", 2) / 2, y + 14, "YOU MADE A SONG!", pal::ink, pal::pink, 2);
	textC(160, y + 38, proj.name, pal::inkSoft);
	if (lessonTime < 20) return; // still flying in
	struct { int x, y, w; Color c; const char* label; int icon; } const b[] = {
		{46, y + 54, 228, pal::mint, "SAVE IT", S_DISK}, {46, y + 98, 90, pal::lemon, "NAME IT", S_PENCIL}, {144, y + 98, 130, pal::aqua, "KEEP BUILDING", -1}};
	for (int i = 0; i < 3; i++) {
		if (!button(b[i].x, b[i].y, b[i].w, 36, b[i].c, b[i].label, b[i].icon, Normal, keysLast && focus == i) && !(act && focus == i)) continue;
		if (i == 1) { todo = Todo::Rename; continue; }
		endLesson();
		if (!i) todo = Todo::Save;
		else toast("IT'S ALL YOURS. HAVE FUN!", pal::mint);
		return;
	}
}

// ---------------------------------------------------------------- top screen
void App::drawCoach() {
	static const char* const words[][5] = {
		{},
		{"FIRST, A BEAT!", "", "THE BOXES PLAY FROM LEFT TO RIGHT.", "TAP THE GLOWING ONES TO ADD A KICK DRUM.", "(OR PRESS A, AND I'LL TAP FOR YOU!)"},
		{"NOW PRESS PLAY", "IT GOES ROUND AND ROUND, SO YOU CAN", "HEAR EVERYTHING YOU ADD RIGHT AWAY.", "", "IT'S ALREADY THE START OF A SONG!"},
		{"BOOM... CLACK!", "THE MUSIC KEEPS PLAYING WHILE YOU WORK.", "ADD A SNARE TO ANSWER THE KICK.", "", ""},
		{"MAKE IT TICK", "HI-HATS KEEP THE TIME.", "PUT YOUR STYLUS DOWN AND SWIPE ALONG", "THE ROW TO PAINT ALL OF THEM.", ""},
		{"HOLD FOR A SURPRISE", "A STEP CAN DO MORE THAN PLAY ONCE.", "PUT YOUR STYLUS ON THE LAST HI-HAT,", "AND KEEP IT THERE FOR A MOMENT.", ""},
		{"ROLL IT!", "A ROLL PLAYS A FEW FAST HITS IN ONE STEP.", "PICK HOW MANY YOU WANT.", "", "TIME MAKES A HIT COME EARLY OR LATE."},
		{"MEET THE BAND", "EVERY INSTRUMENT HAS ITS OWN TRACK,", "UP AT THE TOP OF THE TOUCH SCREEN.", "THE NEXT ONE PLAYS CHORDS.", ""},
		{"ADD SOME CHORDS", "HERE, HIGHER UP MEANS A HIGHER NOTE,", "AND LONGER BARS ARE LONGER NOTES.", "ONE TAP ADDS A WHOLE CHORD!", ""},
		{"OOPS, I JOINED IN!", "I COULDN'T RESIST ADDING A BASS LINE.", "", "NOW IT ONLY NEEDS A MELODY.", "THAT ONE IS UP TO YOU!"},
		{"YOU'RE THE STAR", "TAP ANYWHERE YOU LIKE. ONLY NOTES THAT", "FIT ARE SHOWN, SO NONE IS WRONG.", "CHANGED YOUR MIND? TAP A NOTE AGAIN", "TO TAKE IT AWAY."},
		{"NICE LOOP! NOW...", "ALL OF THIS IS CALLED A PATTERN.", "A SONG HAS A FEW OF THEM, SO IT CAN", "CHANGE AS IT GOES ON.", "THEY ALL LIVE BEHIND THIS BUTTON."},
		{"MAKE A SECOND ONE", "A COPY STARTS WITH EVERYTHING YOU HAVE.", "THEN YOU CHANGE WHAT YOU LIKE, AND THE", "FIRST ONE STAYS AS IT IS.", ""},
		{"PATTERN 2 IS YOURS", "SAME CHORDS, SAME MELODY.", "LET'S GIVE IT A BEAT OF ITS OWN!", "", "GO BACK TO THE DRUMS."},
		{"NEED AN IDEA?", "GEN IS SHORT FOR GENERATOR. IT WRITES", "BEATS FOR THE DRUMS, AND CHORDS OR", "BASS LINES FOR THE OTHER TRACKS.", ""},
		{"PICK A STYLE", "HOUSE? FUNK? TRAP?", "TAP ONE, AND IT PLAYS RIGHT AWAY.", "", ""},
		{"LIKE IT?", "TRY OTHER STYLES. ENERGY MAKES IT BUSIER,", "AND ROLL MAKES A NEW ONE LIKE IT.", "", "TAP KEEP WHEN IT MAKES YOU DANCE."},
		{"NOW, A WHOLE SONG!", "TWO PATTERNS ARE ENOUGH TO START.", "YOU PUT THEM IN ORDER IN THE SONG TAB,", "IN THE CORNER OF THE TOUCH SCREEN.", ""},
		{"THIS IS YOUR SONG", "EACH BOX IS A PART. IT PLAYS THE PATTERN", "WITH ITS NUMBER, FROM LEFT TO RIGHT.", "", "TAP A PART TO CHOOSE ITS PATTERN."},
		{"LINE THEM UP", "+ ADDS THE PATTERN YOU CHOSE. TAP A 1", "OR A 2 FIRST TO SWITCH BETWEEN THEM.", "", "HOLD A PART TO DRAG IT SOMEWHERE ELSE."},
		{"FROM THE TOP!", "THIS PLAY BUTTON PLAYS THE WHOLE SONG,", "ONE PART AFTER THE OTHER.", "", "READY? LET'S HEAR IT!"},
		{"THAT'S YOUR SONG!", "A BEAT, A BAND, TWO PATTERNS AND A", "WHOLE SONG, ALL MADE BY YOU.", "SAVE IT! HELP HAS A PAGE ABOUT EVERYTHING", "ELSE YOU CAN DO."},
	};
	const char* const* w = words[int(lesson)];
	const bool glad = lessonWait || lesson == Lesson::Finale, hop = glad ? ticks / 8 % 2 : bounce > 0 || ticks % 64 < 32;
	scenery::chip(20, 152 - (hop ? glad ? 10 : 3 : 0), 4, hop, ticks % 220 < 8);
	card(112, 120, 280, 112, pal::paper, pal::violet, 6);
	gfx::rect(106, 176, 7, 6, pal::ink); // points at Blip
	gfx::rect(108, 178, 6, 2, pal::paper);
	textShadow(124, 129, w[0], pal::ink, pal::pink, 2);
	for (int i = 1; i < 5; i++) {
		char b[48];
		const char* s = w[i];
		if (lesson == Lesson::Kick && i == 1) {
			if (settings.artist[0]) snprintf(b, sizeof b, "HI %s! LET'S MAKE A SONG.", settings.artist);
			else snprintf(b, sizeof b, "HI! LET'S MAKE YOUR FIRST SONG TOGETHER.");
			s = b;
		}
		text(124, 140 + i * 13, s, pal::inkSoft);
	}
	static const struct { const char* name; Lesson from; } part[] = {{"BEAT", Lesson::Kick}, {"BAND", Lesson::ChordTab}, {"PATTERNS", Lesson::Patterns}, {"SONG", Lesson::SongTab}, {"", Lesson::Finale}};
	const int at = int(lesson) + (lessonWait > 0); // how far along
	for (int i = 0; i < 4; i++) {
		const int x = 124 + i * 65, from = int(part[i].from), steps = int(part[i + 1].from) - from, done = at < from ? 0 : at - from > steps ? steps : at - from;
		blob(x, 209, 61, 15, 2, pal::ink);
		gfx::rect(x + 2, 211, 57, 11, at >= from && done < steps ? pal::white : pal::mist);
		gfx::rect(x + 2, 211, 57 * done / steps, 11, pal::mint);
		if (done < steps && at >= from && ticks / 16 % 2) gfx::rect(x + 2 + 57 * done / steps, 211, 57 / steps, 11, pal::lemon);
		textC(x + 31, 213, part[i].name, at >= from ? pal::ink : pal::grey);
	}
	if (lesson == Lesson::Finale) scenery::confetti(lessonTime);
}

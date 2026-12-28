// Working on many notes or hits at once: draw a box, then move, copy, paste, delete or vary what is inside.
#include "app.h"
#include "../platform/audio.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace ui;

// Hits are kept as notes too: the pitch is the line on screen, the length is the hit's value.
// A row is that line, or a place in the piano roll's rows.
const char* App::selNames(int n) const { return track == T_DRUMS ? n == 1 ? "HIT" : "HITS" : n == 1 ? "NOTE" : "NOTES"; }
int App::selRow() const { return track == T_DRUMS ? drumLine(drumRow) : rowOf(pitchOf[track - 1]); }

void App::selStart() {
	if (held.mode != Grab::None) drop();
	hitOpen = false;
	selecting = true;
	selClear();
}
void App::selStop() {
	selDrop();
	selClear();
	selecting = false;
	boxing = 0;
}
void App::selClear() {
	chosen.count = 0;
	selMode = Sel::None;
	memset(selHit, 0, sizeof selHit);
	selView = view;
	selTrack = track;
}
void App::selSettle() { // forgets what isn't there (any more)
	int n = 0;
	memset(selHit, 0, sizeof selHit);
	for (int i = 0; i < chosen.count; i++) {
		Note& c = chosen.item[i];
		if (chosen.drums) {
			c.len = pat().drums[DRUM_ROWS[c.pitch]][c.start];
			if (!c.len || c.start >= pat().steps()) continue;
			selHit[DRUM_ROWS[c.pitch]][c.start] = true;
		} else {
			const int k = roll().at(c.start, c.pitch);
			if (k < 0 || roll().notes[k].start != c.start) continue;
			c = roll().notes[k];
		}
		chosen.item[n++] = c;
	}
	chosen.count = n;
}
void App::selCheck() { // the song may have changed in some other way
	if (selView != view || selTrack != track) selClear();
	else if (selMode == Sel::None) selSettle();
}
bool App::isChosen(const Note& n) const {
	for (int i = 0; i < chosen.count; i++) if (chosen.item[i].start == n.start && chosen.item[i].pitch == n.pitch) return true;
	return false;
}
void App::selBox(int s0, int r0, int s1, int r1) {
	if (s0 > s1) { const int s = s0; s0 = s1; s1 = s; }
	if (r0 > r1) { const int r = r0; r0 = r1; r1 = r; }
	chosen.drums = track == T_DRUMS;
	chosen.count = 0;
	selView = view;
	selTrack = track;
	if (chosen.drums) {
		for (int r = r0; r <= r1; r++)
			for (int s = s0; s <= s1 && s < pat().steps(); s++)
				if (const int v = pat().drums[DRUM_ROWS[r]][s]) chosen.item[chosen.count++] = {uint8_t(s), uint8_t(r), uint8_t(v), 0};
	} else
		for (int i = 0; i < roll().count; i++) {
			const Note& n = roll().notes[i];
			if (n.start <= s1 && n.start + n.len > s0 && n.pitch >= rows[r0] && n.pitch <= rows[r1]) chosen.item[chosen.count++] = n;
		}
	selSettle();
}
void App::selAll() {
	const int n = track == T_DRUMS ? DRUMS : rowCount, had = chosen.count;
	selBox(0, 0, pat().steps() - 1, n - 1);
	if (chosen.count == had) selClear(); // again: nothing
	else if (pat().bars > 1) toast("EVERYTHING ON THIS TRACK, IN ALL BARS", pal::mint);
}

// ---- moving: always worked out from how it was when it was picked up
void App::selLift(int s, int row, bool keys) {
	selMode = Sel::Move;
	selKeys = keys;
	selS = s;
	selR = row;
	selDs = selDp = 0;
	lifted = chosen;
	liftBase = pat();
	for (int i = 0; i < lifted.count; i++) {
		const Note& c = lifted.item[i];
		if (lifted.drums) liftBase.drums[DRUM_ROWS[c.pitch]][c.start] = 0;
		else if (const int k = liftBase.synth[track - 1].at(c.start, c.pitch); k >= 0) liftBase.synth[track - 1].removeAt(k);
	}
}
void App::selPlace(int ds, int dp) { // dp: lines for drums, semitones for notes
	if (!lifted.count) return;
	int first = MAX_STEPS, last = 0, lo = 127, hi = 0;
	for (int i = 0; i < lifted.count; i++) {
		const Note& c = lifted.item[i];
		if (c.start < first) first = c.start;
		if (c.start > last) last = c.start;
		if (c.pitch < lo) lo = c.pitch;
		if (c.pitch > hi) hi = c.pitch;
	}
	const int n = pat().steps(), bottom = lifted.drums ? 0 : NOTE_MIN, top = lifted.drums ? DRUMS - 1 : NOTE_MAX;
	ds = first + ds < 0 ? -first : last + ds > n - 1 ? n - 1 - last : ds;
	dp = lo + dp < bottom ? bottom - lo : hi + dp > top ? top - hi : dp;
	if (ds == selDs && dp == selDp) return;
	const bool other = dp != selDp;
	int degrees = 0; // in a key, the whole group walks along it
	const bool along = !lifted.drums && proj.scale && lifted.count > 1;
	if (along) {
		const int from = track == T_DRUMS || selR >= rowCount ? lo : rows[selR], dir = dp < 0 ? -1 : 1;
		for (int q = from; q != from + dp;) { q += dir; degrees += proj.inScale(q) ? dir : 0; }
		while (degrees && (proj.scaleMove(lo, degrees) == proj.scaleMove(lo, degrees - dir) || proj.scaleMove(hi, degrees) == proj.scaleMove(hi, degrees - dir))) degrees -= dir;
	}
	selDs = ds;
	selDp = dp;
	editPattern();
	if (lifted.drums) memcpy(pat().drums, liftBase.drums, sizeof liftBase.drums);
	else roll() = liftBase.synth[track - 1];
	chosen = lifted;
	for (int i = 0; i < chosen.count; i++) {
		Note& c = chosen.item[i];
		c.start = uint8_t(c.start + ds);
		if (lifted.drums) { c.pitch = uint8_t(c.pitch + dp); pat().drums[DRUM_ROWS[c.pitch]][c.start] = c.len; continue; }
		c.pitch = uint8_t(along ? proj.scaleMove(c.pitch, degrees) : c.pitch + dp);
		if (c.start + c.len > n) c.len = uint8_t(n - c.start);
		roll().add(c);
	}
	selSettle();
	if (other && quiet() && chosen.count) lifted.drums ? hearDrum(DRUM_ROWS[chosen.item[0].pitch]) : hearNote(chosen.item[0].pitch);
}
void App::selDrop() { selMode = Sel::None; boxing = 0; } // also when Y is still down: the track may be another one now

// ---- the stylus: `s` and `row` are the cell it is on
void App::selTouch(int s, int row) {
	step = s;
	const int k = track == T_DRUMS ? 0 : roll().at(s, rows[row]);
	const bool on = track == T_DRUMS ? selHit[DRUM_ROWS[row]][s] : k >= 0 && isChosen(roll().notes[k]);
	if (on) { selLift(s, row, false); return; }
	selMode = Sel::Box;
	selKeys = false;
	selS = selS1 = s;
	selR = selR1 = row;
	selBox(s, row, s, row);
}
void App::selDrag(int s, int row) {
	if (selKeys) return;
	if (selMode == Sel::Move) selPlace(s - selS, track == T_DRUMS ? row - selR : rows[row] - rows[selR]);
	else if (selMode == Sel::Box && (s != selS1 || row != selR1)) selBox(selS, selR, selS1 = s, selR1 = row);
}

// ---- the buttons: Y and the D-Pad draw a box, holding A is the hand that carries it
bool App::selHand(uint32_t down, uint32_t heldKeys, int dx, int dy) { // true: nothing else may use these buttons
	const bool drums = track == T_DRUMS;
	auto cursor = [&](int s, int row) {
		const int last = pat().steps() - 1; // it may stand beside what it carries
		step = s < 0 ? 0 : s > last ? last : s;
		row = row < 0 ? 0 : row >= (drums ? DRUMS : rowCount) ? (drums ? DRUMS : rowCount) - 1 : row;
		if (drums) drumRow = DRUM_ROWS[row];
		else { pitch() = rows[row]; showPitch(); }
	};
	const int most = drums ? DRUMS - 1 : rowCount - 1, up = drums ? dy : -dy;
	if (down & key::Y && !(heldKeys & key::A)) boxing = 1; // a tap is still the metronome
	if (boxing) {
		if (!(heldKeys & key::Y)) { if (boxing == 1) toggleMetronome(); selDrop(); return true; }
		if (!dx && !dy) return true;
		if (boxing == 1) {
			if (!selecting) selStart();
			boxing = 2;
			selMode = Sel::Box;
			selKeys = true;
			selS = selS1 = step;
			selR = selR1 = selRow();
		}
		const int s = selS1 + dx, r = selR1 + up;
		selS1 = s < 0 ? 0 : s >= pat().steps() ? pat().steps() - 1 : s;
		selR1 = r < 0 ? 0 : r > most ? most : r;
		cursor(selS1, selR1);
		selBox(selS, selR, selS1, selR1);
		return true;
	}
	if (!selecting) return false;
	if (!(heldKeys & key::A)) {
		if (selMode != Sel::None && selKeys) selDrop();
		if (down & key::B) { selStop(); return true; }
		return false;
	}
	if (down & key::A) {
		const int s = step, r = selRow(), k = drums ? 0 : roll().at(s, pitch());
		if (!(drums ? selHit[drumRow][s] : k >= 0 && isChosen(roll().notes[k]))) selBox(s, r, s, r);
	}
	if (down & key::X) { selDrop(); selCopy(); }
	if (down & key::Y) { selDrop(); selPaste(); }
	if (down & key::B) { selDrop(); selDelete(); }
	if ((dx || dy) && chosen.count) {
		if (selMode != Sel::Move) selLift(step, selRow(), true);
		int dp = selDp;
		if (drums) dp += dy;
		else {
			const int from = rows[selR < rowCount ? selR : rowCount - 1], r = rowOf(from + selDp) + up;
			if (r >= 0 && r < rowCount) dp = rows[r] - from;
		}
		selPlace(selDs + dx, dp);
		cursor(selS + selDs, drums ? selR + selDp : rowOf(rows[selR] + selDp));
	}
	return true;
}

// ---- what can be done with it
void App::selCopy() {
	if (!chosen.count) { toast("FIRST DRAW A BOX AROUND SOMETHING", pal::peach); return; }
	clip = chosen;
	int first = MAX_STEPS;
	for (int i = 0; i < clip.count; i++) if (clip.item[i].start < first) first = clip.item[i].start;
	for (int i = 0; i < clip.count; i++) clip.item[i].start = uint8_t(clip.item[i].start - first / bar() * bar()); // counted from its bar
	char b[48];
	snprintf(b, sizeof b, "%d %s COPIED. NOW PASTE ANYWHERE!", clip.count, selNames(clip.count));
	toast(b, pal::mint);
}
void App::selPaste() {
	if (!clip.count) { toast("COPY SOMETHING FIRST", pal::peach); return; }
	if (clip.drums != (track == T_DRUMS)) { toast(clip.drums ? "THOSE WERE DRUMS. PICK THE DRUM TRACK" : "THOSE WERE NOTES. PICK AN INSTRUMENT", pal::peach); return; }
	const int n = pat().steps(), page = step / bar() * bar();
	int first = 2 * MAX_STEPS, end = 0;
	for (int i = 0; i < clip.count; i++) {
		const Note& c = clip.item[i];
		if (c.start < first) first = c.start;
		if (c.start + (clip.drums ? 1 : c.len) > end) end = c.start + (clip.drums ? 1 : c.len);
	}
	const int beat = proj.beatSteps(), span = (end - first + beat - 1) / beat * beat;
	// The same place in this bar, or right after it when that is where it came from.
	int at = page;
	for (; first + at < n; at += span) {
		bool same = true;
		for (int i = 0; i < clip.count && same; i++) {
			const Note& c = clip.item[i];
			if (c.start + at >= n) continue;
			if (clip.drums) same = pat().drums[DRUM_ROWS[c.pitch]][c.start + at] == c.len;
			else { const int k = roll().at(c.start + at, c.pitch); same = k >= 0 && roll().notes[k].start == c.start + at; }
		}
		if (!same) break;
	}
	if (first + at >= n) { toast("NO ROOM AFTER IT. PICK ANOTHER BAR", pal::peach); return; }
	editPattern();
	chosen.drums = clip.drums;
	chosen.count = 0;
	selView = view;
	selTrack = track;
	for (int i = 0; i < clip.count; i++) {
		Note c = clip.item[i];
		if (c.start + at >= n) continue;
		c.start = uint8_t(c.start + at);
		if (clip.drums) pat().drums[DRUM_ROWS[c.pitch]][c.start] = c.len;
		else {
			if (c.start + c.len > n) c.len = uint8_t(n - c.start);
			if (!roll().add(c)) continue;
		}
		chosen.item[chosen.count++] = c;
	}
	selSettle();
	step = first + at;
	if (!clip.drums && chosen.count) { buildRows(); pitch() = chosen.item[0].pitch; showPitch(); }
	char b[48];
	if (chosen.count < clip.count) snprintf(b, sizeof b, "%d PASTED, %d DIDN'T FIT", chosen.count, clip.count - chosen.count);
	else snprintf(b, sizeof b, "%d %s PASTED. DRAG TO MOVE", chosen.count, selNames(chosen.count));
	toast(b, chosen.count < clip.count ? pal::peach : pal::mint);
}
void App::selDelete() {
	if (!chosen.count) { toast("FIRST DRAW A BOX AROUND SOMETHING", pal::peach); return; }
	editPattern();
	for (int i = 0; i < chosen.count; i++) {
		const Note& c = chosen.item[i];
		if (chosen.drums) pat().drums[DRUM_ROWS[c.pitch]][c.start] = 0;
		else if (const int k = roll().at(c.start, c.pitch); k >= 0) roll().removeAt(k);
	}
	char b[48];
	snprintf(b, sizeof b, "%d %s DELETED", chosen.count, selNames(chosen.count));
	toast(b, pal::peach);
	selClear();
}
void App::drawSelTools() {
	const int y = 202, h = 13;
	const Style st = chosen.count ? Normal : Dim;
	if (button(6, y, 30, h, pal::lemon, "ALL")) selAll();
	if (button(38, y, 37, h, pal::aqua, "COPY", -1, st)) selCopy();
	if (button(77, y, 42, h, pal::aqua, "PASTE", -1, clip.count && clip.drums == (track == T_DRUMS) ? Normal : Dim)) selPaste();
	if (button(121, y, 30, h, pal::pink, "DEL", -1, st)) selDelete();
	if (button(153, y, 38, h, pal::mint, "VARY")) { openVary(); return; }
	if (button(193, y, 25, h, pal::lemon, nullptr, S_CHECK, Selected)) selStop();
}
void App::drawSelBox(int x, int y, int w, int h) {
	gfx::rect(x, y, w, h, fade(pal::lemon, 0.3f));
	for (int k = 0; k < 2; k++) {
		const Color c = k ? pal::coral : pal::white;
		const int o = k ? 0 : 1;
		gfx::rect(x - o, y - o, w + 2 * o, 2, c);
		gfx::rect(x - o, y + h - 2 + o, w + 2 * o, 2, c);
		gfx::rect(x - o, y, 2, h, c);
		gfx::rect(x + w - 2 + o, y, 2, h, c);
	}
}

// ---------------------------------------------------------------- variations
void App::openVary() {
	if (held.mode != Grab::None) drop();
	selDrop();
	const bool drums = track == T_DRUMS;
	bool any = false;
	if (drums) for (auto& d : pat().drums) for (int s = 0; s < pat().steps(); s++) any |= d[s] != 0;
	else any = roll().count;
	if (!any) { toast("NOTHING TO VARY YET", pal::peach); return; }
	variation.whole = !chosen.count;
	memcpy(variation.hit, selHit, sizeof variation.hit);
	for (int i = 0; i < MAX_NOTES; i++) variation.note[i] = !drums && i < roll().count && isChosen(roll().notes[i]);
	variation.seed = ticks;
	genBase = pat();
	genPlaying = false;
	openMenu(Page::Vary);
	vary();
	if (audio::ok() && now.state != Play::Playing) listen();
}
void App::vary() {
	for (int i = 0; i < 12; i++, variation.seed = variation.seed * 31 + 7) { // some rolls find nothing to do
		pat() = genBase;
		if (variation.apply(pat(), proj, track) && memcmp(&pat(), &genBase, sizeof(Pattern))) break;
	}
	patDirty = true;
	idle = 0;
}
void App::varyKeys(uint32_t down, int dx) {
	if (down & key::A) { closeGenerator(true); return; }
	if (down & key::Y) listen();
	if (down & key::X) { variation.seed = variation.seed * 31 + ticks; vary(); }
	const int to = variation.amount + dx;
	if (dx && to >= 0 && to < 3) { variation.amount = uint8_t(to); vary(); }
}
void App::drawVary() {
	const bool drums = track == T_DRUMS;
	card(6, 5, 308, 26, pal::mint, pal::violet);
	textC(160, 11, "VARIATION", pal::ink, 2);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	static const char* const names[] = {"A LITTLE", "SOME", "A LOT"};
	text(16, 50, "CHANGE", pal::inkSoft);
	for (int i = 0; i < 3; i++) {
		const bool sel = variation.amount == i;
		if (button(58 + i * 83, 44, 80, 19, sel ? pal::lemon : pal::paper, names[i], -1, sel ? Selected : Normal, keysLast && sel) && !sel) { variation.amount = uint8_t(i); vary(); }
	}
	// Before and after, one above the other. What is new stands out.
	const Pattern& after = pat();
	const int steps = genBase.steps(), beat = proj.beatSteps();
	auto px = [&](int s) { return 14 + s * 292 / steps; };
	int lo = NOTE_MAX, hi = NOTE_MIN;
	if (!drums) for (const Pattern* p : {static_cast<const Pattern*>(&genBase), &after}) for (int i = 0; i < p->synth[track - 1].count; i++) {
		const int q = p->synth[track - 1].notes[i].pitch;
		if (q < lo) lo = q;
		if (q > hi) hi = q;
	}
	for (int half = 0; half < 2; half++) {
		const Pattern &p = half ? after : genBase, &other = half ? genBase : after;
		const int y = half ? 145 : 80, h = 49;
		text(16, y - 11, half ? "NOW" : "BEFORE", pal::inkSoft);
		if (!half) { const char* what = variation.whole ? "THE WHOLE TRACK" : "ONLY WHAT YOU CHOSE"; text(304 - textW(what), y - 11, what, pal::grey); }
		else text(304 - textW("NEW"), y - 11, "NEW", pal::coral);
		gfx::rect(14, y, 292, h, pal::mist);
		for (int s = 0; s < steps; s += beat) gfx::rect(px(s), y, 1, h, s % bar() ? pal::lilac : pal::violet);
		if (now.state == Play::Playing && now.pattern == view && now.step < steps) gfx::rect(px(now.step), y, px(now.step + 1) - px(now.step), h, pal::lilac);
		if (drums) {
			for (int d = 0; d < DRUMS; d++)
				for (int s = 0; s < steps; s++) {
					const int v = p.drums[d][s], w = px(s + 1) - px(s) - 1;
					if (v) gfx::rect(px(s), y + 2 + drumLine(d) * 4, w > 1 ? w : 1, 3, v == other.drums[d][s] ? pal::violet : half ? pal::coral : pal::grey);
				}
		} else {
			const NoteList &l = p.synth[track - 1], &o = other.synth[track - 1];
			for (int i = 0; i < l.count; i++) {
				const Note& n = l.notes[i];
				bool same = false;
				for (int k = 0; k < o.count; k++) same |= o.notes[k].start == n.start && o.notes[k].pitch == n.pitch && o.notes[k].len == n.len;
				const int w = px(n.start + n.len) - px(n.start) - 1;
				gfx::rect(px(n.start), y + 2 + (hi > lo ? (hi - n.pitch) * (h - 7) / (hi - lo) : h / 2), w > 1 ? w : 1, 3, same ? pal::violet : half ? pal::coral : pal::grey);
			}
		}
	}
	if (button(6, 208, 70, 25, pal::paper, "CANCEL")) { closePage(); return; }
	if (button(82, 208, 74, 25, pal::aqua, "ROLL", S_REPEAT)) { variation.seed = variation.seed * 31 + ticks; vary(); }
	const bool on = now.state == Play::Playing;
	if (button(162, 208, 74, 25, on ? pal::pink : pal::coral, on ? "STOP" : "LISTEN", on ? S_STOP : S_PLAY)) listen();
	if (button(242, 208, 72, 25, pal::mint, "KEEP", S_CHECK)) closeGenerator(true);
}

// ---------------------------------------------------------------- everything on screen, without the stylus
void App::holdX(Input& in) { // a short press goes on to whatever X does; a long one starts walking
	const uint32_t pad = key::Left | key::Right | key::Up | key::Down;
	const int where = menuOpen ? 100 + int(page) : int(tab);
	if (walk && (in.touching || scene != Scene::Studio || (menuOpen || walkWhere >= 100 ? where != walkWhere : tab == Tab::Jam))) walk = false;
	if (walk) walkWhere = where;
	if (scene != Scene::Studio || lesson != Lesson::Off || (tab == Tab::Jam && !menuOpen)) { xHold = -1; walk = false; return; }
	if (in.down & key::X && !(in.held & key::A)) { xHold = 0; in.down &= ~key::X; }
	if (xHold < 0) return;
	if (!(in.held & key::X)) { xHold = -1; in.down |= key::X; return; }
	if (++xHold < 18 && !((in.down | in.repeat) & pad)) return;
	xHold = -1;
	keysLast = true;
	walk = !walk;
	if (!walk) return;
	if (held.mode != Grab::None) drop();
	selDrop();
	hitOpen = false;
	walkWhere = where;
	if (menuOpen) walkTo(6, page == Page::Patterns ? 180 : 215);
	else if (tab == Tab::Mixer) walkTo(stripX + 12, 63);
	else if (tab == Tab::Sound) seedSound();
	else walkTo(10, tab == Tab::Song ? 195 : 208);
	toast("D-PAD: GO ANYWHERE. A: PRESS. B: DONE", pal::lemon);
}
void App::seedSound() { // where the D-Pad starts in the SOUND tab
	soundWalk = true;
	const int line = drumLine(drumRow);
	if (track == T_DRUMS) walkTo(12 + line % 3 * 45, soundView == TONE ? 60 + line / 3 * 39 : 58 + line / 3 * 21);
	else walkTo(160, 90);
}

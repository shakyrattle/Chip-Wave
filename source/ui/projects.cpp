// MY PROJECTS: every song as a cartridge on a shelf, and a pop-up to change, open, export, share or delete one.
// The picked song lives in `spare`, so whatever is open in the studio is left alone.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ui;

static constexpr int COLS = 4, ROWS = 3, CELL_X = 70, CELL_Y = 46;
static constexpr const char* SHELF[] = {"MY SONGS", "RECEIVED", "DEMOS"};
static constexpr Color SHELF_COLOR[] = {pal::lemon, pal::pink, pal::mint};
enum { D_OPEN, D_EXPORT, D_SHARE, D_DELETE, D_NAME, D_ARTIST, D_TEMPO, D_LISTEN };

// ---------------------------------------------------------------- what is on which shelf
int App::shelfOf(int i) const { return isDemo(i) ? 2 : files[i].from[0] ? 1 : 0; }
int App::shelfCount(int s) const {
	int n = 0;
	for (int i = 0; i < listCount(); i++) n += shelfOf(i) == s;
	return n;
}
int App::shelfItem(int s, int k) const { // -1: the tile after the last one
	for (int i = 0; i < listCount(); i++)
		if (shelfOf(i) == s && !k--) return i;
	return -1;
}
void App::showItem(int item) { // the shelf, page and tile of this song
	shelf = shelfOf(item);
	focus = 0;
	while (shelfItem(shelf, focus) != item && shelfItem(shelf, focus) >= 0) focus++;
	keepFocus();
}
void App::keepFocus() {
	const int last = shelfCount(shelf) - (shelf == 2); // the others end with a + tile
	focus = focus < 0 ? 0 : focus > last ? last : focus;
	if (focus / COLS < scroll) scroll = focus / COLS;
	if (focus / COLS >= scroll + ROWS) scroll = focus / COLS - ROWS + 1;
	const int most = last / COLS - ROWS + 1;
	if (scroll > most) scroll = most;
	if (scroll < 0) scroll = 0;
}
void App::turnShelf(int s) {
	shelf = (s + 3) % 3;
	focus = scroll = 0;
}
void App::relist(const char* file) { // after something changed on the card; stays with `file` if it is given
	if (!storage::lastName(lastFile)) lastFile[0] = 0;
	fileCount = storage::list(files, storage::LIST_MAX);
	if (file)
		for (int i = 0; i < fileCount; i++)
			if (!strcmp(files[i].name, file)) { loadIndex = i; showItem(i); return; }
	keepFocus();
}
bool App::openInStudio(const char* file) const {
	if (!inProject() || !savedAs[0]) return false;
	char own[NAME_LEN + 1];
	storage::fileName(savedAs, own);
	return !strcmp(own, file);
}

// ---------------------------------------------------------------- the picked song
void App::pickSong() { // slow: reads the file
	picked = false;
	if (isDemo(loadIndex)) projectDemo(spare, loadIndex - fileCount);
	else {
		const FileResult r = storage::load(listName(loadIndex), spare, false);
		if (r != FileResult::Ok) { report(r, ""); return; }
	}
	picked = true;
	pickDirty = false;
	pickTime = 0;
	focus = D_OPEN;
	page = Page::Details;
}
void App::keepPick() { // writes the new tempo or artist to the song's own file
	if (!pickDirty) return;
	pickDirty = false;
	const char* file = listName(loadIndex);
	const FileResult r = storage::saveAs(spare, file, false);
	if (r != FileResult::Ok) { report(r, ""); return; }
	if (!openInStudio(file)) return;
	proj.bpm = spare.bpm; // the same song is open: it follows, and its own unsaved changes stay unsaved
	strcpy(proj.artist, spare.artist);
	headDirty = true;
}
void App::renamePick() {
	char name[NAME_LEN + 1], file[NAME_LEN + 1], old[NAME_LEN + 1];
	strcpy(name, spare.name);
	if (!typeName(name, "Name your project", false) || !strcmp(name, spare.name)) return;
	strcpy(old, listName(loadIndex));
	storage::fileName(name, file);
	if (strcmp(file, old) && storage::exists(name)) { toast("ANOTHER SONG HAS THAT NAME", pal::peach); return; }
	const bool open = openInStudio(old);
	char was[NAME_LEN + 1];
	strcpy(was, spare.name);
	strcpy(spare.name, name);
	const FileResult r = storage::renameProject(old, spare);
	if (r != FileResult::Ok) { strcpy(spare.name, was); report(r, ""); return; }
	pickDirty = false; // everything went along
	if (open) {
		strcpy(proj.name, name);
		strcpy(savedAs, name);
		proj.bpm = spare.bpm;
		strcpy(proj.artist, spare.artist);
		headDirty = true;
		if (dirty) unkept = true; // the backup has to know the new name
	}
	relist(file);
	focus = D_NAME;
	pickTime = 8; // the new label drops in
	chirp(84);
}
void App::listenPick() {
	if (listening) { hushPick(); return; }
	if (!audio::ok()) { toast("NO SOUND: SEE THE LAST HELP PAGE", pal::peach); return; }
	audioStop();
	audio::publishAll(spare);
	audio::send({Command::PlaySong, 0, 1});
	listening = true;
}
void App::hushPick() {
	if (!listening) return;
	listening = false;
	audioStop();
	allDirty = true; // the studio's song goes back to the audio thread
}
void App::tempoPick(int by) {
	const int bpm = spare.bpm + by;
	if (bpm < BPM_MIN || bpm > BPM_MAX || isDemo(loadIndex)) return;
	spare.bpm = bpm;
	pickDirty = true;
	if (listening) audio::publishHead(spare);
}
void App::doPick(int what) {
	const bool demo = isDemo(loadIndex);
	switch (what) {
	case D_OPEN:
		hushPick();
		if (scene == Scene::Studio && !demo && !dirty && openInStudio(listName(loadIndex))) menuOpen = picked = false; // it is right here
		else if (scene == Scene::Studio && dirty) ask(Ask::LoadUnsaved);
		else todo = Todo::Load;
		break;
	case D_EXPORT: hushPick(); page = Page::Share; focus = 0; break;
	case D_SHARE: hushPick(); startLink(true); break;
	case D_DELETE: if (!demo) { hushPick(); ask(Ask::DeleteFile); } break;
	case D_NAME: if (!demo) todo = Todo::RenamePick; break;
	case D_ARTIST: if (!demo) todo = Todo::ArtistPick; break;
	case D_LISTEN: listenPick(); break;
	}
}

// ---------------------------------------------------------------- buttons
void App::shelfKeys(uint32_t down, int dx, int dy) {
	if (down & key::R) turnShelf(shelf + 1);
	if (down & key::L) turnShelf(shelf + 2);
	if (!dx && !dy) return;
	focus += dx + dy * COLS;
	keepFocus();
}
void App::detailKeys(uint32_t down, int dx, int dy) {
	static const int8_t rows[5][3] = {{D_NAME, D_LISTEN, -1}, {D_ARTIST, -1, -1}, {D_TEMPO, -1, -1}, {D_OPEN, -1, -1}, {D_EXPORT, D_SHARE, D_DELETE}};
	const bool demo = isDemo(loadIndex);
	auto allowed = [&](int id) { return id >= 0 && !(demo && (id == D_NAME || id == D_ARTIST || id == D_TEMPO || id == D_DELETE)); };
	if (down & key::Start) listenPick();
	if (dx && focus == D_TEMPO) { tempoPick(dx); return; }
	int row = 0, col = 0;
	for (int r = 0; r < 5; r++)
		for (int c = 0; c < 3; c++)
			if (rows[r][c] == focus) { row = r; col = c; }
	if (dx && col + dx >= 0 && col + dx < 3 && allowed(rows[row][col + dx])) focus = rows[row][col + dx];
	for (int tries = 0; dy && tries < 5; tries++) {
		row = (row + dy + 5) % 5;
		int c = 0;
		while (c < 2 && !allowed(rows[row][c])) c++;
		if (allowed(rows[row][c])) { focus = rows[row][c]; break; }
	}
}

// ---------------------------------------------------------------- the shelf
static Color labelColor(const char* name) { // always the same for a song
	static const Color c[] = {pal::coral, pal::violet, pal::aqua, pal::peach, pal::mint, pal::pink, rgb(0x9CBCFF), rgb(0xC8E48C)};
	unsigned h = 7;
	while (*name) h = h * 31 + uint8_t(*name++);
	return c[(h ^ h >> 7) % 8];
}
static void twoLines(int cx, int y, const char* s, Color c) { // eleven letters each, split between words if possible
	char a[NAME_LEN + 1];
	snprintf(a, sizeof a, "%s", s);
	const int n = strlen(a);
	if (n <= 11) { textC(cx, y + 5, a, c); return; }
	int cut = -1;
	for (int i = n - 12 > 0 ? n - 12 : 1; i <= 11; i++) if (a[i] == ' ') cut = i;
	char b[NAME_LEN + 1];
	snprintf(b, sizeof b, "%s", a + (cut < 0 ? 11 : cut + 1));
	a[cut < 0 ? 11 : cut] = 0;
	textC(cx, y, a, c);
	textC(cx, y + 10, b, c);
}
void App::drawShelf() {
	const bool act = activate;
	activate = false;
	char b[32];
	card(6, 5, 308, 26, pal::aqua, pal::violet);
	textC(160, 11, "MY PROJECTS", pal::ink, 2);
	for (int s = 0; s < 3; s++) {
		const bool sel = s == shelf;
		const int n = shelfCount(s);
		snprintf(b, sizeof b, n ? "%s %d" : "%s", SHELF[s], n);
		if (button(6 + s * 104, 37, 100, 18, sel ? SHELF_COLOR[s] : pal::paper, b, -1, sel ? Selected : Normal) && !sel) turnShelf(s);
	}
	card(6, 59, 308, 143, pal::paper, pal::inkSoft);
	const int count = shelfCount(shelf), tiles = count + (shelf != 2), rows = (tiles + COLS - 1) / COLS;
	for (int k = scroll * COLS; k < tiles && k < (scroll + ROWS) * COLS; k++) {
		const int x = 11 + k % COLS * CELL_X, y = 63 + (k / COLS - scroll) * CELL_Y, item = k < count ? shelfItem(shelf, k) : -1;
		const bool mine = startedIn(x, y, 68, 42);
		const int up = keysLast && focus == k ? (ticks / 12 % 2) + 1 : 0, sink = mine ? 2 : 0;
		if (item < 0) { // room for one more
			blob(x, y, 68, 42, 4, pal::lilac);
			blob(x + 1, y + 1, 66, 40, 3, mine ? pal::lemon : rgb(0xF1ECFD));
			const int cx = x + 34, cy = y + 15 + sink;
			if (shelf) icon(S_WIFI, cx, cy, pal::inkSoft, 2);
			else { gfx::rect(cx - 8, cy - 2, 16, 4, pal::coral); gfx::rect(cx - 2, cy - 8, 4, 16, pal::coral); }
			textC(cx, y + 30 + sink, shelf ? "RECEIVE" : "NEW", pal::inkSoft);
		} else {
			const int ty = y - up + sink;
			if (!mine) blob(x + 2, y + 3, 68, 42, 4, pal::mist);
			blob(x, ty, 68, 42, 4, pal::ink);
			blob(x + 1, ty + 1, 66, 40, 3, labelColor(listName(item)));
			gfx::rect(x + 5, ty + 2, 58, 1, fade(pal::white, 0.7f));
			for (int i = 0; i < 4; i++) gfx::rect(x + 18 + i * 9, ty + 36, 5, 5, pal::lemon); // contacts
			gfx::rect(x + 1, ty + 6, 66, 26, pal::paper);
			twoLines(x + 34, ty + 10, listName(item), pal::ink);
			if (openInStudio(listName(item)) && !isDemo(item)) { blob(x + 52, ty - 2, 14, 12, 3, pal::ink); icon(S_PENCIL, x + 59, ty + 4, pal::lemon); }
		}
		if (keysLast && focus == k) focusRing(x, y - up, 68, 42);
		if (!(mine && touchStarted()) && !(act && focus == k)) continue;
		if (ui::onPress && mine) ui::onPress();
		focus = k;
		if (item >= 0) { loadIndex = item; todo = Todo::Pick; }
		else if (shelf) startLink(false);
		else if (scene == Scene::Studio && dirty) ask(Ask::NewUnsaved);
		else todo = Todo::NewProject;
		return;
	}
	if (shelf == 1 && !count) {
		text(90, 74, "SONGS FROM FRIENDS LAND HERE.", pal::inkSoft);
		text(90, 88, "TAP RECEIVE TO CATCH ONE.", pal::grey);
	}
	if (shelf == 0 && !count) {
		text(90, 74, cardOk ? "YOUR SONGS WILL LIVE HERE." : "NO SD CARD FOUND.", pal::inkSoft);
		text(90, 88, cardOk ? "TAP NEW TO START ONE." : "SONGS CAN'T BE KEPT FOR NOW.", pal::grey);
	}
	if (rows > ROWS) {
		const bool up = scroll > 0, dn = scroll + ROWS < rows;
		if (button(292, 64, 18, 64, pal::aqua, "^", -1, up ? Normal : Dim) && up) { scroll--; focus = scroll * COLS; }
		if (button(292, 132, 18, 64, pal::aqua, "V", -1, dn ? Normal : Dim) && dn) { scroll++; focus = scroll * COLS; }
	}
	if (page == Page::Details) return; // the pop-up has its own
	if (button(212, 208, 102, 25, pal::pink, "RECEIVE", S_WIFI)) { startLink(false); return; }
	if (button(6, 208, 90, 25, pal::paper, "BACK")) closePage();
}

// ---------------------------------------------------------------- the pop-up
void App::drawDetails() {
	const bool act = activate;
	const bool live = menuOpen && pickTime > 7;
	activate = false;
	ui::enable(false);
	drawShelf();
	gfx::rect(0, 0, 320, 240, fade(pal::inkDeep, 0.55f));
	ui::enable(live);
	const float in = scenery::easeOutBack(pickTime / 14.0f);
	const float slide = menuAnim < 1 ? (1 - menuAnim) * 240 : (1 - in) * 180;
	gfx::offset(0, slide);

	const bool demo = isDemo(loadIndex), keys = keysLast;
	int hit = act && live ? focus : -1;
	auto item = [&](int id, int x, int y, int w, int h, Color c, const char* label, int ic) {
		if (button(x, y, w, h, c, label, ic, Normal, keys && focus == id)) { hit = id; focus = id; }
	};
	char b[64];
	card(12, 14, 296, 190, pal::paper, pal::violet, 6);
	const Color c = labelColor(listName(loadIndex));
	blob(16, 18, 288, 36, 4, c);
	if (demo) textC(140, 29, spare.name, pal::ink, textW(spare.name, 2) < 220 ? 2 : 1);
	else item(D_NAME, 22, 22, 228, 28, pal::white, spare.name, S_PENCIL);
	item(D_LISTEN, 254, 22, 44, 28, listening ? pal::pink : pal::mint, nullptr, listening ? S_STOP : S_PLAY);

	snprintf(b, sizeof b, spare.artist[0] ? "BY %s" : "ADD AN ARTIST", spare.artist);
	if (demo) textC(160, 66, b, pal::inkSoft);
	else item(D_ARTIST, 22, 59, 276, 22, pal::lilac, b, S_LEAD);

	snprintf(b, sizeof b, "%d BPM", spare.bpm);
	if (demo) textC(80, 98, b, pal::ink);
	else {
		if (holdButton(22, 87, 26, 24, pal::aqua, "-")) { focus = D_TEMPO; tempoPick(-1); }
		if (holdButton(112, 87, 26, 24, pal::aqua, "+")) { focus = D_TEMPO; tempoPick(1); }
		textC(80, 96, b, pal::ink);
		if (keys && focus == D_TEMPO) focusRing(22, 87, 116, 24);
	}
	const int secs = spare.songBars() * spare.barSteps() * 15 / spare.bpm;
	char key[24] = "";
	if (spare.scale) snprintf(key, sizeof key, ", %s %s", noteLetter(spare.root), SCALE[spare.scale].name);
	snprintf(b, sizeof b, "%d:%02d LONG, %d/%d", secs / 60, secs % 60, METER[spare.meter].beats, METER[spare.meter].unit);
	text(150, 88, b, pal::inkSoft);
	snprintf(b, sizeof b, "%d PATTERN%s, %d TRACKS", spare.patternCount, spare.patternCount == 1 ? "" : "S", spare.tracks());
	text(150, 101, b, pal::inkSoft);
	const char* line = b;
	if (demo) line = "A DEMO TO PLAY WITH. SAVE IT TO KEEP CHANGES.";
	else if (openInStudio(listName(loadIndex))) line = dirty ? "OPEN NOW, WITH CHANGES YOU HAVEN'T SAVED" : "OPEN IN THE STUDIO RIGHT NOW";
	else if (files[loadIndex].from[0]) snprintf(b, sizeof b, "A PRESENT FROM %s", files[loadIndex].from);
	else snprintf(b, sizeof b, "KEY: %s", key[0] ? key + 2 : "FREE");
	textC(160, 117, line, demo || files[loadIndex].from[0] || openInStudio(listName(loadIndex)) ? pal::coral : pal::inkSoft);

	item(D_OPEN, 22, 129, 276, 32, pal::mint, "OPEN", S_FOLDER);
	const int w = demo ? 135 : 88;
	item(D_EXPORT, 22, 166, w, 30, pal::lemon, "EXPORT", S_DISK);
	item(D_SHARE, demo ? 163 : 116, 166, w, 30, pal::pink, "SHARE", S_WIFI);
	if (!demo) item(D_DELETE, 210, 166, 88, 30, pal::coral, "DELETE", S_TRASH);
	const bool back = button(110, 209, 100, 24, pal::paper, "BACK");
	gfx::offset(0, menuAnim < 1 ? (1 - menuAnim) * 240 : 0);
	if (back) closePage();
	else if (hit >= 0) doPick(hit);
}

// ---------------------------------------------------------------- top screen, while browsing
void App::drawShelfTop() {
	const bool open = picked && page != Page::Load;
	const int item = open ? loadIndex : focus < shelfCount(shelf) ? shelfItem(shelf, focus) : -1;
	scenery::sky(listening ? meter[T_DRUMS] : 0);
	scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
	const bool hop = listening ? bounce > 0 : ticks % 64 < 32;
	char b[48];
	if (open) {
		if (listening) for (int i = 0; i < 12; i++) { // the song leaks out
			const float along = float((ticks * 2 + i * 31) % 372) / 372;
			icon(i % 3 ? S_LEAD : S_SONG, 250 + sinf(along * 7 + i * 1.7f) * (12 + along * 90), 120 - along * 130, pal::white, 2);
		}
		const float up = scenery::easeOutBack(pickTime / 22.0f), beat = listening ? meter[T_DRUMS] * 5 : 0;
		scenery::cartridge(172, 220 - up * 140 - beat + sinf(ticks * 0.05f) * 3, spare.name, spare.artist, labelColor(listName(loadIndex)), 156, 88);
	} else {
		for (int i = 0; i < 3; i++) // a little stack, waiting
			scenery::cartridge(172 + i * 7, 104 - i * 9 + sinf(ticks * 0.04f + i) * 2, i == 2 ? item >= 0 ? listName(item) : shelf ? "A NEW FRIEND" : "SOMETHING NEW" : "", "", i == 2 && item >= 0 ? labelColor(listName(item)) : SHELF_COLOR[(shelf + i) % 3], 156, 74);
		if (item >= 0 && !isDemo(item) && files[item].from[0]) snprintf(b, sizeof b, "FROM %s", files[item].from);
		else snprintf(b, sizeof b, "%s", item >= 0 ? isDemo(item) ? "DEMO SONG" : openInStudio(listName(item)) ? "OPEN RIGHT NOW" : "MADE BY YOU" : shelf ? "TAP RECEIVE" : "TAP NEW");
		textC(264, 117 + sinf(ticks * 0.04f + 2) * 2, b, pal::inkSoft);
	}
	scenery::chip(70, 152 - (hop ? listening ? 9 : 3 : 0), 3, hop, ticks % 220 < 8);
	scenery::wave(400, 224, ticks / 5.0f + 6, pal::mint, 12);
	const char* tip = "";
	if (toastTime) tip = toastMsg;
	else if (page == Page::Confirm) tip = asking == Ask::DeleteFile ? "DELETED SONGS DON'T COME BACK." : "NO RUSH, TAKE A SECOND TO DECIDE.";
	else if (page == Page::Share) tip = "WAV TO LISTEN ANYWHERE, MIDI FOR THE NOTES";
	else if (open) tip = listening ? "OOH, I LIKE THIS ONE!" : isDemo(loadIndex) ? "PRESS PLAY TO HEAR IT" : "TAP ITS NAME, ARTIST OR TEMPO TO CHANGE IT";
	else {
		const int n = shelfCount(shelf);
		if (shelf == 0) { snprintf(b, sizeof b, n == 1 ? "1 SONG AND COUNTING!" : "%d SONGS AND COUNTING!", n); tip = !cardOk ? "NO SD CARD, BUT THE DEMOS WORK!" : n ? b : "YOUR FIRST SONG IS ONE TAP AWAY"; }
		else tip = shelf == 1 ? "PRESENTS FROM YOUR FRIENDS" : "PLAY THEM, OPEN THEM, TAKE THEM APART";
	}
	scenery::banner(open ? page == Page::Share ? "HOW WOULD YOU LIKE IT?" : "THIS ONE?" : "PICK A SONG!", tip);
}

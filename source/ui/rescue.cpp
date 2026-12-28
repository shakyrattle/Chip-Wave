// Keeping unsaved work safe, and Blip handing it back after a crash or an empty battery.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstring>

using namespace ui;

// ---------------------------------------------------------------- the quiet backup
bool App::inProject() const { return scene == Scene::Studio || (scene == Scene::Link && linkBack == Scene::Studio); }

void App::keepSafe() { // once per frame: a small piece of the file at a time, so nothing stutters
	sinceEdit++;
	if (storage::backupBusy()) {
		if (storage::backupPump(8192) == storage::Backup::Failed) { unkept = true; backupWait = 1800; }
		return;
	}
	if (backupWait) backupWait--;
	if (!unkept) { sinceKept = 0; return; }
	sinceKept++;
	const bool half = held.mode != Grab::None || selMode == Sel::Move || (menuOpen && (page == Page::Generate || page == Page::Vary)); // a carried note, or a try-out
	if (recording && sinceKept < 3600) return; // opening a file could cost a beat; once a minute is fine
	if (!inProject() || half || backupWait || (sinceEdit < 120 && sinceKept < 1200)) return;
	unkept = false;
	if (!storage::backupStart(proj, savedAs)) { unkept = true; backupWait = 1800; } // no card, or full: try again in a while
}
void App::dropBackup() {
	storage::backupDrop();
	unkept = false;
}
void App::quit() {
	if (exportState == Export::Running) endExport(false); // no half-written files
	keepPick();
	if (!inProject() || !dirty || (!unkept && !storage::backupBusy())) return;
	if (held.mode != Grab::None) drop();
	if (menuOpen && (page == Page::Generate || page == Page::Vary)) closeGenerator(false);
	if (unkept && !storage::backupStart(proj, savedAs)) return; // closed from the HOME Menu: a last look after the song
	while (storage::backupPump(65536) == storage::Backup::Busy) {}
}

// ---------------------------------------------------------------- giving it back
bool App::findRescue() {
	if (!cardOk) return false;
	return storage::backupLoad(spare, rescueFrom) == FileResult::Ok;
}
void App::updateRescue() {
	rescueTime++;
	if (rescue == Rescue::Ask) {
		if (rescueTime == 40) chirp(72);
		if (rescueTime == 48) chirp(76);
		return;
	}
	static const uint8_t yes[] = {72, 76, 79, 84}, no[] = {67, 64, 60, 55};
	if (rescueTime % 7 == 1 && rescueTime < 28) chirp((rescue == Rescue::Open ? yes : no)[rescueTime / 7]);
	if (rescueTime < 60) return;
	if (rescue == Rescue::Open) { todo = Todo::Rescue; return; }
	dropBackup();
	scene = settings.asked ? Scene::Title : Scene::Welcome;
	sceneTime = 1000;
	intro = 0;
}
void App::rescueKeys(uint32_t down) {
	if (rescue != Rescue::Ask) return;
	if (down & (key::Left | key::Right | key::PadLeft | key::PadRight)) focus ^= 1;
	activate = down & key::A;
}

void App::drawRescueTop() {
	const int t = rescueTime;
	const bool open = rescue == Rescue::Open, gone = rescue == Rescue::Drop, hop = ticks % 40 < 20;
	scenery::sky(0);
	scenery::wave(400, 196, ticks / 9.0f, pal::aqua, 16);
	float in = rescue == Rescue::Ask && t < 110 ? t / 110.0f : 1;
	in = 1 - (1 - in) * (1 - in);
	const float x = 440 - in * 250 + (gone ? t * t * 0.09f : 0), lift = open ? scenery::easeOutBack(t / 24.0f) * 34 : 0;
	const float y = 104 + sinf(ticks * 0.06f) * 4 - lift;
	if (!gone) for (int i = 0; i < 12; i++) { // the line he pulls it in with
		const float k = i / 11.0f, sag = sinf(k * 3.1416f) * (8 + (1 - in) * 14);
		gfx::rect(108 + (x - 108) * k, 166 + (y + 66 - 166) * k + sag, 5, 2, pal::ink);
	}
	scenery::cartridge(x, y, spare.name, spare.artist, pal::violet, 150, 64);
	const float ry = y + 56; // a swimming ring keeps it afloat
	blob(x - 12, ry, 174, 24, 6, pal::ink);
	blob(x - 10, ry + 2, 170, 20, 5, pal::coral);
	for (int i = 0; i < 4; i++) gfx::rect(x + 6 + i * 40, ry + 2, 16, 20, pal::white);
	gfx::rect(x - 2, ry + 5, 154, 2, fade(pal::white, 0.6f));
	const bool glad = open && t / 8 % 2;
	scenery::chip(56, 146 - (glad ? 14 : hop ? 2 : 0), 3, open ? glad : hop, gone || ticks % 220 < 8);
	scenery::wave(400, 222, ticks / 6.0f + 6, pal::mint, 12);
	if (open) scenery::confetti(t);
	scenery::banner(open ? "GOT IT!" : gone ? "BYE-BYE, SONG!" : "LOOK WHAT I FOUND!", open ? "NOT A NOTE IS MISSING" : gone ? "HAPPY TRAVELS" : "I KEPT YOUR SONG SAFE");
}

void App::drawRescueBottom() {
	const bool act = activate, asking = rescue == Rescue::Ask;
	activate = false;
	char b[64];
	card(6, 5, 308, 26, pal::aqua, pal::violet);
	textC(160, 11, "WELCOME BACK", pal::ink, 2);
	card(6, 42, 308, 142, pal::paper, pal::inkSoft, 6);
	textC(160, 56, "THIS WASN'T SAVED BEFORE CHIP WAVE CLOSED:", pal::inkSoft);
	textC(160, 82, spare.name, pal::ink, textW(spare.name, 2) < 290 ? 2 : 1);
	if (spare.artist[0]) { snprintf(b, sizeof b, "BY %s", spare.artist); textC(160, 104, b, pal::inkSoft); }
	snprintf(b, sizeof b, "%d BPM, %d PATTERN%s, %d TRACKS", spare.bpm, spare.patternCount, spare.patternCount == 1 ? "" : "S", spare.tracks());
	textC(160, 120, b, pal::inkSoft);
	const bool older = rescueFrom[0];
	textC(160, 146, older ? "YOUR LAST SAVED VERSION IS STILL THERE TOO." : "IT ONLY EXISTS HERE, SO TAKE GOOD CARE!", pal::coral);
	if (sure) textC(160, 164, "LETTING IT GO CAN'T BE UNDONE.", pal::coral);
	const bool no = button(6, 196, 110, 36, sure ? pal::coral : pal::paper, sure ? "REALLY?" : "LET IT GO", -1, asking ? Normal : Dim, keysLast && focus == 1);
	const bool yes = button(122, 196, 192, 36, pal::mint, "OPEN MY SONG", S_CHECK, asking ? Normal : Dim, keysLast && focus == 0);
	if (!asking) return;
	if (yes || (act && focus == 0)) { rescue = Rescue::Open; rescueTime = 0; }
	else if (no || (act && focus == 1)) {
		if (sure) { rescue = Rescue::Drop; rescueTime = 0; }
		else sure = true;
	}
}

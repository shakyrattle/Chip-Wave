// Everything outside the studio: start-up, title screen, music player and settings.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ui;

// ---------------------------------------------------------------- start-up and title
void App::drawTitleTop() {
	int t = sceneTime;
	if (scene == Scene::Splash) {
		if (t < 60) { // developer card
			gfx::rect(0, 0, 400, 240, pal::ink);
			float a = t < 10 ? t / 10.0f : t > 50 ? (60 - t) / 10.0f : 1;
			textC(200, 104, DEVELOPER, fade(pal::white, a), 2);
			textC(200, 130, "PRESENTS", fade(pal::pink, a));
			return;
		}
		t -= 60;
	} else t = 1000;
	scenery::sky(meter[T_DRUMS]);
	scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
	const int scale = 7;
	float e = scenery::easeOutBack(t / 28.0f);
	scenery::logo((400 - 51 * scale) / 2, int(-70 + e * 116), scale);
	if (t > 34) textC(200, 112, "POCKET MUSIC STUDIO", pal::ink, 2);
	float ce = scenery::easeOutBack((t - 18) / 24.0f);
	bool hop = t < 62 ? t > 34 && (t - 34) / 7 % 2 : ticks % 64 < 32;
	scenery::chip(173, int(240 - ce * 78) - (hop ? (t < 62 ? 6 : 2) : 0), 3, hop, ticks % 220 < 8);
	scenery::wave(400, 222, ticks / 5.0f + 6, pal::mint, 14);
	if (t > 62) {
		textC(200, 228, "MADE BY SHAKY RATTLE TEAM", pal::ink);
		// Blip says hello, then chats now and then
		static const char* const lines[] = {"HI, I'M BLIP!", "LET'S MAKE MUSIC!", "GOT A TUNE IN MIND?", "TRY THE PLAYER!"};
		const char* line = !lastFile[0] && !settings.news[0] ? ticks / 300 % 2 ? "HI, I'M BLIP!" : "SHALL WE MAKE A SONG?" : settings.news[0] && ticks / 300 % 2 == 0 ? "PSST... AN UPDATE!" : lines[ticks / 300 % 4];
		if (party) scenery::confetti(party);
		blob(235, 164, textW(line) + 16, 20, 4, pal::ink);
		blob(236, 165, textW(line) + 14, 18, 3, pal::paper);
		gfx::rect(231, 173, 5, 4, pal::ink);
		gfx::rect(232, 174, 5, 2, pal::paper);
		text(243, 171, line, pal::ink);
		if (toastTime) {
			card(200 - (textW(toastMsg) + 24) / 2, 136, textW(toastMsg) + 24, 22, toastColor, pal::inkSoft);
			textC(200, 144, toastMsg, pal::ink);
		}
	}
}

void App::drawSplashBottom() {
	int t = sceneTime;
	if (t < 60) { gfx::rect(0, 0, 320, 240, pal::ink); return; }
	gfx::rect(0, 0, 320, 240, pal::mint);
	scenery::wave(320, 70, t / 5.0f, pal::aqua, 18);
	scenery::wave(320, 130, t / 4.0f + 3, pal::lilac, 18);
	scenery::wave(320, 190, t / 3.0f + 9, pal::violet, 18);
}

enum { TITLE_NEW, TITLE_LOAD, TITLE_CONTINUE, TITLE_PLAYER, TITLE_SETTINGS, TITLE_HELP, TITLE_QUIT, TITLE_UPDATE, TITLE_LESSON };

void App::drawTitleBottom() {
	int chosen = activate ? titleFocus : -1;
	activate = false;
	const int up = settings.news[0] ? 15 : 0; // makes room for the news
	auto item = [&](int id, int x, int y, int w, int h, Color c, const char* label, int ic) {
		if (button(x, y, w, h, c, label, ic, Normal, keysLast && titleFocus == id)) { titleFocus = id; chosen = id; }
	};
	auto big = [&](int id, int x, Color c, const char* label, Spr ic) {
		item(id, x, 8, 150, 78 - up, c, nullptr, -1);
		int sink = startedIn(x, 8, 150, 78 - up) ? 2 : 0;
		icon(ic, x + 75, 36 - up / 3 + sink, pal::ink, 3);
		textC(x + 75, 66 - up * 2 / 3 + sink, label, pal::ink);
	};
	big(TITLE_NEW, 7, pal::coral, "NEW PROJECT", S_NEW);
	big(TITLE_LOAD, 163, pal::aqua, "LOAD PROJECT", S_FOLDER);
	char b[48];
	if (lastFile[0]) snprintf(b, sizeof b, "CONTINUE: %s", lastFile);
	if (lastFile[0]) item(TITLE_CONTINUE, 7, 97 - up, 306, 34, pal::lemon, b, S_PLAY);
	else { // nothing saved yet: Blip can help
		item(TITLE_LESSON, 7, 97 - up, 146, 34, ticks / 24 % 2 ? pal::white : pal::lemon, "MY FIRST SONG", S_LEAD);
		item(TITLE_CONTINUE, 158, 97 - up, 155, 34, pal::lemon, "TRY THE DEMO SONG", S_PLAY);
	}
	item(TITLE_PLAYER, 7, 142 - up, 306, 34, pal::mint, "MUSIC PLAYER", S_PHONES);
	item(TITLE_SETTINGS, 7, 187 - up, 98, 30, pal::lilac, "SETTINGS", S_GEAR);
	item(TITLE_HELP, 111, 187 - up, 98, 30, pal::peach, "HELP", S_HELP);
	item(TITLE_QUIT, 215, 187 - up, 98, 30, pal::pink, "QUIT", S_EXIT);
	if (up) {
		const float bob = ticks % 90 < 24 ? fabsf(sinf(ticks % 90 * 0.262f)) * 3 : 0; // hops for attention
		snprintf(b, sizeof b, "NEW VERSION %s IS HERE!", settings.news);
		item(TITLE_UPDATE, 7, int(210 - bob), 306, 24, ticks % 90 < 24 ? pal::white : pal::lemon, b, S_LEAD);
	} else textC(160, 227, "VERSION " CHIPWAVE_VERSION, settings.theme == 4 ? pal::lilac : pal::inkSoft);
	switch (chosen) {
	case TITLE_NEW: todo = Todo::NewProject; break;
	case TITLE_LOAD: todo = Todo::OpenList; break;
	case TITLE_CONTINUE: todo = Todo::Continue; break;
	case TITLE_PLAYER: todo = Todo::OpenPlayer; break;
	case TITLE_SETTINGS: scene = Scene::Settings; intro = 0; break;
	case TITLE_HELP: openMenu(Page::Help); helpPage = 0; break;
	case TITLE_QUIT: todo = Todo::Quit; break;
	case TITLE_UPDATE: openUpdate(); break;
	case TITLE_LESSON: todo = Todo::Lesson; break;
	}
}

void App::titleKeys(uint32_t down, uint32_t rep) {
	activate = down & key::A;
	int dx = (rep & (key::Right | key::PadRight) ? 1 : 0) - (rep & (key::Left | key::PadLeft) ? 1 : 0);
	int dy = (rep & (key::Down | key::PadDown) ? 1 : 0) - (rep & (key::Up | key::PadUp) ? 1 : 0);
	int& f = titleFocus;
	const int last = settings.news[0] ? TITLE_UPDATE : TITLE_SETTINGS;
	if (f == TITLE_UPDATE && last != f) f = TITLE_NEW;
	const bool fresh = !lastFile[0]; // the lesson shares a row with the demo
	if (f == TITLE_LESSON && (dy || !fresh)) f = TITLE_CONTINUE;
	else if (fresh && dx && (f == TITLE_LESSON || f == TITLE_CONTINUE)) { f = f == TITLE_LESSON ? TITLE_CONTINUE : TITLE_LESSON; return; }
	else if (f == TITLE_LESSON) return;
	if (dy > 0) f = f < 2 ? 2 : f == 2 ? 3 : f == 3 ? 4 : f < TITLE_UPDATE ? (last == TITLE_UPDATE ? last : 0) : 0;
	else if (dy < 0) f = f < 2 ? last : f == 2 ? 0 : f == 3 ? 2 : f < TITLE_UPDATE ? 3 : 4;
	else if (dx && f < 2) f ^= 1;
	else if (dx && f > 3 && f < TITLE_UPDATE) f = 4 + (f - 4 + dx + 3) % 3;
}

// ---------------------------------------------------------------- first launch
void App::drawWelcomeTop() {
	scenery::sky(0);
	scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
	scenery::logo((400 - 51 * 4) / 2, 14, 4);
	const bool named = settings.artist[0], hop = ticks % (named ? 20 : 64) < (named ? 10u : 32u);
	scenery::chip(22, 144 - (hop ? 3 : 0), 4, hop, ticks % 220 < 8);
	scenery::wave(400, 222, ticks / 5.0f + 6, pal::mint, 14);
	card(122, 72, 262, 108, pal::paper, pal::violet, 6);
	gfx::rect(116, 158, 7, 6, pal::ink); // points at Blip
	gfx::rect(118, 160, 6, 2, pal::paper);
	char b[48];
	if (named) snprintf(b, sizeof b, "%s?", settings.artist);
	else snprintf(b, sizeof b, "HI, I'M BLIP!");
	const int big = textW(b, 2) <= 238 ? 2 : 1;
	textShadow(134, 82, b, pal::ink, pal::pink, big);
	static const char* const lines[2][5] = {
		{"WELCOME TO CHIP WAVE! WHAT SHOULD I", "CALL YOU? YOUR ARTIST NAME GOES ON", "YOUR SONGS IN THE MUSIC PLAYER.", "", "CHANGE IT AT ANY TIME IN SETTINGS."},
		{"I LOVE IT! IT WILL BE ON EVERY NEW", "PROJECT YOU START FROM NOW ON.", "", "", "CHANGE IT AT ANY TIME IN SETTINGS."},
	};
	for (int i = 0; i < 5; i++) text(134, 106 + i * 13, lines[named][i], i == 4 ? pal::coral : pal::inkSoft);
}
void App::drawWelcome() {
	const bool act = activate, named = settings.artist[0];
	activate = false;
	card(6, 5, 308, 26, pal::lemon, pal::violet);
	textC(160, 11, "WELCOME!", pal::ink, 2);
	card(6, 44, 308, 104, pal::paper, pal::inkSoft);
	textC(160, 58, "YOUR ARTIST NAME", pal::inkSoft);
	const bool typing = button(30, 76, 260, 44, named ? pal::white : pal::lilac, named ? settings.artist : "TAP TO TYPE IT", S_PENCIL, Normal, keysLast && !named);
	textC(160, 130, "UP TO 20 LETTERS", pal::grey);
	if (typing || (act && !named)) { todo = Todo::DefaultArtist; return; }
	if (button(6, 172, 150, 40, pal::paper, named ? "CHANGE IT" : "MAYBE LATER")) {
		if (named) { todo = Todo::DefaultArtist; return; }
		 endWelcome(); return; }
	if ((button(164, 172, 150, 40, pal::mint, "THAT'S ME!", S_CHECK, named ? Normal : Dim, keysLast && named) || act) && named) endWelcome();
}
void App::endWelcome() {
	settings.asked = true;
	todo = Todo::SaveSettings;
	if (!lastFile[0]) titleFocus = TITLE_LESSON;
	scene = Scene::Title;
	sceneTime = 1000;
	intro = 0;
	if (!settings.artist[0]) return;
	char b[48];
	snprintf(b, sizeof b, "NICE TO MEET YOU, %s!", settings.artist);
	toast(b, pal::mint);
}
void App::welcomeKeys(uint32_t down) {
	activate = down & key::A;
	if (down & (key::B | key::Start)) endWelcome();
}

// ---------------------------------------------------------------- settings
static constexpr int SETTINGS_ROWS = 6;

void App::changeSetting(int i) {
	switch (i) {
	case 0: todo = Todo::DefaultArtist; break;
	case 1: settings.theme = (settings.theme + 1) % 5; break;
	case 2: settings.sounds ^= 1; break;
	case 3: settings.preview ^= 1; break;
	case 4: settings.follow ^= 1; break;
	case 5: settings.tips ^= 1; break;
	case SETTINGS_ROWS: openUpdate(); break;
	}
}

void App::drawSettings() {
	static const char* const names[SETTINGS_ROWS][2] = {
		{"ARTIST NAME", "SIGNS YOUR NEW PROJECTS"}, {"THEME", "BACKGROUND COLOUR"}, {"MENU SOUNDS", "BLIPS ON BUTTONS"}, {"NOTE PREVIEW", "HEAR NOTES AS YOU EDIT"},
		{"FOLLOW SONG", "TURN PAGES WHILE PLAYING"}, {"TIPS", "HINTS ON THE TOP SCREEN"},
	};
	static const char* const themes[] = {"LILAC", "MINT", "PEACH", "SKY", "NIGHT"};
	const int on[SETTINGS_ROWS] = {1, 1, settings.sounds, settings.preview, settings.follow, settings.tips};
	card(6, 5, 308, 26, pal::lilac, pal::violet);
	textC(160, 11, "SETTINGS", pal::ink, 2);
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	int chosen = activate ? setFocus : -1;
	activate = false;
	for (int i = 0; i < SETTINGS_ROWS; i++) {
		int y = 42 + i * 26;
		if (i) gfx::rect(12, y - 2, 296, 1, pal::mist);
		text(16, y + 2, names[i][0], pal::ink);
		text(16, y + 13, names[i][1], pal::grey);
		const char* v = i > 1 ? (on[i] ? "ON" : "OFF") : i ? themes[settings.theme] : settings.artist[0] ? settings.artist : "TAP TO SET";
		const int x = i ? 222 : 168;
		if (button(x, y + 1, 304 - x, 20, on[i] ? (i > 1 ? pal::mint : pal::lemon) : pal::mist, v, -1, Normal, keysLast && setFocus == i)) { chosen = i; setFocus = i; }
	}
	if (button(220, 208, 94, 25, pal::lemon, "UPDATE", S_WIFI, Normal, keysLast && setFocus == SETTINGS_ROWS)) chosen = SETTINGS_ROWS;
	if (chosen >= 0) changeSetting(chosen);
	if (button(110, 208, 100, 25, pal::paper, "BACK")) { todo = Todo::SaveSettings; scene = Scene::Title; intro = 0; }
}

void App::settingsKeys(uint32_t down, uint32_t rep) {
	if (rep & (key::Down | key::PadDown)) setFocus = (setFocus + 1) % (SETTINGS_ROWS + 1);
	if (rep & (key::Up | key::PadUp)) setFocus = (setFocus + SETTINGS_ROWS) % (SETTINGS_ROWS + 1);
	activate = down & key::A;
	if (down & key::B) { todo = Todo::SaveSettings; scene = Scene::Title; intro = 0; }
}

// ---------------------------------------------------------------- music player
void App::playTrack(int i) {
	if (!audio::ok()) { toast("NO SOUND: SEE THE LAST HELP PAGE", pal::peach); return; }
	int n = listCount();
	wanted = (i % n + n) % n;
	todo = Todo::PlayTrack;
}

void App::toggleRepeat() { // the engine itself loops the song, so there is no gap
	repeatOne = !repeatOne;
	audio::send({Command::SetLoop, uint8_t(repeatOne)});
}

void App::updatePlayer() {
	if (now.finished != seenFinished) { // a short breath, then the next song
		seenFinished = now.finished;
		if (playing >= 0) gap = 25;
	}
	if (gap && !--gap) playTrack(repeatOne ? playing : playing + 1);
}

void App::playerKeys(uint32_t down, uint32_t rep) {
	int dy = (rep & (key::Down | key::PadDown) ? 1 : 0) - (rep & (key::Up | key::PadUp) ? 1 : 0);
	moveList(0, dy, 5);
	activate = down & key::A;
	if (down & key::Start) playing < 0 ? playTrack(focus) : audio::send({Command::TogglePause});
	if (down & (key::R | key::Right)) playTrack(playing + 1);
	if (down & (key::L | key::Left)) playTrack(playing < 0 ? listCount() - 1 : playing - 1);
	if (down & key::Y) toggleRepeat();
	if (down & key::B) todo = Todo::Title;
}

static void clockText(char* b, int size, int bars16, int bpm) { // position in steps
	int s = bars16 * 15 / bpm;
	snprintf(b, size, "%d:%02d", s / 60, s % 60);
}

void App::drawPlayerTop() {
	bool isPlaying = now.state == Play::Playing && playing >= 0;
	scenery::sky(meter[T_DRUMS]);
	// the sea is the sound: each column is a slice of the waveform being heard
	int at = 0;
	for (int i = 1; i < 104; i++)
		if (now.scope[i - 1] < 0 && now.scope[i] >= 0) { at = i; break; }
	scenery::wave(400, 188, ticks / 10.0f, fade(pal::lilac, 0.8f), 10);
	for (int c = 0; c < 50; c++) {
		int s = now.scope[at + c * 3] * 34 / 32768, y = 190 - s;
		gfx::rect(c * 8, y, 8, 240 - y, pal::aqua);
		gfx::rect(c * 8, y, 8, 3, pal::white);
	}
	int surf = 190 - now.scope[at + 75] * 34 / 32768;
	scenery::chip(173, surf - 45, 3, bounce && isPlaying, ticks % 220 < 8);
	scenery::wave(400, 226, ticks / 6.0f, pal::mint, 10);

	card(60, 8, 280, 70, pal::paper, pal::violet, 6);
	if (playing < 0) {
		textShadow(200 - textW("MUSIC PLAYER", 2) / 2, 22, "MUSIC PLAYER", pal::ink, pal::pink, 2);
		textC(200, 48, toastTime ? toastMsg : "PICK A SONG BELOW AND ENJOY!", pal::inkSoft);
		return;
	}
	char b[32];
	if (proj.artist[0]) {
		snprintf(b, sizeof b, "BY %s", proj.artist);
		textC(200, 38, b, pal::inkSoft);
	}
	textShadow(200 - textW(proj.name, 2) / 2, proj.artist[0] ? 16 : 22, proj.name, pal::ink, pal::pink, 2);
	int total = proj.songBars() * bar(), pos = (gap ? total : proj.barsBefore(now.slot) * bar() + now.step);
	gfx::rect(110, 55, 180, 8, pal::ink);
	gfx::rect(111, 56, 178, 6, pal::mist);
	int w = total ? pos * 178 / total : 0;
	if (w) gfx::rectH(111, 56, w, 6, pal::pink, pal::lemon);
	blob(108 + w, 52, 7, 14, 2, pal::ink);
	gfx::rect(110 + w, 54, 3, 10, pal::coral);
	clockText(b, sizeof b, pos, proj.bpm);
	text(104 - textW(b), 55, b, pal::ink);
	clockText(b, sizeof b, total, proj.bpm);
	text(297, 55, b, pal::ink);
}

void App::drawPlayerBottom() {
	card(6, 5, 308, 26, pal::mint, pal::violet);
	icon(S_PHONES, 24, 17, pal::ink);
	textC(160, 11, "MUSIC PLAYER", pal::ink, 2);
	int pick = songList(38, 5, playing);
	if (pick >= 0) playTrack(pick);

	// progress: tap to jump to that part of the song
	int n = proj.slots(), total = proj.songBars();
	blob(6, 180, 308, 14, 3, pal::ink);
	if (playing >= 0) {
		int hitSlot = -1;
		for (int i = 0; i < n; i++) {
			int a = 8 + proj.barsBefore(i) * 304 / total, z = 8 + proj.barsBefore(i + 1) * 304 / total;
			bool past = i < now.slot || gap, here = i == now.slot && !gap;
			gfx::rect(a, 182, z - a - (z - a > 3), 10, past ? pal::pink : here ? (now.step % 4 < 2 ? pal::white : pal::lemon) : pal::inkSoft);
			if (startedIn(a, 176, z - a, 22) && touchStarted()) hitSlot = i;
		}
		if (hitSlot >= 0) { gap = 0; audio::send({Command::PlaySong, uint8_t(hitSlot), uint8_t(repeatOne)}); }
	} else textC(160, 183, "NOTHING PLAYING", pal::lilac);

	bool isPlaying = now.state == Play::Playing && playing >= 0;
	if (button(6, 204, 60, 28, pal::paper, "BACK")) todo = Todo::Title;
	if (button(84, 204, 40, 28, pal::aqua, nullptr, S_PREV)) playTrack(playing < 0 ? listCount() - 1 : playing - 1);
	if (button(130, 204, 60, 28, isPlaying ? pal::pink : pal::coral, nullptr, isPlaying ? S_PAUSE : S_PLAY)) {
		if (playing < 0) playTrack(focus);
		else audio::send({Command::TogglePause});
	}
	if (button(196, 204, 40, 28, pal::aqua, nullptr, S_NEXT)) playTrack(playing + 1);
	if (button(254, 204, 60, 28, repeatOne ? pal::lemon : pal::paper, repeatOne ? "ONE" : "ALL", S_REPEAT, repeatOne ? Selected : Normal)) toggleRepeat();
}

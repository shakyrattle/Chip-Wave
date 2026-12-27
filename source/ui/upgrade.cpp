// New versions: the quiet daily look, and Blip's flight to fetch one.
#include "app.h"
#include "../platform/audio.h"
#include "../platform/updater.h"
#include "scenery.h"
#include <cmath>
#include <cstring>
#include <ctime>

using namespace ui;
using updater::State;

static constexpr int KEYS = 8, RESTART_AFTER = 300; // xylophone bars; frames on the moon before restarting
static const Color BAR[KEYS] = {pal::coral, pal::peach, pal::lemon, pal::mint, pal::aqua, pal::violet, pal::lilac, pal::pink};
static const uint8_t BAR_NOTE[KEYS] = {72, 74, 76, 79, 81, 84, 86, 88}; // pentatonic: everything sounds right

// ---------------------------------------------------------------- the quiet part
void App::updateNews() {
	if (scene == Scene::Title && justUpdated) {
		justUpdated = false;
		party = 1;
		settingsWaiting = true;
		toast("HELLO FROM VERSION " CHIPWAVE_VERSION "!", pal::mint);
	}
	if (party && ++party > 420) party = 0;
	const int today = int(time(nullptr) / 86400);
	if (scene == Scene::Title && !looked && settings.updates && settings.lookedOn != today) {
		looked = watching = true;
		updater::look();
	}
	if (!watching) return;
	const updater::Status s = updater::status();
	if (s.state == State::Looking) return;
	watching = false;
	if (s.state != State::Found && s.state != State::UpToDate) return; // no luck: say nothing, try at the next start
	strcpy(settings.news, s.state == State::Found ? s.offer.version : "");
	settings.lookedOn = today;
	settingsWaiting = true;
}

void App::openUpdate() {
	audioStop();
	looked = true;
	const State s = updater::status().state;
	if (s != State::Found && s != State::Looking) updater::look();
	if (s != State::Found) watching = true;
	tripBack = scene == Scene::Settings ? Scene::Settings : Scene::Title;
	scene = Scene::Update;
	intro = 0;
	tripUp = 0;
	tripShow(s == State::Found ? Trip::Found : Trip::Look);
}
void App::leaveUpdate() {
	if (trip == Trip::Look || trip == Trip::Fly) { updater::cancel(); watching = false; }
	settingsWaiting = true; // the daily switch may have been moved
	scene = tripBack;
	sceneTime = 1000;
	intro = 0;
}
void App::tripShow(Trip t) {
	trip = t;
	tripTime = 0;
}
void App::takeOff() {
	updater::install();
	tripUp = 0;
	memset(barHit, 0, sizeof barHit);
	tripShow(Trip::Fly);
}
void App::playBar(int i) {
	chirp(BAR_NOTE[i]);
	barHit[i] = 40;
}

void App::updateTrip() {
	tripTime++;
	const updater::Status s = updater::status();
	for (uint8_t& b : barHit) if (b) b--;
	switch (trip) {
	case Trip::Look:
		if (tripTime % 60 == 10) chirp(67 + tripTime / 60 % 3 * 5);
		if (tripTime < 80 || s.state == State::Looking) break; // a good look around
		tripShow(s.state == State::Found ? Trip::Found : s.state == State::UpToDate ? Trip::Same : Trip::Oops);
		break;
	case Trip::Same:
		if (tripTime == 4) chirp(76);
		if (tripTime == 14) chirp(84);
		break;
	case Trip::Found:
		if (tripTime < 60 && tripTime % 12 == 1) chirp(91 - tripTime / 12 * 4); // it floats down
		if (tripTime == 70) chirp(84);
		break;
	case Trip::Fly: {
		if (s.state == State::Failed || s.state == State::Idle) { tripShow(Trip::Oops); break; }
		const float real = s.state == State::Done ? 1 : s.progress * 0.97f, step = 1 / 420.0f; // even fast Wi-Fi gets a flight
		const int before = int(tripUp * 16);
		if (tripTime > 50) tripUp += real - tripUp > step ? step : real > tripUp ? real - tripUp : 0;
		if (tripTime == 48) chirp(48);
		if (int(tripUp * 16) != before) chirp(60 + int(tripUp * 16));
		if (s.state == State::Done && tripUp > 0.999f) tripShow(Trip::Land);
		break;
	}
	case Trip::Land: {
		static const uint8_t fanfare[] = {72, 76, 79, 84, 0, 79, 84, 88};
		if (tripTime % 7 == 0 && tripTime / 7 < 8 && fanfare[tripTime / 7]) chirp(fanfare[tripTime / 7]);
		if (tripTime > RESTART_AFTER - 180 && tripTime < RESTART_AFTER && (RESTART_AFTER - tripTime) % 60 == 0) chirp(72);
		if (tripTime >= RESTART_AFTER) todo = Todo::Restart;
		break;
	}
	case Trip::Oops:
		if (tripTime == 4) chirp(60);
		if (tripTime == 16) chirp(55);
		break;
	}
}

void App::tripKeys(uint32_t down) {
	activate = down & key::A;
	if (trip == Trip::Fly) { // the buttons play too, so B must not cancel by accident
		static const uint32_t keys[KEYS] = {key::Left, key::Down, key::Up, key::Right, key::Y, key::X, key::L, key::R};
		for (int i = 0; i < KEYS; i++) if (down & keys[i]) playBar(i);
		return;
	}
	if (!(down & key::B)) return;
	if (trip == Trip::Land) todo = Todo::Restart;
	else leaveUpdate();
}

// ---------------------------------------------------------------- pictures
static void cloud(float x, float y, Color c) {
	gfx::rect(x + 12, y, 26, 8, c);
	gfx::rect(x + 4, y + 8, 52, 8, c);
	gfx::rect(x, y + 16, 62, 7, c);
}
static void star(float x, float y, int size, Color c) {
	gfx::rect(x - size, y, size * 2 + 1, 1, c);
	gfx::rect(x, y - size, 1, size * 2 + 1, c);
	if (size > 1) gfx::rect(x - 1, y - 1, 3, 3, c);
}
// Blip looks out of the window. `x`, `y` is the middle of the window.
static void rocket(float x, float y, bool burning, bool blink, bool empty = false) {
	if (burning) for (int i = 0; i < 5; i++) { // flickering flame, narrowing
		const int w = 30 - i * 6 + (ticks / 2 + i) % 3 * 2, len = 9;
		gfx::rect(x - w / 2, y + 48 + i * len, w, len, i < 2 ? pal::lemon : i < 4 ? pal::peach : pal::coral);
	}
	blob(x - 44, y + 18, 26, 34, 4, pal::ink); // fins
	blob(x + 18, y + 18, 26, 34, 4, pal::ink);
	blob(x - 42, y + 20, 22, 30, 3, pal::coral);
	blob(x + 20, y + 20, 22, 30, 3, pal::coral);
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 6; i++) { // nose: outline, then colour
		const int w = 10 + i * 7 + (pass ? 0 : 4);
		gfx::rect(x - w / 2, y - (pass ? 56 : 58) + i * 6, w, 6, pass ? pal::coral : pal::ink);
	}
	blob(x - 30, y - 26, 60, 74, 6, pal::ink);
	blob(x - 28, y - 24, 56, 70, 5, pal::paper);
	gfx::rect(x + 18, y - 18, 8, 58, pal::mist); // shaded side
	gfx::rect(x - 28, y + 28, 56, 6, pal::pink);
	blob(x - 23, y - 19, 46, 42, 6, pal::ink);
	blob(x - 21, y - 17, 42, 38, 5, pal::aqua);
	if (!empty) scenery::chip(x - 18, y - 13, 2, false, blink);
	gfx::rect(x - 15, y - 14, 10, 2, pal::white); // a glint on the glass
}
static void parachute(float x, float y, const char* version) { // hangs from the top; y is the parcel's lid
	for (int i = 0; i < 5; i++) {
		const int w = 60 + (i < 4 ? i * 14 : 42);
		gfx::rect(x - w / 2 - 2, y - 92 + i * 7, w + 4, i < 4 ? 7 : 11, pal::ink);
	}
	for (int i = 0; i < 5; i++) {
		const int w = 60 + (i < 4 ? i * 14 : 42);
		for (int k = 0; k < 4; k++) gfx::rect(x - w / 2 + k * w / 4.0f, y - 90 + i * 7, w / 4.0f + 0.5f, 7, k % 2 ? pal::white : pal::pink);
	}
	for (int side = -1; side < 2; side += 2) for (int i = 0; i < 9; i++) gfx::rect(x + side * (48 - i * 3) - 1, y - 55 + i * 4, 2, 4, pal::ink);
	scenery::box(x, y, 0, false);
	scenery::nameTag(x, y + 20, version, pal::lemon);
}

void App::drawUpdateTop() {
	const int t = tripTime;
	const bool blink = ticks % 220 < 8, hop = ticks % 40 < 20;
	const updater::Status s = updater::status();
	char b[64];
	if (trip == Trip::Fly || trip == Trip::Land) {
		// from the sunset up into the night, as far as the download has come
		const float p = tripUp, dusk = p * 1.5f > 1 ? 1 : p * 1.5f;
		const Color high = scenery::mix(pal::lilac, pal::inkDeep, dusk), middle = scenery::mix(pal::pink, pal::ink, dusk), low = scenery::mix(pal::lemon, pal::violet, dusk);
		gfx::rectV(0, 0, 400, 120, high, middle);
		gfx::rectV(0, 120, 400, 120, middle, low);
		const float speed = trip == Trip::Land ? 0 : 1;
		if (dusk > 0.35f) for (int i = 0; i < 44; i++) {
			const float a = (dusk - 0.35f) / 0.65f * (0.45f + 0.55f * ((ticks / 9 + i * 5) % 12) / 12);
			star((i * 89) % 400, (i * 61 + int(ticks * speed) * (1 + i % 3)) % 240, i % 7 == 0 ? 3 : i % 3 == 0 ? 2 : 1, fade(i % 4 ? pal::white : pal::lemon, a));
		}
		if (trip == Trip::Land) { // on the moon
			for (int i = 0; i < 12; i++) {
				const int half = 90 + i * 18 - i * i / 2;
				gfx::rect(200 - half, 168 + i * 6, half * 2, 7, i ? pal::lemon : pal::white);
			}
			blob(60, 206, 44, 14, 5, pal::peach);
			blob(290, 196, 34, 11, 4, pal::peach);
			blob(208, 222, 52, 12, 5, pal::peach);
			const float down = scenery::easeOutBack(t / 34.0f);
			rocket(112, -40 + down * 162, t < 30, blink, t > 34);
			const bool jump = t > 34 && t / 9 % 2;
			if (t > 34) {
				scenery::chip(196, 138 - (jump ? 12 : 0), 3, jump, false);
				gfx::rect(278, 96, 4, 84, pal::ink); // plants the flag
				const float wide = t > 54 ? 1 : (t - 34) / 20.0f;
				for (int i = 0; i < 16; i++) {
					const float y = 98 + sinf(ticks * 0.12f - i * 0.5f) * 2;
					gfx::rect(282 + i * 5 * wide, y, 5 * wide + 0.5f, 30, i < 15 ? pal::mint : pal::ink);
				}
				if (wide == 1) textC(320, 109, s.offer.version, pal::ink, strlen(s.offer.version) < 5 ? 2 : 1);
			}
			scenery::confetti(t);
			snprintf(b, sizeof b, "CHIP WAVE %s IS INSTALLED", s.offer.version);
			scenery::banner("TOUCHDOWN!", b);
			return;
		}
		for (int i = 0; i < 6; i++) { // clouds rush by, fewer and fewer
			const float a = 0.8f - dusk;
			if (a > 0.05f && t > 40) cloud((i * 137) % 380 - 20, float((i * 97 + ticks * (3 + i % 2)) % 300) - 40, fade(pal::white, a));
		}
		if (p > 0.72f) { // the moon comes closer
			const float in = (p - 0.72f) / 0.28f;
			blob(296, -80 + in * 104, 64, 64, 6, pal::lemon);
			blob(310, -64 + in * 104, 14, 11, 4, pal::peach);
			blob(334, -46 + in * 104, 18, 14, 4, pal::peach);
		}
		const float lift = t < 50 ? 0 : (t - 50) * (t - 50) * 0.02f, sea = 200 + lift * 2; // stays behind at take-off
		if (sea < 262) {
			scenery::wave(400, sea, ticks / 8.0f, pal::aqua, 18);
			scenery::wave(400, sea + 20, ticks / 5.0f, pal::mint, 12);
		}
		const float shake = t < 50 ? sinf(t * 1.9f) * t / 20 : sinf(ticks * 0.7f) * (1 - dusk);
		const float x = 200 + sinf(ticks * 0.035f) * 16 * dusk + shake, y = (lift < 34 ? 146 - lift : 112) + sinf(ticks * 0.06f) * 4 * dusk;
		for (int i = 0; i < 12 && t > 20; i++) { // smoke
			const int age = (ticks * 2 + i * 9) % 108, r = 5 + age / 9;
			blob(x + sinf(i * 2.4f) * (6 + age * 0.2f) - r, y + 92 + age * 1.3f - r, r * 2, r * 2, 4, fade(pal::white, 0.75f - age * 0.0068f));
		}
		rocket(x, y, t > 12, blink);
		for (int i = 0; i < KEYS; i++) if (barHit[i]) { // notes played below fly out of the exhaust
			const float age = 40 - barHit[i], side = i < 4 ? -1 : 1, nx = x + side * (36 + age * (1.5f + i % 4 * 0.6f)), ny = y + 24 - age * 1.6f + age * age * 0.05f;
			icon(S_LEAD, nx + 1, ny + 2, pal::ink, 2);
			icon(S_LEAD, nx, ny, BAR[i], 2);
		}
		// how far there is to go
		blob(16, 40, 12, 172, 4, pal::ink);
		gfx::rect(19, 43, 6, 166, pal::inkSoft);
		if (p > 0) gfx::rectV(19, 209 - p * 166, 6, p * 166, pal::lemon, pal::coral);
		scenery::nameTag(30, 217, CHIPWAVE_VERSION, pal::paper);
		scenery::nameTag(30, 20, s.offer.version, pal::lemon);
		blob(13, 203 - p * 166, 18, 12, 4, pal::ink);
		blob(15, 205 - p * 166, 14, 8, 3, pal::white);
		if (t < 50) {
			snprintf(b, sizeof b, "%d", 3 - t / 17);
			textOutlined(200 - textW(b, 6) / 2, 26, b, pal::lemon, pal::peach, pal::ink, pal::violet, 6);
		} else if (t < 110) textOutlined(200 - textW("LIFT-OFF!", 3) / 2, 14, "LIFT-OFF!", pal::pink, pal::lemon, pal::ink, pal::violet, 3);
		return;
	}

	scenery::sky(0);
	if (trip != Trip::Oops) for (int i = 0; i < 3; i++) cloud(float((i * 170 + ticks / (3 + i)) % 480) - 70, 62 + i * 26, fade(pal::white, 0.6f));
	scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
	switch (trip) {
	case Trip::Look: {
		const float w = -0.75f + sinf(tripTime * 0.05f) * 0.5f, ex = 218, ey = 156; // sweeps the sky with a telescope
		for (int d = 78; d < 230; d += 11) {
			const float r = 2 + (d - 60) / 14.0f;
			gfx::rect(ex + cosf(w) * d - r, ey + sinf(w) * d - r, r * 2, r * 2, fade(pal::lemon, 0.55f));
		}
		for (int i = 0; i < 9; i++) if ((ticks / 14 + i) % 4) star(30 + (i * 83) % 350, 66 + (i * 37) % 70, 2 + i % 2, pal::white);
		scenery::chip(158, 148 - (hop ? 2 : 0), 3, false, false);
		for (int pass = 0; pass < 2; pass++) for (int d = 0; d < 56; d += 4) {
			const int r = (d < 20 ? 5 : d < 40 ? 7 : 9) - pass * 2;
			gfx::rect(ex + cosf(w) * d - r, ey + sinf(w) * d - r, r * 2, r * 2, !pass ? pal::ink : d < 20 ? pal::coral : d < 40 ? pal::lemon : pal::mint);
		}
		scenery::banner("ANYTHING NEW?", "LOOKING FOR A NEW CHIP WAVE");
		break;
	}
	case Trip::Same: { // sunglasses on, drifting
		const float x = 173 + sinf(ticks * 0.02f) * 26, y = 146 + sinf(ticks * 0.05f) * 4;
		scenery::chip(x, y, 3, false, false);
		const float drop = t < 24 ? (24 - t) * 4.0f : 0;
		gfx::rect(x + 6, y + 18 - drop, 42, 3, pal::ink);
		blob(x + 9, y + 18 - drop, 16, 11, 2, pal::ink);
		blob(x + 30, y + 18 - drop, 16, 11, 2, pal::ink);
		gfx::rect(x + 12, y + 21 - drop, 5, 2, pal::aqua);
		gfx::rect(x + 33, y + 21 - drop, 5, 2, pal::aqua);
		blob(x - 14, y + 40, 82, 12, 4, pal::ink); // an air bed
		blob(x - 12, y + 42, 78, 8, 3, pal::coral);
		for (int i = 0; i < 4; i++) gfx::rect(x + 2 + i * 18, y + 42, 5, 8, pal::white);
		snprintf(b, sizeof b, "%s IS THE NEWEST THERE IS", CHIPWAVE_VERSION);
		scenery::banner("ALL UP TO DATE!", b);
		break;
	}
	case Trip::Found: {
		const float fall = t < 90 ? 1 - (1 - t / 90.0f) * (1 - t / 90.0f) : 1;
		const bool glad = t > 60 && ticks % 24 < 12;
		scenery::chip(96, 148 - (glad ? 12 : 0), 3, glad, blink);
		parachute(262 + sinf(ticks * 0.04f) * (t < 90 ? 12 : 4), -60 + fall * 214 + sinf(ticks * 0.06f) * 2, s.offer.version);
		if (t > 40) {
			snprintf(b, sizeof b, "CHIP WAVE %s IS HERE", s.offer.version);
			scenery::banner("SPECIAL DELIVERY!", b);
		}
		break;
	}
	default: // Oops
		for (int i = 0; i < 24; i++) gfx::rect((i * 53) % 400, 60 + (i * 71 + ticks * 4) % 160, 2, 9, pal::violet);
		scenery::chip(173, 148, 3, false, true);
		cloud(168, 104 + sinf(ticks * 0.05f) * 3, pal::inkSoft); // his own little cloud
		cloud(170, 102 + sinf(ticks * 0.05f) * 3, pal::violet);
		scenery::banner("NOT THIS TIME", s.problem[0] ? s.problem : "THE UPDATE STOPPED.");
		break;
	}
	scenery::wave(400, 226, ticks / 5.0f + 6, pal::mint, 12);
}

// ---------------------------------------------------------------- bottom screen
void App::drawUpdateBottom() {
	const bool act = activate;
	activate = false;
	const updater::Status s = updater::status();
	char b[64];
	card(6, 5, 308, 26, trip == Trip::Fly ? pal::violet : trip == Trip::Land ? pal::mint : pal::lemon, pal::violet);
	const char* title = trip == Trip::Fly ? "FLYING..." : trip == Trip::Land ? "READY!" : trip == Trip::Found ? "WHAT'S NEW" : "UPDATE";
	textC(160, 11, title, pal::ink, 2);

	if (trip == Trip::Fly) {
		const bool finishing = s.state == State::Done || s.progress >= 1;
		snprintf(b, sizeof b, "%d%%", int(tripUp * 100 + 0.5f));
		text(14, 42, b, pal::ink, 2);
		if (finishing) snprintf(b, sizeof b, "PUTTING IT IN PLACE...");
		else snprintf(b, sizeof b, "%d OF %d KB", int(s.progress * s.size / 1024), int(s.size / 1024));
		text(306 - textW(b), 46, b, pal::inkSoft);
		blob(6, 62, 308, 14, 4, pal::ink);
		gfx::rect(9, 65, 302, 8, pal::mist);
		for (int i = 0; i < KEYS; i++) { // a rainbow fills up
			const float full = tripUp * KEYS - i, w = (full < 0 ? 0 : full > 1 ? 1 : full) * 302 / KEYS;
			if (w > 0) gfx::rect(9 + i * 302 / float(KEYS), 65, w, 8, BAR[i]);
		}
		for (int k = 0; k < 2; k++) gfx::rect(12, 102 + k * 62 + (k ? 0 : 8), 296, 4, pal::inkSoft); // the rails
		for (int i = 0; i < KEYS; i++) {
			const int x = 9 + i * 38, h = 104 - i * 6, y = 86 + i * 3;
			const float ring = barHit[i] / 40.0f, wobble = ring > 0 ? sinf(barHit[i] * 1.4f) * 2 * ring : 0;
			blob(x + 2, y + 4, 35, h, 4, fade(pal::ink, 0.25f));
			blob(x + wobble, y, 35, h, 4, pal::ink);
			blob(x + 2 + wobble, y + 2, 31, h - 4, 3, scenery::mix(BAR[i], pal::white, ring));
			gfx::rect(x + 15 + wobble, y + 9, 5, 5, pal::ink);
			gfx::rect(x + 15 + wobble, y + h - 14, 5, 5, pal::ink);
			if (startedIn(x - 1, 82, 38, 112) && touchStarted()) playBar(i);
		}
		text(12, 217, "PLAY ALONG WHILE YOU WAIT!", pal::inkSoft);
		if (!finishing && button(214, 208, 100, 25, pal::paper, "CANCEL")) leaveUpdate();
		return;
	}
	if (trip == Trip::Land) {
		const int left = (RESTART_AFTER - tripTime) / 60 + 1, beat = tripTime % 60;
		textC(160, 56, "STARTING AGAIN IN", pal::inkSoft);
		snprintf(b, sizeof b, "%d", left > 5 ? 5 : left);
		blob(120, 76, 80, 80, 6, pal::ink);
		blob(122, 78, 76, 76, 6, BAR[left % KEYS]);
		textC(160 + (beat < 6 ? 1 : 0), 98 - (beat < 6 ? 6 - beat : 0), b, pal::ink, 5);
		textC(160, 172, "ALL YOUR SONGS ARE RIGHT WHERE YOU LEFT THEM.", pal::inkSoft);
		if (button(70, 196, 180, 34, pal::mint, "START IT NOW", S_PLAY) || act) todo = Todo::Restart;
		return;
	}

	card(6, 38, 308, 124, pal::paper, pal::inkSoft);
	if (trip == Trip::Look) {
		static const char* const dots[] = {"", ".", "..", "..."};
		snprintf(b, sizeof b, "LOOKING%s", dots[ticks / 20 % 4]);
		text(160 - textW("LOOKING...", 2) / 2, 78, b, pal::ink, 2);
		textC(160, 108, "ASKING GITHUB ABOUT NEW VERSIONS", pal::inkSoft);
	} else if (trip == Trip::Found) {
		snprintf(b, sizeof b, "CHIP WAVE %s", s.offer.version);
		text(18, 48, b, pal::ink, 2);
		snprintf(b, sizeof b, "%d.%d MB", int(s.size / 1000000), int(s.size / 100000 % 10));
		text(302 - textW(b), 52, b, pal::grey);
		gfx::rect(14, 68, 292, 1, pal::lilac);
		for (int i = 0; i < s.offer.noteCount; i++) {
			const float in = scenery::easeOutBack((tripTime - 20 - i * 8) / 18.0f);
			if (in <= 0) continue;
			icon(S_LEAD, 12 + 12 * in, 84 + i * 20, BAR[(i * 3) % KEYS]);
			text(24 + 12 * in, 81 + i * 20, s.offer.notes[i], pal::ink);
		}
		if (!s.offer.noteCount) textC(160, 104, "FRESH FEATURES AND FIXES!", pal::inkSoft);
	} else if (trip == Trip::Same) {
		textC(160, 72, "NOTHING NEW TODAY!", pal::ink, 2);
		textC(160, 104, "LEAN BACK AND MAKE SOME MUSIC.", pal::inkSoft);
		snprintf(b, sizeof b, "YOU HAVE VERSION %s", CHIPWAVE_VERSION);
		textC(160, 126, b, pal::grey);
	} else {
		textC(160, 72, "SHALL WE TRY AGAIN?", pal::ink, 2);
		textC(160, 104, "NOTHING CHANGED: YOUR CHIP WAVE AND", pal::inkSoft);
		textC(160, 117, "YOUR SONGS ARE JUST AS THEY WERE.", pal::inkSoft);
	}
	text(16, 175, "LOOK ONCE A DAY", pal::ink);
	if (button(222, 168, 82, 22, settings.updates ? pal::mint : pal::mist, settings.updates ? "ON" : "OFF")) settings.updates ^= 1;
	if (trip == Trip::Found) {
		if (button(6, 200, 110, 33, pal::paper, "LATER")) { leaveUpdate(); return; }
		if (button(122, 200, 192, 33, pal::coral, "LET'S GO!", S_CHECK, Normal, keysLast) || act) takeOff();
	} else if (trip == Trip::Oops) {
		if (button(6, 200, 150, 33, pal::paper, "BACK")) { leaveUpdate(); return; }
		if (button(164, 200, 150, 33, pal::mint, "TRY AGAIN", S_REPEAT, Normal, keysLast) || act) { updater::look(); watching = true; tripShow(Trip::Look); }
	} else if (button(110, 204, 100, 28, trip == Trip::Same ? pal::mint : pal::paper, trip == Trip::Same ? "NICE!" : "CANCEL", -1, Normal, keysLast && trip == Trip::Same) || (act && trip == Trip::Same)) leaveUpdate();
}

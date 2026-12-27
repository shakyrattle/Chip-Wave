// Sharing: the export pages, and carrying a song over to a friend's console.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <chrono>
#include <cmath>
#include <cstring>

using namespace ui;

// ---------------------------------------------------------------- export
void App::drawShare() {
	const bool act = activate, f = keysLast;
	activate = false;
	card(6, 5, 308, 26, pal::aqua, pal::violet);
	textC(160, 11, "SHARE", pal::ink, 2);
	char size[48];
	const uint32_t blocks = WavExport::expectedBlocks(proj);
	snprintf(size, sizeof size, "AUDIO FOR ANY PHONE OR PC, ABOUT %d MB", int(blocks * WavExport::BLOCK_BYTES / 1000000) + 1);
	struct Item { const char *label, *about; Spr icon; Color c; };
	const Item items[3] = {
		{"SEND TO A FRIEND", "WIRELESS, TO ANOTHER 3DS NEARBY", S_WIFI, pal::pink},
		{"EXPORT WAV", size, S_SPEAKER, pal::lemon},
		{"EXPORT MIDI", "NOTES FOR OTHER MUSIC PROGRAMS", S_LEAD, pal::mint},
	};
	for (int i = 0; i < 3; i++) {
		const int y = 42 + i * 54;
		const bool hit = button(6, y, 308, 47, items[i].c, nullptr, -1, Normal, f && focus == i);
		const int sink = startedIn(6, y, 308, 47) ? 2 : 0;
		icon(items[i].icon, 34, y + 22 + sink, pal::ink, 2);
		text(64, y + 9 + sink, items[i].label, pal::ink, 2);
		text(64, y + 29 + sink, items[i].about, pal::inkSoft);
		if (!hit && !(act && focus == i)) continue;
		focus = i;
		if (i == 0) startLink(true);
		else todo = i == 1 ? Todo::ExportWav : Todo::ExportMidi;
		return;
	}
	if (button(110, 208, 100, 25, pal::paper, "BACK")) closePage();
}

void App::beginExport(bool asWav) {
	audioStop();
	page = Page::Export;
	exportExt = asWav ? "wav" : "mid";
	exportState = Export::Failed;
	exportFile = storage::exportOpen(proj.name, exportExt);
	if (!exportFile) return;
	if (asWav) {
		uint8_t blank[WavExport::HEADER] = {}; // the sizes are known only at the end
		if (wav.begin(proj) && fwrite(blank, sizeof blank, 1, exportFile) == 1) { exportState = Export::Running; return; }
		endExport(false);
		return;
	}
	const size_t n = midiEncode(proj, nullptr);
	uint8_t* data = static_cast<uint8_t*>(malloc(n));
	if (data) midiEncode(proj, data);
	const bool ok = data && fwrite(data, 1, n, exportFile) == n;
	free(data);
	endExport(ok);
}
void App::endExport(bool ok) {
	wav.end();
	if (!exportFile) return;
	ok = storage::exportClose(exportFile, proj.name, exportExt, ok);
	exportFile = nullptr;
	exportState = ok ? Export::Finished : Export::Failed;
}
void App::pumpExport() {
	if (exportState != Export::Running) return;
	static int16_t mix[16][BLOCK * 2];
	const auto began = std::chrono::steady_clock::now();
	do { // as much as fits between two frames
		int n = 0;
		while (n < 16 && wav.render(mix[n])) n++;
		if (fwrite(mix, WavExport::BLOCK_BYTES, n, exportFile) != size_t(n)) { endExport(false); return; }
		if (n < 16) {
			uint8_t head[WavExport::HEADER];
			WavExport::header(wav.blocks(), head);
			endExport(fseek(exportFile, 0, SEEK_SET) == 0 && fwrite(head, sizeof head, 1, exportFile) == 1);
			return;
		}
	} while (std::chrono::steady_clock::now() - began < std::chrono::milliseconds(9));
}

void App::drawExport() {
	const bool running = exportState == Export::Running, done = exportState == Export::Finished;
	const bool act = activate;
	activate = false;
	card(6, 5, 308, 26, done ? pal::mint : running ? pal::lemon : pal::peach, pal::violet);
	textC(160, 11, done ? "ALL DONE!" : running ? "RECORDING..." : "OH NO!", pal::ink, 2);
	// a cassette, turning while it records
	card(75, 44, 170, 100, pal::violet, pal::inkSoft, 6);
	blob(87, 52, 146, 24, 3, pal::paper);
	textC(160, 60, proj.name, pal::ink);
	blob(103, 84, 114, 36, 6, pal::ink);
	const float p = done ? 1 : wav.progress();
	for (int r = 0; r < 2; r++) {
		const float cx = r ? 193 : 127, turn = running ? ticks * 0.09f : 0.4f;
		const int tape = 9 + int((r ? p : 1 - p) * 6);
		blob(cx - tape, 102 - tape, tape * 2, tape * 2, 5, pal::inkSoft);
		blob(cx - 7, 95, 14, 14, 4, pal::paper);
		for (int k = 0; k < 3; k++) gfx::rect(cx + cosf(turn + k * 2.094f) * 5 - 1, 102 + sinf(turn + k * 2.094f) * 5 - 1, 3, 3, pal::ink);
	}
	gfx::rect(120, 132, 80, 8, pal::ink);
	gfx::rect(122, 134, 76, 6, pal::lilac);
	char b[96];
	if (running) {
		gfx::rect(30, 160, 260, 12, pal::ink);
		gfx::rect(31, 161, 258, 10, pal::mist);
		if (p > 0) gfx::rectH(31, 161, p * 258, 10, pal::pink, pal::lemon);
		snprintf(b, sizeof b, "%d%%", int(p * 100));
		textC(160, 182, b, pal::inkSoft);
	} else if (done) {
		textC(160, 158, "SAVED ON YOUR SD CARD:", pal::inkSoft);
		textC(160, 173, "/3DS/CHIPWAVE/EXPORTS/", pal::ink);
		snprintf(b, sizeof b, "%s.%s", proj.name, exportExt[0] == 'w' ? "WAV" : "MID");
		textC(160, 186, b, pal::coral);
	} else textC(160, 170, cardOk ? "IS THERE ROOM LEFT ON THE SD CARD?" : "NO SD CARD FOUND.", pal::inkSoft);
	if (button(110, 208, 100, 25, running ? pal::paper : pal::mint, running ? "CANCEL" : "DONE") || (act && !running)) closePage();
}

// ---------------------------------------------------------------- song transfer
void App::startLink(bool send) {
	if (held.mode != Grab::None) drop();
	if (!send && !storage::ready()) { toast("NO SD CARD TO KEEP SONGS ON", pal::peach); return; }
	audioStop();
	const char* me = settings.artist[0] ? settings.artist : "A FRIEND";
	if (scene != Scene::Link) linkBack = scene;
	linkSend = send;
	foundCount = 0;
	focus = 0;
	if (send) {
		wireless::Host h = {};
		strcpy(h.name, me);
		strcpy(h.song, proj.name);
		if (!transfer.offer(proj, me)) { toast("NOT ENOUGH MEMORY", pal::peach); return; }
		wireless::host(h);
	} else {
		transfer.ask(me);
		wireless::search();
	}
	scene = Scene::Link;
	menuOpen = false;
	menuAnim = 0;
	intro = 0;
	showUp = 0;
	cartY = 0;
	linkShow(Show::Look);
}
void App::leaveLink() {
	wireless::close();
	transfer.reset();
	audioStop();
	allDirty = true; // a gift may have been playing from the audio thread's copy
	scene = linkBack;
	intro = 0;
	if (scene == Scene::Title) { sceneTime = 1000; if (!storage::lastName(lastFile)) lastFile[0] = 0; }
}
void App::linkShow(Show s) {
	show = s;
	showTime = 0;
}
void App::chirp(int pitch) {
	if (settings.sounds) audio::send({Command::Blip, uint8_t(pitch)});
}
void App::launchSong() {
	transfer.launch();
	linkShow(Show::Fly);
}

void App::updateLink() {
	showTime++;
	const wireless::State st = wireless::state();
	if (st == wireless::State::Connected) transfer.tick(wireless::pipe());
	const Transfer::Stage stage = transfer.stage();
	const bool safe = show == Show::Win || show == Show::Oops || stage == Transfer::Stage::Done;
	if (!safe && (st == wireless::State::Unavailable || st == wireless::State::Lost || stage == Transfer::Stage::Failed)) {
		oops = st == wireless::State::Unavailable ? "WIRELESS ISN'T AVAILABLE. IS IT SWITCHED ON?" : "THE CONNECTION WAS LOST. MOVE A BIT CLOSER?";
		linkShow(Show::Oops);
	}
	static const uint8_t scale[] = {60, 62, 64, 67, 69};
	switch (show) {
	case Show::Look:
		if (!linkSend) foundCount = wireless::found(foundHosts);
		if (showTime % 90 == 1) chirp(linkSend ? 72 : 67);
		if (st == wireless::State::Connected || st == wireless::State::Joining) linkShow(Show::Meet);
		break;
	case Show::Meet:
		if (stage >= Transfer::Stage::Ready && showTime > 20) linkShow(Show::Ready);
		break;
	case Show::Ready:
		if (showTime == 2) chirp(72);
		if (showTime == 10) chirp(79);
		if (!linkSend && stage >= Transfer::Stage::Moving && showTime > 40) linkShow(Show::Fly);
		break;
	case Show::Fly: {
		const float real = transfer.progress(), step = 1 / 270.0f; // even a tiny song gets its moment
		showUp += real - showUp > step ? step : real - showUp;
		if (showTime % 9 == 0) { const int k = int(showUp * 14); chirp(scale[k % 5] + 12 + k / 5 * 12 - (showTime % 18 ? 0 : 5)); }
		if (stage == Transfer::Stage::Done && showUp > 0.999f) {
			linkShow(Show::Win);
			if (!linkSend) todo = Todo::KeepGift;
		}
		break;
	}
	case Show::Win: {
		static const uint8_t fanfare[] = {72, 76, 79, 84, 0, 79, 84};
		const int t = showTime - (linkSend ? 0 : 60);
		if (t >= 0 && t % 7 == 0 && t / 7 < 7 && fanfare[t / 7]) chirp(fanfare[t / 7]);
		if (!linkSend && t == 70 && audio::ok()) { // the gift plays itself
			audio::publishAll(spare);
			audio::send({Command::PlaySong, 0, 1});
		}
		break;
	}
	case Show::Oops: break;
	}
}

void App::keepGift() {
	FileResult r = projectDecode(transfer.data(), transfer.size(), spare);
	if (r == FileResult::Ok) {
		char name[NAME_LEN + 1];
		strcpy(name, spare.name);
		for (int i = 2; i < 100 && storage::exists(spare.name); i++) snprintf(spare.name, sizeof spare.name, "%.17s %d", name, i); // never replaces a song
		r = storage::save(spare);
	}
	if (r == FileResult::Ok) return;
	oops = r == FileResult::NewerVersion ? "YOUR FRIEND HAS A NEWER CHIP WAVE. UPDATE YOURS!" : r == FileResult::NoCard || r == FileResult::IoError ? "THE SONG COULDN'T BE SAVED ON THE SD CARD." : "THE SONG ARRIVED BROKEN.";
	linkShow(Show::Oops);
}

void App::linkKeys(uint32_t down, uint32_t rep) {
	activate = down & key::A;
	if (rep & (key::Down | key::PadDown)) focus++;
	if (rep & (key::Up | key::PadUp)) focus--;
	focus = focus < 0 || !foundCount ? 0 : focus >= foundCount ? foundCount - 1 : focus;
	if (down & key::B) leaveLink();
}

// --- pictures
static void confetti(int t) {
	static const Color c[] = {pal::coral, pal::lemon, pal::mint, pal::aqua, pal::violet, pal::white};
	for (int i = 0; i < 46; i++) {
		const float y = -20 + t * (1.2f + i % 5 * 0.25f) - i % 9 * 14;
		if (y < -10) continue;
		const float x = (i * 97) % 400 + sinf(t * 0.06f + i) * 9;
		const int flip = (t / 6 + i) % 3;
		gfx::rect(x, float(int(y) % 260), flip ? 5 : 3, flip == 1 ? 3 : 6, c[i % 6]);
	}
}
static void cartridge(float x, float y, const char* song, const char* artist, Color c, int w = 150, int h = 84) {
	blob(x + 4, y + 5, w, h, 5, fade(pal::ink, 0.3f));
	blob(x, y, w, h, 5, pal::ink);
	blob(x + 2, y + 2, w - 4, h - 4, 4, c);
	gfx::rect(x + 8, y + 5, w - 16, 1, fade(pal::white, 0.7f));
	for (int i = 0; i < 5; i++) gfx::rect(x + w / 2 - 34 + i * 15, y + h - 9, 8, 7, pal::lemon); // contacts
	blob(x + 9, y + 11, w - 18, h - 28, 3, pal::ink);
	blob(x + 10, y + 12, w - 20, h - 30, 2, pal::paper);
	textC(x + w / 2, y + 18, song, pal::ink);
	char b[NAME_LEN + 8];
	snprintf(b, sizeof b, artist[0] ? "BY %s" : "%s", artist);
	textC(x + w / 2, y + 31, b, pal::inkSoft);
	if (h > 70) for (int i = 0; i < 24; i++) gfx::rect(x + w / 2 - 48 + i * 4, y + 53 - (i * 7 + ticks / 6) % 9, 3, 3, i % 2 ? pal::violet : pal::pink);
}
static void box(float x, float y, float full, bool open) { // 84 wide; notes fall in from above
	blob(x - 42, y, 84, 52, 3, pal::ink);
	gfx::rect(x - 40, y + 2, 80, 48, pal::coral);
	if (full > 0) gfx::rectV(x - 40, y + 50 - full * 48, 80, full * 48, pal::lemon, pal::peach);
	gfx::rect(x - 6, y + 2, 12, 48, pal::white);
	if (open) return;
	blob(x - 47, y - 12, 94, 16, 3, pal::ink);
	gfx::rect(x - 45, y - 10, 90, 12, pal::pink);
	gfx::rect(x - 6, y - 10, 12, 12, pal::white);
	blob(x - 18, y - 24, 16, 13, 4, pal::ink); // the bow
	blob(x + 2, y - 24, 16, 13, 4, pal::ink);
	gfx::rect(x - 15, y - 21, 10, 7, pal::white);
	gfx::rect(x + 5, y - 21, 10, 7, pal::white);
}
static void nameTag(float x, float y, const char* s, Color c) {
	const int w = textW(s) + 12;
	x = x - w / 2 < 4 ? 4 + w / 2 : x + w / 2 > 396 ? 396 - w / 2 : x;
	blob(x - w / 2, y, w, 15, 3, pal::ink);
	blob(x - w / 2 + 1, y + 1, w - 2, 13, 2, c);
	textC(x, y + 4, s, pal::ink);
}
static void banner(const char* big, const char* small) {
	const int a = textW(big, 2), b = textW(small), w = (a > b ? a : b) + 32;
	card(200 - w / 2, 10, w, 44, pal::paper, pal::violet, 6);
	textShadow(200 - a / 2, 18, big, pal::ink, pal::pink, 2);
	textC(200, 38, small, pal::inkSoft);
}

void App::drawLinkTop() {
	const int t = showTime;
	const bool blink = ticks % 220 < 8;
	const char* me = settings.artist[0] ? settings.artist : "YOU";
	const char* you = transfer.peer()[0] ? transfer.peer() : "FRIEND";
	char b[80];
	scenery::sky(show == Show::Fly ? 0.5f + 0.5f * sinf(t * 0.2f) : 0);
	scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
	const float ground = 160;

	switch (show) {
	case Show::Look: {
		for (int k = 0; k < 3; k++) { // rings going out when sending, coming in when listening
			const int age = (ticks + k * 40) % 120, r = 34 + (linkSend ? age : 120 - age);
			const float a = (linkSend ? 120 - age : age) / 120.0f;
			for (int i = 0; i < 30; i++) {
				const float w = i * 0.2094f;
				gfx::rect(200 + cosf(w) * r - 2, ground + 20 + sinf(w) * r - 2, 5, 5, fade(linkSend ? pal::white : pal::violet, a));
			}
		}
		const bool hop = ticks % 40 < 20;
		scenery::chip(173, ground - (hop ? 4 : 0), 3, hop, blink);
		banner(linkSend ? "HELLOOO?" : "SHHH, LISTEN...", linkSend ? "LOOKING FOR A FRIEND NEARBY" : foundCount ? "I HEAR SOMETHING! PICK IT BELOW" : "LISTENING FOR SONGS IN THE AIR");
		break;
	}
	case Show::Meet:
	case Show::Ready: {
		const float in = show == Show::Ready ? scenery::easeOutBack(t / 26.0f) : 0;
		const bool hop = ticks % 24 < 12;
		const float mx = 173 - in * 83, yx = 420 - in * 158;
		scenery::chip(mx, ground - (hop ? 5 : 0), 3, hop, blink);
		if (show == Show::Meet) { banner("OH!", "SOMEONE IS THERE..."); break; }
		scenery::chip(yx, ground - (hop ? 0 : 5), 3, !hop, false);
		nameTag(mx + 27, ground - 24, me, pal::mint);
		nameTag(yx + 27, ground - 24, you, pal::pink);
		snprintf(b, sizeof b, linkSend ? "FLICK YOUR SONG UP TO %s" : "%s HAS A SONG FOR YOU", you);
		banner(linkSend ? "READY WHEN YOU ARE!" : "GET READY TO CATCH!", b);
		break;
	}
	case Show::Fly: {
		static const Color c[] = {pal::coral, pal::violet, pal::white, pal::aqua, pal::lemon, pal::mint};
		const bool hop = ticks % 16 < 8;
		if (linkSend) {
			scenery::chip(173, ground + 8 - (hop ? 6 : 0), 3, hop, false);
			const float rise = scenery::easeOutBack(t / 24.0f), melt = 1 - showUp;
			if (melt > 0.02f) cartridge(125, 250 - rise * 162 + sinf(t * 0.1f) * 3, proj.name, proj.artist, pal::violet, 150, 60);
		}
		for (int i = 0; i < 18; i++) {
			const float along = float((t * 3 + i * 23) % 414) / 414;
			if (t * 3 < i * 23 || (linkSend ? showUp : showUp - along * 0.1f) > 0.985f) continue; // starts one by one, and dries up at the end
			const float y = linkSend ? 100 - along * 130 - 18 : -16 + along * 158;
			const float sway = linkSend ? along : 1 - along;
			icon(i % 3 ? S_LEAD : S_SONG, 200 + sinf(along * 7 + i * 1.7f) * (14 + sway * 90), y, pal::ink, 2);
			icon(i % 3 ? S_LEAD : S_SONG, 199 + sinf(along * 7 + i * 1.7f) * (14 + sway * 90), y - 2, c[i % 6], 2);
		}
		if (!linkSend) {
			scenery::chip(92, ground - (hop ? 5 : 0), 3, hop, false);
			box(200, 150 + (hop ? 1 : 0), showUp, true);
		}
		snprintf(b, sizeof b, linkSend ? "FLY, LITTLE SONG!" : "HERE IT COMES!");
		card(200 - textW(b, 2) / 2 - 12, 8, textW(b, 2) + 24, 26, pal::paper, pal::violet, 5);
		textShadow(200 - textW(b, 2) / 2, 14, b, pal::ink, pal::pink, 2);
		break;
	}
	case Show::Win: {
		if (linkSend) {
			const bool hop = ticks % 24 < 12;
			scenery::chip(90, ground - (hop ? 14 : 0), 3, hop, false);
			scenery::chip(262, ground - (hop ? 0 : 14), 3, !hop, false);
			nameTag(117, ground - 38, me, pal::mint);
			nameTag(289, ground - 38, you, pal::pink);
			confetti(t);
			snprintf(b, sizeof b, "%s HAS YOUR SONG NOW", you);
			banner("DELIVERED!", b);
			break;
		}
		if (t < 60) { // it wriggles, more and more
			const float wild = t / 60.0f * 6;
			scenery::chip(92, ground, 3, false, t / 4 % 2);
			box(200 + sinf(t * 1.1f) * wild, 150 - (t % 20 < 10 ? wild : 0), 1, false);
			banner("WHAT COULD IT BE...", "IT'S WIGGLING!");
			break;
		}
		const int o = t - 60;
		for (int k = 0; k < 14; k++) // rays
			for (int d = 40; d < 230; d += 16) {
				const float w = k * 0.4488f + ticks * 0.008f, s = 4 + d / 26.0f;
				gfx::rect(200 + cosf(w) * d - s / 2, 112 + sinf(w) * d - s / 2, s, s, fade(pal::lemon, 0.75f));
			}
		scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
		const bool hop = o < 70 ? o / 7 % 2 : bounce > 0;
		scenery::chip(92, ground - (hop ? 10 : 0), 3, hop, false);
		scenery::chip(254, ground - (hop ? 0 : 10), 3, !hop, false);
		box(200, 160, 1, true);
		const float up = scenery::easeOutBack(o / 30.0f);
		confetti(o);
		cartridge(125, 170 - up * 100 + (o > 40 ? sinf(o * 0.07f) * 3 : 0), transfer.song(), transfer.artist(), pal::mint);
		snprintf(b, sizeof b, "A SONG FROM %s", you);
		banner("YOU GOT A SONG!", b);
		if (o < 10) gfx::rect(0, 0, 400, 240, fade(pal::white, 1 - o / 10.0f));
		break;
	}
	case Show::Oops:
		for (int i = 0; i < 24; i++) gfx::rect((i * 53) % 400, (i * 71 + ticks * 4) % 210, 2, 9, pal::violet); // sad little rain
		scenery::chip(173, ground, 3, false, true);
		banner("OH NO!", oops);
		break;
	}
	scenery::wave(400, 226, ticks / 5.0f + 6, pal::mint, 12);
}

void App::drawLinkBottom() {
	const bool act = activate;
	activate = false;
	char b[80];
	card(6, 5, 308, 26, linkSend ? pal::pink : pal::aqua, pal::violet);
	textC(160, 11, linkSend ? "SEND A SONG" : "RECEIVE A SONG", pal::ink, 2);
	switch (show) {
	case Show::Look:
		if (linkSend) {
			cartridge(85, 50 + sinf(ticks * 0.05f) * 4, proj.name, proj.artist, pal::violet);
			textC(160, 158, "ON THE OTHER 3DS, OPEN CHIP WAVE,", pal::ink);
			textC(160, 171, "TAP LOAD PROJECT, THEN RECEIVE.", pal::ink);
			textC(160, 187, "HOLD THE TWO CLOSE TOGETHER.", pal::inkSoft);
		} else {
			card(6, 38, 308, 162, pal::paper, pal::inkSoft);
			for (int i = 0; i < foundCount; i++) {
				const int y = 44 + i * 38;
				const bool hit = button(13, y, 294, 34, patternColor(i), nullptr, -1, Normal, keysLast && focus == i);
				const int sink = startedIn(13, y, 294, 34) ? 2 : 0;
				icon(S_WIFI, 32, y + 16 + sink, pal::ink);
				text(50, y + 7 + sink, foundHosts[i].song, pal::ink);
				snprintf(b, sizeof b, "FROM %s", foundHosts[i].name);
				text(50, y + 19 + sink, b, pal::inkSoft);
				if (hit || (act && focus == i)) { wireless::join(i); return; }
			}
			if (!foundCount) {
				static const char* const dots[] = {"", ".", "..", "..."};
				snprintf(b, sizeof b, "SEARCHING%s", dots[ticks / 20 % 4]);
				text(160 - textW("SEARCHING...", 2) / 2, 78, b, pal::ink, 2);
				textC(160, 118, "ON THE OTHER 3DS, OPEN A PROJECT,", pal::inkSoft);
				textC(160, 131, "TAP THE MENU, SHARE, THEN SEND.", pal::inkSoft);
				textC(160, 153, "HOLD THE TWO CLOSE TOGETHER.", pal::grey);
			}
		}
		break;
	case Show::Meet:
		textC(160, 110, "CONNECTING...", pal::ink, 2);
		break;
	case Show::Ready:
		if (linkSend) {
			const bool mine = startedIn(85, 100, 150, 84);
			if (mine && touchStarted()) pressY = touchY();
			if (mine && touchHeld()) {
				cartY = touchY() - pressY;
				if (cartY > 14) cartY = 14;
			} else if (cartY < -40) { launchSong(); return; } // let go high enough
			else cartY *= 0.7f;                              // springs back
			for (int i = 0; i < 4; i++) { // arrows running up
				const int k = (ticks / 7 + i) % 4;
				textC(160, 46 + i * 12, "^", k == 3 ? pal::coral : pal::lilac, 2);
			}
			cartridge(85, 100 + cartY, proj.name, proj.artist, mine ? pal::pink : pal::violet);
			if (cartY < -70 || act) { launchSong(); return; }
			if (!mine) textC(160, 192, "SLIDE IT UP TO SEND!", pal::ink);
		} else {
			box(160, 108 + (ticks % 40 < 20 ? 0 : 2), 0, true);
			textC(160, 72, transfer.song(), pal::ink, 2);
			textC(160, 184, "WAITING FOR THE THROW...", pal::inkSoft);
		}
		break;
	case Show::Fly: {
		if (linkSend && showTime < 14) cartridge(85, 100 + cartY - showTime * showTime * 1.4f, proj.name, proj.artist, pal::pink);
		card(6, 74, 308, 88, pal::paper, pal::inkSoft);
		for (int i = 0; i < 5; i++) gfx::rect(14, 98 + i * 10, 292, 1, pal::lilac); // the song writes itself on a stave
		static const uint8_t tune[] = {4, 2, 3, 1, 0, 2, 5, 3, 4, 6, 5, 3, 1, 2, 0, 1};
		const int at = 24 + int(showUp * 262);
		for (int i = 0; i < 16; i++) {
			const int x = 32 + i * 17;
			if (x > at) break;
			const int fresh = at - x < 12 ? 2 : 0;
			icon(S_LEAD, x, 138 - tune[i] * 6 - fresh, pal::ink);
			icon(S_LEAD, x, 137 - tune[i] * 6 - fresh, i % 3 == 0 ? pal::coral : i % 3 == 1 ? pal::violet : pal::inkSoft);
		}
		scenery::chip(at - 16, 124 - (ticks % 12 < 6 ? 3 : 0), 2, ticks % 12 < 6, false);
		snprintf(b, sizeof b, "%d%%", int(showUp * 100 + 0.5f));
		if (!linkSend || showTime >= 14) textC(160, 46, b, pal::ink, 2);
		textC(160, 182, "KEEP THE TWO CLOSE TOGETHER", pal::inkSoft);
		break;
	}
	case Show::Win:
		if (linkSend) {
			card(30, 60, 260, 84, pal::paper, pal::inkSoft, 6);
			textC(160, 78, proj.name, pal::ink, textW(proj.name, 2) < 250 ? 2 : 1);
			textC(160, 106, "LANDED SAFELY.", pal::inkSoft);
			textC(160, 120, "YOU STILL HAVE YOUR COPY, OF COURSE.", pal::grey);
			if (button(6, 200, 176, 33, pal::pink, "SEND TO SOMEONE ELSE", S_WIFI)) { startLink(true); return; }
			if (button(190, 200, 124, 33, pal::mint, "DONE", S_CHECK) || act) leaveLink();
			return;
		}
		if (showTime < 110) { textC(160, 110, showTime < 60 ? "..." : "!!!", pal::ink, 3); return; }
		card(30, 56, 260, 92, pal::paper, pal::inkSoft, 6);
		textC(160, 72, spare.name, pal::ink, textW(spare.name, 2) < 250 ? 2 : 1);
		if (spare.artist[0]) { snprintf(b, sizeof b, "BY %s", spare.artist); textC(160, 96, b, pal::inkSoft); }
		snprintf(b, sizeof b, "%d BPM, %d PART%s, %d TRACKS", spare.bpm, spare.slots(), spare.slots() == 1 ? "" : "S", spare.tracks());
		textC(160, 112, b, pal::inkSoft);
		textC(160, 128, "SAVED WITH YOUR PROJECTS", pal::coral);
		if (button(6, 200, 176, 33, pal::lemon, "OPEN IN THE STUDIO", S_PENCIL)) {
			if (linkBack == Scene::Studio && dirty) { menuOpen = true; page = Page::Confirm; asking = Ask::OpenGift; focus = 0; }
			else openGift();
			return;
		}
		if (button(190, 200, 124, 33, pal::mint, "DONE", S_CHECK) || act) leaveLink();
		return;
	case Show::Oops:
		textC(160, 100, "SHALL WE TRY AGAIN?", pal::ink, 2);
		if (button(6, 200, 150, 33, pal::mint, "TRY AGAIN", S_REPEAT) || act) { startLink(linkSend); return; }
		if (button(164, 200, 150, 33, pal::paper, "BACK")) leaveLink();
		return;
	}
	if (button(110, 208, 100, 25, pal::paper, "CANCEL")) leaveLink();
}
void App::openGift() {
	strcpy(lastFile, spare.name); // the gift, under the name it was saved as
	leaveLink();
	todo = Todo::Continue;
}

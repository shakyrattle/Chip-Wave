// Sharing: carrying a song over to a friend's console.
#include "app.h"
#include "../platform/audio.h"
#include "../platform/updater.h"
#include "scenery.h"
#include <cmath>
#include <cstring>

using namespace ui;

// ---------------------------------------------------------------- song transfer
void App::startLink(bool send) {
	if (held.mode != Grab::None) drop();
	if (!send && !storage::ready()) { toast("NO SD CARD TO KEEP SONGS ON", pal::peach); return; }
	audioStop();
	if (!send) picked = false;
	updater::shutdown(); // both use the wireless hardware
	const char* me = settings.artist[0] ? settings.artist : "A FRIEND";
	if (scene != Scene::Link) linkBack = scene;
	linkSend = send;
	foundCount = 0;
	focus = 0;
	if (send) {
		wireless::Host h = {};
		strcpy(h.name, me);
		strcpy(h.song, subject().name);
		if (!transfer.offer(subject(), me)) { toast("NOT ENOUGH MEMORY", pal::peach); return; }
		wireless::host(h);
	} else {
		transfer.ask(me);
		wireless::search();
	}
	if (scene != Scene::Link) linkFromShelf = !send && menuOpen && page == Page::Load;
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
	if (picked || linkFromShelf) { // back to where it began
		menuOpen = true;
		menuAnim = 1;
		if (picked) { page = Page::Details; focus = 0; }
		else { page = Page::Load; todo = Todo::Relist; }
	}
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
		if (r == FileResult::Ok) {
			char file[NAME_LEN + 1], from[NAME_LEN + 1];
			storage::fileName(spare.name, file);
			tidyName(transfer.peer(), from);
			storage::setReceived(file, from[0] ? from : "A FRIEND");
			shelf = 1;
		}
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
		scenery::banner(linkSend ? "HELLOOO?" : "SHHH, LISTEN...", linkSend ? "LOOKING FOR A FRIEND NEARBY" : foundCount ? "I HEAR SOMETHING! PICK IT BELOW" : "LISTENING FOR SONGS IN THE AIR");
		break;
	}
	case Show::Meet:
	case Show::Ready: {
		const float in = show == Show::Ready ? scenery::easeOutBack(t / 26.0f) : 0;
		const bool hop = ticks % 24 < 12;
		const float mx = 173 - in * 83, yx = 420 - in * 158;
		scenery::chip(mx, ground - (hop ? 5 : 0), 3, hop, blink);
		if (show == Show::Meet) { scenery::banner("OH!", "SOMEONE IS THERE..."); break; }
		scenery::chip(yx, ground - (hop ? 0 : 5), 3, !hop, false);
		scenery::nameTag(mx + 27, ground - 24, me, pal::mint);
		scenery::nameTag(yx + 27, ground - 24, you, pal::pink);
		snprintf(b, sizeof b, linkSend ? "FLICK YOUR SONG UP TO %s" : "%s HAS A SONG FOR YOU", you);
		scenery::banner(linkSend ? "READY WHEN YOU ARE!" : "GET READY TO CATCH!", b);
		break;
	}
	case Show::Fly: {
		static const Color c[] = {pal::coral, pal::violet, pal::white, pal::aqua, pal::lemon, pal::mint};
		const bool hop = ticks % 16 < 8;
		if (linkSend) {
			scenery::chip(173, ground + 8 - (hop ? 6 : 0), 3, hop, false);
			const float rise = scenery::easeOutBack(t / 24.0f), melt = 1 - showUp;
			if (melt > 0.02f) scenery::cartridge(125, 250 - rise * 162 + sinf(t * 0.1f) * 3, subject().name, subject().artist, pal::violet, 150, 60);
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
			scenery::box(200, 150 + (hop ? 1 : 0), showUp, true);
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
			scenery::nameTag(117, ground - 38, me, pal::mint);
			scenery::nameTag(289, ground - 38, you, pal::pink);
			scenery::confetti(t);
			snprintf(b, sizeof b, "%s HAS YOUR SONG NOW", you);
			scenery::banner("DELIVERED!", b);
			break;
		}
		if (t < 60) { // it wriggles, more and more
			const float wild = t / 60.0f * 6;
			scenery::chip(92, ground, 3, false, t / 4 % 2);
			scenery::box(200 + sinf(t * 1.1f) * wild, 150 - (t % 20 < 10 ? wild : 0), 1, false);
			scenery::banner("WHAT COULD IT BE...", "IT'S WIGGLING!");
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
		scenery::box(200, 160, 1, true);
		const float up = scenery::easeOutBack(o / 30.0f);
		scenery::confetti(o);
		scenery::cartridge(125, 170 - up * 100 + (o > 40 ? sinf(o * 0.07f) * 3 : 0), transfer.song(), transfer.artist(), pal::mint);
		snprintf(b, sizeof b, "A SONG FROM %s", you);
		scenery::banner("YOU GOT A SONG!", b);
		if (o < 10) gfx::rect(0, 0, 400, 240, fade(pal::white, 1 - o / 10.0f));
		break;
	}
	case Show::Oops:
		for (int i = 0; i < 24; i++) gfx::rect((i * 53) % 400, (i * 71 + ticks * 4) % 210, 2, 9, pal::violet); // sad little rain
		scenery::chip(173, ground, 3, false, true);
		scenery::banner("OH NO!", oops);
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
			scenery::cartridge(85, 50 + sinf(ticks * 0.05f) * 4, subject().name, subject().artist, pal::violet);
			textC(160, 158, "ON THE OTHER 3DS, OPEN CHIP WAVE,", pal::ink);
			textC(160, 171, "TAP MY PROJECTS, THEN RECEIVE.", pal::ink);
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
				textC(160, 118, "ON THE OTHER 3DS, TAP MY PROJECTS,", pal::inkSoft);
				textC(160, 131, "PICK A SONG, THEN SHARE.", pal::inkSoft);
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
			scenery::cartridge(85, 100 + cartY, subject().name, subject().artist, mine ? pal::pink : pal::violet);
			if (cartY < -70 || act) { launchSong(); return; }
			if (!mine) textC(160, 192, "SLIDE IT UP TO SEND!", pal::ink);
		} else {
			scenery::box(160, 108 + (ticks % 40 < 20 ? 0 : 2), 0, true);
			textC(160, 72, transfer.song(), pal::ink, 2);
			textC(160, 184, "WAITING FOR THE THROW...", pal::inkSoft);
		}
		break;
	case Show::Fly: {
		if (linkSend && showTime < 14) scenery::cartridge(85, 100 + cartY - showTime * showTime * 1.4f, subject().name, subject().artist, pal::pink);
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
			textC(160, 78, subject().name, pal::ink, textW(subject().name, 2) < 250 ? 2 : 1);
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
		textC(160, 128, "SAVED IN MY PROJECTS, UNDER RECEIVED", pal::coral);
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
	linkFromShelf = false;
	storage::fileName(spare.name, lastFile); // the gift, under the name it was saved as
	leaveLink();
	todo = Todo::Continue;
}

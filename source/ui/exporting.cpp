// Exporting: Blip climbs the song's own sound while a WAV is recorded, and conducts while a MIDI roll is punched.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <chrono>
#include <cmath>
#include <cstring>
#include <initializer_list>

using namespace ui;

static constexpr int MIDI_FRAMES = 210; // the file takes no time at all; the show does
static constexpr float SLOWEST = 1 / 170.0f; // even a tiny song gets its climb

// ---------------------------------------------------------------- choosing
void App::drawShare() { // from the project menu, or as EXPORT for a song picked on the shelf
	const bool act = activate, f = keysLast;
	activate = false;
	card(6, 5, 308, 26, picked ? pal::lemon : pal::aqua, pal::violet);
	textC(160, 11, picked ? "EXPORT" : "SHARE", pal::ink, 2);
	char size[48];
	const uint32_t blocks = WavExport::expectedBlocks(subject());
	snprintf(size, sizeof size, "AUDIO FOR ANY PHONE OR PC, ABOUT %d MB", int(blocks * WavExport::BLOCK_BYTES / 1000000) + 1);
	struct Item { const char *label, *about; Spr icon; Color c; };
	const Item items[3] = {
		{"SEND TO A FRIEND", "WIRELESS, TO ANOTHER 3DS NEARBY", S_WIFI, pal::pink},
		{"EXPORT WAV", size, S_SPEAKER, pal::lemon},
		{"EXPORT MIDI", "NOTES FOR OTHER MUSIC PROGRAMS", S_LEAD, pal::mint},
	};
	if (picked) textC(160, 48, spare.name, pal::ink, 2);
	for (int k = 0; k < (picked ? 2 : 3); k++) {
		const int i = k + picked, y = 42 + i * 54;
		const bool hit = button(6, y, 308, 47, items[i].c, nullptr, -1, Normal, f && focus == k);
		const int sink = startedIn(6, y, 308, 47) ? 2 : 0;
		icon(items[i].icon, 34, y + 22 + sink, pal::ink, 2);
		text(64, y + 9 + sink, items[i].label, pal::ink, 2);
		text(64, y + 29 + sink, items[i].about, pal::inkSoft);
		if (!hit && !(act && focus == k)) continue;
		focus = k;
		if (i == 0) startLink(true);
		else todo = i == 1 ? Todo::ExportWav : Todo::ExportMidi;
		return;
	}
	if (button(110, 208, 100, 25, pal::paper, "BACK")) closePage();
}

// ---------------------------------------------------------------- the work
void App::beginExport(bool asWav) {
	audioStop();
	page = Page::Export;
	exportExt = asWav ? "wav" : "mid";
	exportState = Export::Failed;
	exportTime = exportHop = 0;
	exportUp = exportY = 0;
	exportFull = false;
	memset(exportWave, 0, sizeof exportWave);
	if (!asWav) { // written once the roll is finished, so CANCEL leaves nothing behind
		if (storage::ready()) exportState = Export::Running;
		return;
	}
	exportFile = storage::exportOpen(subject().name, exportExt);
	if (!exportFile) return;
	uint8_t blank[WavExport::HEADER] = {}; // the sizes are known only at the end
	if (wav.begin(subject()) && fwrite(blank, sizeof blank, 1, exportFile) == 1) exportState = Export::Running;
	else endExport(false);
}
void App::endExport(bool ok) {
	wav.end();
	exportTime = 0;
	if (exportFile) ok = storage::exportClose(exportFile, subject().name, exportExt, ok);
	else ok = false;
	exportFile = nullptr;
	exportState = ok ? Export::Finished : Export::Failed;
}
void App::writeMidi() {
	exportFile = storage::exportOpen(subject().name, exportExt);
	const size_t n = midiEncode(subject(), nullptr);
	uint8_t* data = exportFile ? static_cast<uint8_t*>(malloc(n)) : nullptr;
	if (data) midiEncode(subject(), data);
	const bool ok = data && fwrite(data, 1, n, exportFile) == n;
	free(data);
	endExport(ok);
}
void App::pumpExport() {
	if (page != Page::Export || !menuOpen) return;
	exportTime++;
	if (exportHop) exportHop--;
	if (exportState != Export::Running) {
		static const uint8_t fanfare[] = {72, 76, 79, 84, 0, 79, 84}, sigh[] = {67, 64, 60};
		const bool won = exportState == Export::Finished;
		if (exportTime % 7 == 1 && exportTime / 7 < (won ? 7 : 3)) if (const int p = (won ? fanfare : sigh)[exportTime / 7]) chirp(p);
		return;
	}
	if (exportExt[0] == 'm') {
		exportUp = float(exportTime) / MIDI_FRAMES;
		if (exportTime % 4 == 0) { // the holes sing as they are punched
			int at;
			if (const Pattern* p = songStep(exportTime / 2, at))
				for (int t = 0; t < subject().synths; t++)
					for (int i = 0; i < p->synth[t].count; i++)
						if (const Note& n = p->synth[t].notes[i]; n.start == at || n.start == at + 1) { chirp(n.pitch); t = SYNTHS; break; }
		}
		if (exportTime >= MIDI_FRAMES) { exportUp = 1; writeMidi(); }
		return;
	}
	static int16_t mix[16][BLOCK * 2];
	const auto began = std::chrono::steady_clock::now();
	while (!exportFull) { // as much as fits between two frames
		int n = 0;
		while (n < 16 && wav.render(mix[n])) {
			int peak = 0;
			for (int i = 0; i < BLOCK * 2; i += 7) peak = abs(int(mix[n][i])) > peak ? abs(int(mix[n][i])) : peak;
			uint8_t& hill = exportWave[int(wav.progress() * (HILLS - 1))];
			if (peak >> 7 > hill) hill = peak >> 7 > 255 ? 255 : peak >> 7;
			n++;
		}
		if (fwrite(mix, WavExport::BLOCK_BYTES, n, exportFile) != size_t(n)) { endExport(false); return; }
		exportFull = n < 16;
		if (std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(9)) break;
	}
	const float real = exportFull ? 1 : wav.progress();
	exportUp += real - exportUp > SLOWEST ? SLOWEST : real - exportUp;
	if (!exportFull || exportUp < 0.999f) return;
	exportUp = 1;
	uint8_t head[WavExport::HEADER];
	WavExport::header(wav.blocks(), head);
	endExport(fseek(exportFile, 0, SEEK_SET) == 0 && fwrite(head, sizeof head, 1, exportFile) == 1);
}
const Pattern* App::songStep(int step, int& at) { // the pattern sounding at this step of the song
	const Project& p = subject();
	for (int s = 0; s < p.slots(); s++) {
		const Pattern& q = p.patterns[p.slot(s)];
		if (step < q.steps()) { at = step; return step < 0 ? nullptr : &q; }
		step -= q.steps();
	}
	return nullptr;
}

// ---------------------------------------------------------------- top screen
void App::drawExportTop() {
	const bool running = exportState == Export::Running, done = exportState == Export::Finished, tape = exportExt[0] == 'w';
	const int t = exportTime, leap = exportHop ? int(sinf(exportHop / 18.0f * 3.1416f) * 22) : 0;
	const bool blink = ticks % 220 < 8;
	if (!running && !done) {
		scenery::sky(0);
		scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
		for (int i = 0; i < 24; i++) gfx::rect((i * 53) % 400, (i * 71 + ticks * 4) % 210, 2, 9, pal::violet);
		scenery::chip(173, 160, 3, false, true);
		scenery::wave(400, 226, ticks / 5.0f + 6, pal::mint, 12);
		scenery::banner("OH NO!", cardOk ? "THAT DIDN'T FIT ON THE SD CARD" : "I CAN'T FIND AN SD CARD");
		return;
	}
	if (tape) { // hills made of the recording itself
		const int head = int(exportUp * (HILLS - 1));
		const float here = exportWave[head] / 255.0f;
		scenery::sky(running ? here * 0.6f : 0.5f + 0.5f * sinf(t * 0.12f));
		scenery::wave(400, 196, ticks / 9.0f, fade(pal::lilac, 0.8f), 10);
		auto top = [&](int i) { return 226 - exportWave[i] * 74 / 255; };
		for (int i = 0; i < HILLS; i++) {
			const bool made = i <= head;
			int y = made ? top(i) : 226;
			if (done) y -= int(5 * sinf(ticks * 0.15f + i * 0.25f)); // the hills dance along
			gfx::rect(i * 4, y, 4, 240 - y, made ? scenery::sunset(i / float(HILLS - 1)) : pal::mint);
			gfx::rect(i * 4, y, 4, 2, made ? pal::white : pal::aqua);
		}
		const float ground = top(head);
		exportY += (ground - exportY) * (exportY == 0 ? 1 : 0.25f);
		const float x = head * 4 - 27, bx = x < 4 ? 4 : x > 342 ? 342 : x;
		if (running) {
			for (int i = 0; i < 5; i++) { // notes left behind
				const int age = (ticks + i * 9) % 45;
				if (bx - age * 2 > 0) icon(i % 2 ? S_LEAD : S_SONG, bx - age * 2, exportY - 24 - age * 0.8f, fade(pal::white, 1 - age / 45.0f), 1);
			}
			const bool step = ticks % 12 < 6;
			scenery::chip(bx, exportY - 45 - leap - (step ? 3 : 0), 3, step || leap, blink);
			scenery::banner("RECORDING!", "THESE HILLS ARE YOUR SONG. UP WE GO!");
			return;
		}
		const bool hop = t / 9 % 2;
		scenery::chip(bx, exportY - 45 - leap - (hop ? 10 : 0), 3, hop, false);
		gfx::rect(bx - 12, exportY - 62, 3, 62, pal::ink); // planted at the summit
		for (int i = 0; i < 8; i++) gfx::rect(bx - 36 + i * 3, exportY - 60 + sinf(ticks * 0.2f + i * 0.7f) * 2, 3, 16, i / 2 % 2 ? pal::white : pal::coral);
	} else { // a ribbon of the song's own notes, and Blip conducting
		scenery::sky(running ? 0.3f + 0.3f * sinf(ticks * 0.2f) : 0);
		scenery::wave(400, 206, ticks / 8.0f, pal::aqua, 18);
		auto sway = [&](float x) { return sinf(x * 0.022f + ticks * 0.06f) * 13; };
		for (int l = 0; l < 5; l++)
			for (int i = 0; i < 50; i++) gfx::rect(i * 8, 80 + l * 11 + sway(i * 8), 8, 2, fade(pal::white, 0.85f));
		const int now16 = done ? MIDI_FRAMES / 2 + t / 2 : t / 2;
		for (int s = 0; s < 34; s++) {
			int at;
			const Pattern* p = songStep(now16 - 17 + s, at);
			if (!p) continue;
			const float x = s * 12 - (t % 2) * 6 + 2, close = 1 - fabsf(x - 200) / 40; // they jump as he points at them
			for (int tr = 0; tr < subject().synths; tr++)
				for (int i = 0; i < p->synth[tr].count; i++) {
					const Note& n = p->synth[tr].notes[i];
					if (n.start != at) continue;
					const float y = 132 - (n.pitch - NOTE_MIN) * 56 / (NOTE_MAX - NOTE_MIN) + sway(x) - (close > 0 ? close * 8 : 0);
					icon(S_LEAD, x + 1, y + 1, pal::ink);
					icon(S_LEAD, x, y, TRACK_COLOR[tr + 1]);
				}
		}
		const bool beat = done ? t / 9 % 2 : ticks % 24 < 12;
		scenery::chip(173, 160 - leap - (beat ? 4 : 0), 3, beat || leap, blink);
		const float w = running ? sinf(ticks * 0.26f) * 0.7f - 0.9f : -1.57f; // the baton
		for (int k = 0; k < 9; k++) gfx::rect(226 + cosf(w) * k * 3, 180 - leap + sinf(w) * k * 3, 3, 3, k > 6 ? pal::coral : pal::ink);
		scenery::wave(400, 226, ticks / 5.0f + 6, pal::mint, 12);
		if (running) { scenery::banner("AND... ONE, TWO!", "EVERY NOTE GOES ONTO THE ROLL"); return; }
	}
	scenery::confetti(t);
	if (t < 8) gfx::rect(0, 0, 400, 240, fade(pal::white, 1 - t / 8.0f));
	scenery::banner("TA-DA!", tape ? "YOUR SONG IS ON TAPE" : "ALL THE NOTES, NEATLY ROLLED UP");
}

// ---------------------------------------------------------------- touch screen
void App::drawExport() {
	const bool running = exportState == Export::Running, done = exportState == Export::Finished, tape = exportExt[0] == 'w';
	const bool act = activate;
	activate = false;
	const char* name = subject().name;
	char b[96];
	card(6, 5, 308, 26, done ? pal::mint : running ? tape ? pal::lemon : pal::lilac : pal::peach, pal::violet);
	textC(160, 11, done ? "ALL DONE!" : running ? tape ? "RECORDING..." : "PUNCHING HOLES..." : "OH NO!", pal::ink, 2);
	const bool poke = startedIn(40, 38, 240, 114) && touchStarted();
	if ((poke || (act && running)) && exportHop < 6) { // Blip likes being poked
		static const uint8_t giggle[] = {79, 84, 81, 88, 86};
		exportHop = 18;
		chirp(giggle[ticks % 5]);
	}
	const float shake = exportHop ? sinf(exportHop * 1.4f) * exportHop * 0.25f : 0;
	if (tape) {
		const float x = 75 + shake, y = done ? 44 - fabsf(sinf(exportTime * 0.12f)) * (exportTime < 80 ? (80 - exportTime) * 0.12f : 0) : 44;
		card(x, y, 170, 100, done ? pal::lemon : exportHop ? pal::pink : pal::violet, pal::inkSoft, 6);
		blob(x + 12, y + 8, 146, 24, 3, pal::paper);
		textC(x + 85, y + 16, name, pal::ink);
		blob(x + 28, y + 40, 114, 36, 6, pal::ink);
		for (int r = 0; r < 2; r++) {
			const float cx = x + (r ? 118 : 52), cy = y + 58, turn = running ? ticks * (exportHop ? 0.3f : 0.12f) : 0.4f;
			const int wound = 9 + int((r ? exportUp : 1 - exportUp) * 6);
			blob(cx - wound, cy - wound, wound * 2, wound * 2, 5, pal::inkSoft);
			blob(cx - 7, cy - 7, 14, 14, 4, pal::paper);
			for (int k = 0; k < 3; k++) gfx::rect(cx + cosf(turn + k * 2.094f) * 5 - 1, cy + sinf(turn + k * 2.094f) * 5 - 1, 3, 3, pal::ink);
		}
		gfx::rect(x + 45, y + 88, 80, 8, pal::ink);
		gfx::rect(x + 47, y + 90, 76, 6, pal::lilac);
		if (running) for (int side = 0; side < 2; side++) // loudness, dancing on both sides
			for (int i = 0; i < 8; i++) {
				const int lit = exportWave[int(exportUp * (HILLS - 1))] / 30 + int(ticks * (side + 3) / 7 % 3) - 1;
				gfx::rect(side ? 262 : 36, 134 - i * 12, 22, 8, i < lit ? i > 5 ? pal::coral : i > 3 ? pal::lemon : pal::mint : pal::lilac);
			}
	} else {
		// a paper roll with the song's real notes, coming out of the machine
		const int lines = 21, head = done ? MIDI_FRAMES / 2 : exportTime / 2;
		const float x = 40 + shake;
		const int shown = head < lines ? head : lines;
		gfx::rect(x + 7, 62, 226, shown * 4 + 2, pal::ink);
		gfx::rect(x + 9, 62, 222, shown * 4, pal::paper);
		for (int i = 0; i < shown; i++) {
			const int y = 62 + i * 4;
			if ((head - i) % 2 == 0) { gfx::rect(x + 11, y + 1, 2, 2, pal::lilac); gfx::rect(x + 227, y + 1, 2, 2, pal::lilac); }
			int at;
			const Pattern* p = songStep(head - 1 - i, at);
			if (!p) continue;
			for (int tr = 0; tr < subject().synths; tr++)
				for (int k = 0; k < p->synth[tr].count; k++) {
					const Note& n = p->synth[tr].notes[k];
					if (at >= n.start && at < n.start + n.len) gfx::rect(x + 18 + (n.pitch - NOTE_MIN) * 3.4f, y, 3, 4, i < 2 ? pal::white : TRACK_COLOR[tr + 1]);
				}
		}
		const int thump = running && ticks % 8 < 4;
		card(x, 40 + thump, 240, 24, exportHop ? pal::pink : pal::violet, pal::inkSoft, 5);
		textC(x + 120, 49 + thump, name, pal::white);
		for (int i = 0; i < 3; i++) gfx::rect(x + 10 + i * 8, 50 + thump, 5, 5, int(ticks / 8 % 3) == i && running ? pal::lemon : pal::ink);
		const float turn = running ? ticks * 0.2f : 0; // the crank
		for (int k = 0; k < 6; k++) gfx::rect(x + 252 + cosf(turn) * k * 2.4f, 51 + sinf(turn) * k * 2.4f, 4, 4, k == 5 ? pal::coral : pal::ink);
	}
	if (running) {
		gfx::rect(30, 160, 260, 12, pal::ink);
		gfx::rect(31, 161, 258, 10, pal::mist);
		if (exportUp > 0) gfx::rectH(31, 161, exportUp * 258, 10, pal::pink, pal::lemon);
		scenery::chip(31 + exportUp * 242, 146 - (ticks % 12 < 6 ? 2 : 0), 1, ticks % 12 < 6, false);
		snprintf(b, sizeof b, "%d%%", int(exportUp * 100));
		textC(160, 178, b, pal::ink);
		textC(160, 192, tape ? "PSST: TAP THE TAPE!" : "PSST: TAP THE MACHINE!", pal::grey);
	} else if (done) {
		textC(160, 158, "SAVED ON YOUR SD CARD:", pal::inkSoft);
		textC(160, 173, "/3DS/CHIPWAVE/EXPORTS/", pal::ink);
		snprintf(b, sizeof b, "%s.%s", name, tape ? "WAV" : "MID");
		textC(160, 187, b, pal::coral);
	} else textC(160, 170, cardOk ? "IS THERE ROOM LEFT ON THE SD CARD?" : "NO SD CARD FOUND.", pal::inkSoft);
	if (button(110, 208, 100, 25, running ? pal::paper : pal::mint, running ? "CANCEL" : "DONE", running ? -1 : S_CHECK) || (act && !running)) closePage();
}

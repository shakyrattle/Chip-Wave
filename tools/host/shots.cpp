// Runs the real UI on a desktop with a software renderer and scripted input,
// and writes PNG screenshots. Also exercises save/load end to end.
#include "../../source/platform/audio.h"
#define private public // the undo tests compare whole projects
#include "../../source/ui/app.h"
#undef private
#include "../../source/ui/scenery.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <memory>
#include <string>
#include <vector>
#include <zlib.h>

// ---- software gfx backend
static uint32_t atlas[ATLAS_W * ATLAS_H];
static std::vector<uint32_t> fb[2] = {std::vector<uint32_t>(400 * 240), std::vector<uint32_t>(320 * 240)};
static int cw = 400, cs = 0; static float ox, oy; static int draws, maxDraws; static bool paint = true;
static void put(int x, int y, Color c) {
	if (x < 0 || y < 0 || x >= cw || y >= 240) return;
	uint32_t& d = fb[cs][y * cw + x]; unsigned a = c >> 24; if (!a) return;
	uint32_t r = 0xFF000000; for (int s = 0; s < 24; s += 8) r |= (((c >> s & 255) * a + (d >> s & 255) * (255 - a)) / 255) << s; d = r;
}
static Color lerp(Color a, Color b, float t) { Color r = 0; for (int s = 0; s < 32; s += 8) r |= Color(int(a >> s & 255) + (int(b >> s & 255) - int(a >> s & 255)) * t) << s; return r; }
namespace gfx {
bool init() { artBuild(atlas); return true; }
void shutdown() {}
void begin() { draws = 0; }
void end() { if (draws > maxDraws) maxDraws = draws; }
void target(Screen s, Color c) { cs = s; cw = s == Top ? 400 : 320; ox = oy = 0; if (paint) for (auto& p : fb[s]) p = c; }
void offset(float x, float y) { ox = int(x); oy = int(y); }
static void box(float x, float y, float w, float h, Color a, Color b, bool v) {
	draws++; if (!paint) return;
	int x0 = int(x + ox + .5f), y0 = int(y + oy + .5f), W = int(w + .5f), H = int(h + .5f);
	for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) put(x0 + i, y0 + j, a == b ? a : lerp(a, b, v ? (j + .5f) / H : (i + .5f) / W));
}
void rect(float x, float y, float w, float h, Color c) { box(x, y, w, h, c, c, true); }
void rectV(float x, float y, float w, float h, Color a, Color b) { box(x, y, w, h, a, b, true); }
void rectH(float x, float y, float w, float h, Color a, Color b) { box(x, y, w, h, a, b, false); }
static void blit(AtlasRect r, float x, float y, float s, bool tint, Color a, Color b) {
	draws++; if (!paint) return;
	for (int j = 0; j < r.h * s; j++) for (int i = 0; i < r.w * s; i++) {
		uint32_t p = atlas[(r.y + int(j / s)) * ATLAS_W + r.x + int(i / s)];
		if (p >> 24) put(int(x + ox + .5f) + i, int(y + oy + .5f) + j, tint ? lerp(a, b, j / (r.h * s)) : p);
	}
}
void image(AtlasRect r, float x, float y, float s, Color a, Color b) { blit(r, x, y, s, true, a, b); }
void image(AtlasRect r, float x, float y, float s) { blit(r, x, y, s, false, 0, 0); }
}
// ---- synchronous audio backend
static Engine* engine; static BlockInfo heard; static bool audioOk = true; static double owed;
namespace audio {
bool init() { return true; } void shutdown() {} bool ok() { return audioOk; }
void publishHead(const ProjectHead& h) { engine->setHead(h); }
void publishPattern(int i, const Pattern& p) { engine->setPattern(i, p); }
void publishAll(const Project& p) { engine->setHead(p); for (int i = 0; i < MAX_PATTERNS; i++) engine->setPattern(i, p.patterns[i]); }
void send(Command c) { if (audioOk) engine->command(c); }
void poll(BlockInfo& o) { o = heard; } void quick(bool) {}
}
// ---- a friend's console, played by a second Transfer over a slightly lossy link
static Project friendSong; static Transfer friendly; static std::vector<std::vector<uint8_t>> toFriend, fromFriend; static bool radio = true, vanish = false; static int linkAge = 0, readyFor = 0;
namespace wireless {
static State st = State::Off; static bool hosting = false;
struct Air final : Pipe { std::vector<std::vector<uint8_t>> &o, &i; Air(std::vector<std::vector<uint8_t>>& a, std::vector<std::vector<uint8_t>>& b) : o(a), i(b) {}
	bool send(const void* d, int n) override { if (rand() % 10) o.emplace_back((const uint8_t*)d, (const uint8_t*)d + n); return true; }
	int receive(void* d, int max) override { if (i.empty()) return 0; auto v = i.front(); i.erase(i.begin()); if (int(v.size()) > max) return 0; memcpy(d, v.data(), v.size()); return v.size(); } };
static void begin(bool h) { hosting = h; linkAge = readyFor = 0; toFriend.clear(); fromFriend.clear(); st = radio ? h ? State::Waiting : State::Searching : State::Unavailable; }
void host(const Host&) { begin(true); friendly.ask("DUO"); }
void search() { begin(false); friendly.offer(friendSong, "DUO"); }
int found(Host (&o)[HOSTS]) { if (hosting || linkAge < 90 || st != State::Searching) return 0; strcpy(o[0].name, "DUO"); strcpy(o[0].song, friendSong.name); return 1; }
void join(int) { st = State::Joining; linkAge = 0; }
State state() { return st; }
Pipe& pipe() { static Air a(toFriend, fromFriend); return a; }
void close() { st = State::Off; friendly.reset(); }
void shutdown() { close(); }
static void step() {
	linkAge++; if ((st == State::Waiting && linkAge > 120) || (st == State::Joining && linkAge > 30)) { st = State::Connected; linkAge = 0; }
	if (st != State::Connected) return;
	if (vanish && linkAge > 150) { st = State::Lost; return; }
	static Air a(fromFriend, toFriend); friendly.tick(a); if (!hosting && friendly.stage() == Transfer::Stage::Ready && ++readyFor == 100) friendly.launch();
}
}
// ---- GitHub, played by a few variables
#include "../../source/platform/updater.h"
static const char* newest = "0.9"; static const char* trouble = ""; static float breakAt = 2; static int looks = 0, installs = 0;
namespace updater {
static Status st; static int age = 0;
void init(int, char* const*) {} void look() { looks++; st = {}; st.state = State::Looking; age = 0; } void install() { if (st.state == State::Found) { installs++; st.state = State::Getting; age = 0; } }
void cancel() { if (st.state != State::Done) st.state = State::Idle; } Status status() { return st; } void shutdown() { cancel(); } void prepareRestart() {}
static void step() {
	age++;
	if (st.state == State::Looking && age > 40) {
		if (*trouble) { st.state = State::Failed; st.problem = trouble; return; }
		std::string text = std::string(update::HEADER) + "\nversion = " + newest + "\nnote = Chip Wave now updates itself\nnote = Blip learned to fly a rocket\nnote = The longest note there can be, right here!!!\nnote = Lots of small fixes\ncia = 834560 1\n";
		st.offer = {}; assert(update::parse(text.c_str(), st.offer)); st.size = st.offer.size[update::AppCia]; st.state = update::compare(newest, CHIPWAVE_VERSION) > 0 ? State::Found : State::UpToDate;
	}
	if (st.state == State::Getting) { st.progress = std::min(1.0f, age / 300.0f); if (st.progress > breakAt) { st.state = State::Failed; st.problem = "THE CONNECTION WAS LOST."; } else if (age > 330) st.state = State::Done; }
}
}
// ---- PNG
static void png(const char* path, const uint32_t* px, int w, int h) {
	std::vector<uint8_t> raw; for (int y = 0; y < h; y++) { raw.push_back(0); for (int x = 0; x < w; x++) { uint32_t p = px[y * w + x]; for (int s = 0; s < 32; s += 8) raw.push_back(p >> s); } }
	uLongf n = compressBound(raw.size()); std::vector<uint8_t> z(n); compress(z.data(), &n, raw.data(), raw.size());
	FILE* f = fopen(path, "wb"); fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
	auto be = [&](uint32_t v, uint8_t* o) { for (int i = 0; i < 4; i++) o[i] = v >> (24 - 8 * i); };
	auto chunk = [&](const char* t, const uint8_t* d, uint32_t len) { uint8_t b[4]; be(len, b); fwrite(b, 1, 4, f); fwrite(t, 1, 4, f); if (len) fwrite(d, 1, len, f);
		uint32_t c = crc32(crc32(0, (const Bytef*)t, 4), d ? d : (const Bytef*)"", len); be(c, b); fwrite(b, 1, 4, f); };
	uint8_t ih[13] = {}; be(w, ih); be(h, ih + 4); ih[8] = 8; ih[9] = 6; chunk("IHDR", ih, 13); chunk("IDAT", z.data(), n); chunk("IEND", nullptr, 0); fclose(f);
}
static std::string out;
static App* app; static const char* nextName = "MY TUNE"; static bool alive = true;
static void frame(Input in = {}) {
	owed += SAMPLE_RATE / 60.0; int16_t b[BLOCK * 2];
	while (owed >= BLOCK) { owed -= BLOCK; if (audioOk) engine->render(b, heard); }
	wireless::step(); updater::step(); app->update(in); gfx::begin(); gfx::target(gfx::Top, pal::mist); app->drawTop(); gfx::target(gfx::Bottom, pal::mist); app->drawBottom(); gfx::end();
	alive = app->afterFrame();
}
static void wait(int n) { while (n--) frame(); }
static void press(uint32_t k, int settle = 14) { Input i; i.down = i.repeat = i.held = k; frame(i); wait(settle); }
static void tap(int x, int y, int settle = 14) { Input i; i.touching = true; i.tx = x; i.ty = y; frame(i); frame(i); wait(settle); }
static void drag(int x0, int y0, int x1, int y1) { Input i; i.touching = true; for (int k = 0; k <= 8; k++) { i.tx = x0 + (x1 - x0) * k / 8; i.ty = y0 + (y1 - y0) * k / 8; frame(i); } }
static void carry(int x0, int y0, int x1, int y1, bool drop = true) { Input i; i.touching = true; i.tx = x0; i.ty = y0; for (int k = 0; k < 22; k++) frame(i); for (int k = 1; k <= 10; k++) { i.tx = x0 + (x1 - x0) * k / 10; i.ty = y0 + (y1 - y0) * k / 10; frame(i); } if (drop) wait(8); }
static void hold(uint32_t a, uint32_t tapKey) { Input i; i.down = i.held = a; frame(i); i.down = i.repeat = tapKey; i.held = a | tapKey; frame(i); frame(i); i.down = i.repeat = 0; i.held = a; frame(i); wait(3); }
static std::unique_ptr<Project> saved(const char* name) { auto p = std::make_unique<Project>(); if (storage::load(name, *p, false) != FileResult::Ok) p->patternCount = 0; return p; }
static void shot(const char* name) { // both screens stacked at 2x
	std::vector<uint32_t> c(800 * 968, 0xFF282028);
	for (int s = 0; s < 2; s++) { int w = s ? 320 : 400, dx = s ? 80 : 0, dy = s ? 488 : 0; for (int y = 0; y < 480; y++) for (int x = 0; x < w * 2; x++) c[(y + dy) * 800 + x + dx] = fb[s][y / 2 * w + x / 2]; }
	png((out + "/" + name + ".png").c_str(), c.data(), 800, 968);
}
static bool crashed = false; // the next start finds the backup that was left
static void boot() { if (!crashed) storage::backupDrop(); updater::st = {}; delete app; delete engine; engine = new Engine; app = new App; app->askName = [](char* n, int size, const char*, bool) { snprintf(n, size, "%s", nextName); return true; }; app->start(); }
static bool have(const char* f) { struct stat st; return !stat((std::string(CHIPWAVE_ROOT "/ChipWave/") + f).c_str(), &st); }
static void tile(int k, int settle = 30) { tap(44 + k % 4 * 70, 84 + k / 4 * 46, settle); } // on the shelf
static void openDemo(int k) { tap(264, 46); tile(k); tap(160, 145, 60); }
static int cx(int s) { return 60 + s * 16 + s / 4 * 2; } // middle of a drum step
#define CHECK(c) do { bool k = (c); printf("%s  %s\n", k ? "ok  " : "FAIL", #c); bad += !k; } while (0)

// Random buttons and touches. Usage: shots --monkey <seed> <frames>, one working directory per run.
static int monkey(int seed, int frames) {
	paint = false; crashed = true; srand(seed); projectDemo(friendSong, 4); if (seed > 2) newest = "0.99"; if (seed == 4) breakAt = 0.6f; radio = seed % 4; vanish = seed == 2; boot();
	for (int i = 0; i < frames; i++) {
		Input in; in.down = in.repeat = (rand() % 6) ? 0 : 1u << (rand() % 32);
		if (rand() % 3) { in.touching = true; in.tx = rand() % 320; in.ty = rand() % 240; }
		if (i / 200 % 3 == 0) in.cx = (rand() % 201 - 100) / 100.0f;
		frame(in); if (!alive) boot();
	}
	printf("seed %d: %d frames, max draws %d\n", seed, frames, maxDraws);
	return maxDraws >= 4000;
}

// The HOME Menu banner (256x128, transparent) and its jingle, at most 3 seconds.
static int banner(const char* picture, const char* sound) {
	gfx::target(gfx::Top, 0);
	for (int i = -46; i < 30; i += 2) { // the title screen's sun
		int half = 0; while ((half + 2) * (half + 2) + i * i <= 46 * 46) half += 2;
		int cut = i > 6 ? (i - 6) / 8 + 1 : 0; if (i & 2 && cut > 1 && i > 14) continue;
		gfx::rect(128 - half, 50 + i, half * 2, 2, scenery::mix(pal::lemon, pal::pink, (i + 46) / 76.0f));
	}
	scenery::chip(92, 8, 4, true, false);
	auto note = [](Spr sprite, int x, int y, int k, Color c) { gfx::image(artSprite(sprite), x + 1, y + 2, k, pal::ink, pal::ink); gfx::image(artSprite(sprite), x, y, k, c, c); };
	note(S_LEAD, 38, 34, 2, pal::coral); note(S_LEAD, 196, 30, 2, pal::aqua); note(S_LEAD, 64, 10, 1, pal::violet); note(S_LEAD, 182, 8, 1, pal::mint);
	scenery::logo(128 - 104 + 2, 84, 4);
	std::vector<uint32_t> px(256 * 128); for (int y = 0; y < 128; y++) for (int x = 0; x < 256; x++) px[y * 256 + x] = fb[0][y * 400 + x];
	png(picture, px.data(), 256, 128);

	auto p = std::make_unique<Project>(); projectNew(*p, "JINGLE"); p->bpm = 140; p->swing = 0;
	p->synth[0] = PRESET[3].sound; p->synth[1] = PRESET[9].sound; p->synth[2] = PRESET[2].sound;
	Pattern& g = p->patterns[0]; g.clear(1);
	const int run[] = {72, 76, 79, 83, 86}; for (int i = 0; i < 5; i++) g.synth[0].add({uint8_t(i), uint8_t(run[i]), 2, 3});
	for (int n : {72, 76, 79, 83}) g.synth[1].add({6, uint8_t(n), 10, 2});
	g.synth[0].add({6, 88, 4, 3}); g.synth[2].add({0, 48, 3, 2}); g.synth[2].add({6, 48, 8, 3});
	g.drums[KICK][0] = 2; g.drums[KICK][6] = 3; g.drums[CLAP][6] = 1;
	WavExport w; w.begin(*p); std::vector<int16_t> a; int16_t b[BLOCK * 2]; while (w.render(b)) a.insert(a.end(), b, b + BLOCK * 2);
	const int rate = 32000, n = rate * 28 / 10; int peak = 0; FILE* f = fopen(sound, "wb"); if (!f) return 1;
	uint8_t h[WavExport::HEADER]; WavExport::header(0, h); auto put = [&](int at, uint32_t v) { memcpy(h + at, &v, 4); }; put(4, n * 4 + 36); put(24, rate); put(28, rate * 4); put(40, n * 4); fwrite(h, 1, sizeof h, f);
	for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
		double at = double(i) * SAMPLE_RATE / rate; size_t k = size_t(at); double t = at - k; auto s = [&](size_t q) { return q * 2 + c < a.size() ? a[q * 2 + c] : 0; };
		double v = (s(k) * (1 - t) + s(k + 1) * t) * std::min(1.0, (n - i) / (0.5 * rate)); int16_t o = int16_t(v); peak = std::max(peak, abs(o)); fwrite(&o, 2, 1, f);
	}
	fclose(f); printf("jingle: %.1f s, peak %d\n", n / double(rate), peak); return 0;
}

int main(int argc, char** argv) {
	gfx::init();
	if (argc == 4 && !strcmp(argv[1], "--banner")) return banner(argv[2], argv[3]);
	if (argc == 4 && !strcmp(argv[1], "--monkey")) return monkey(atoi(argv[2]), atoi(argv[3]));
	int bad = 0; const bool second = argc > 2 && !strcmp(argv[2], "--part2"), third = argc > 2 && !strcmp(argv[2], "--part3"), fourth = argc > 2 && !strcmp(argv[2], "--part4"), fifth = argc > 2 && !strcmp(argv[2], "--player"), sixth = argc > 2 && !strcmp(argv[2], "--lesson"), seventh = argc > 2 && !strcmp(argv[2], "--projects"), eighth = argc > 2 && !strcmp(argv[2], "--songcraft"), tenth = argc > 2 && !strcmp(argv[2], "--help"), eleventh = argc > 2 && !strcmp(argv[2], "--select"), ninth = argc > 2 && !strcmp(argv[2], "--moves"); out = argc > 1 ? argv[1] : ".";
	if (argc > 2 && !second && !third && !fourth && !fifth && !sixth && !seventh && !eighth && !ninth && !tenth && !eleventh) { // icon.png, 48x48, drawn with the app's own art
		std::vector<uint32_t> ic(48 * 48); gfx::target(gfx::Top, 0);
		gfx::rectV(0, 0, 48, 24, pal::lilac, pal::pink); gfx::rectV(0, 24, 48, 24, pal::pink, pal::lemon);
		for (int i = 0; i < 12; i++) { int k = i & 7; gfx::rect(i * 4, 41 - (k < 4 ? k : 7 - k) * 2, 4, 12, pal::aqua); }
		gfx::image(artSprite(S_CHIP_A), 6, 5, 2);
		for (int y = 0; y < 48; y++) for (int x = 0; x < 48; x++) ic[y * 48 + x] = fb[0][y * 400 + x];
		png(argv[2], ic.data(), 48, 48); return 0;
	}
	bool even = true;
	for (int s = 0; s < S_COUNT; s++) { size_t first = strcspn(artSource(s), "|"); for (const char* p = artSource(s); *p;) { size_t n = strcspn(p, "|"); if (n != first) { even = false; printf("sprite %d has an uneven row: %.*s\n", s, int(n), p); } p += n + (p[n] == '|'); } }
	CHECK(even);
	if (!second && !third && !fourth && !fifth && !sixth && !seventh && !eighth && !ninth && !tenth && !eleventh) {
	boot(); wait(30); shot("01-developer"); wait(75); shot("02-logo"); wait(80); shot("00a-welcome"); nextName = "  Neon Fox"; tap(160, 98, 30); shot("00b-named"); tap(240, 192, 5); shot("00c-hello"); nextName = "MY TUNE"; wait(120); shot("03-title");
	{ char t[96] = ""; storage::readSettings(t, sizeof t); CHECK(strstr(t, "\nartist NEON FOX\n")); }
	// --- new project, drums
	tap(80, 40, 40); shot("04-new-project");
	drag(cx(0), 63, cx(15), 63); wait(3); tap(cx(4), 75); tap(cx(12), 75); tap(cx(4), 111); tap(300, 40, 5); // paint kicks, two snares, a hat, then + BAR area
	wait(120); shot("05-drums");
	tap(290, 207); wait(120); shot("06-two-bars"); tap(303, 207); wait(5); shot("06b-bar-removed"); wait(110); tap(290, 207); wait(120);
	// --- piano roll
	press(key::R); shot("07-empty-roll");
	tap(37, 130); drag(127, 130, 200, 130); shot("08-stretching"); wait(5);
	tap(46, 207); tap(217, 160); wait(110); shot("09-chord"); // MAJOR, then one tap
	drag(217, 160, 217, 110); wait(5); shot("10-moved");
	tap(300, 16, 5); press(key::B, 20); wait(120); // open and close menu
	hold(key::A, key::Right); shot("11-key-shaping"); wait(4);
	press(key::R); press(key::ZR); shot("12-sound-synth"); press(key::L); press(key::L); shot("13-sound-drums");
	press(key::ZR); shot("14-mixer"); press(key::ZR); wait(100); shot("15-song-auto");
	tap(60, 69); tap(60, 69, 5); shot("16-song-arranged");
	press(key::Start); CHECK(heard.state == Play::Playing); CHECK(heard.pattern == 0); wait(40); press(key::B);
	press(key::ZR); tap(216, 16); wait(120); shot("17-pattern-2"); tap(192, 16); shot("18-patterns"); tap(120, 180); wait(5); shot("19-pattern-copied"); wait(110);
	tap(277, 180); shot("20-delete"); press(key::Right); press(key::A); press(key::B);
	press(key::Select); tap(80, 90); shot("20b-menu"); tap(80, 122); shot("21-saved"); CHECK(have("MY TUNE.cwp")); CHECK(!have("MY TUNE.tmp"));
	{ auto p = saved("MY TUNE"); CHECK(!strcmp(p->artist, "NEON FOX")); CHECK(p->patternCount == 2); CHECK(p->patterns[0].bars == 2); { int kicks = 0; for (int i = 0; i < 16; i++) kicks += p->patterns[0].drums[KICK][i] != 0; CHECK(kicks == 16); } CHECK(p->patterns[0].drums[SNARE][4]); CHECK(p->patterns[0].synth[0].count >= 5); }
	tap(240, 156); shot("22-help"); CHECK(app->focus == 7 || app->focus >= 0); tap(160, 55); shot("23-help-drums"); CHECK(app->helpTopic == 1); tap(150, 131); shot("24-help-rolls"); CHECK(app->helpEntry == 3); tap(40, 220); shot("25-help-read"); CHECK(app->helpTopic == -1); press(key::B);
	// --- undo
	press(key::B); press(key::A); press(key::Select); tap(240, 176); shot("26-leave-unsaved"); press(key::A); press(key::B); tap(242, 16); press(key::Select); tap(240, 176);
	press(key::Right); press(key::A, 40); shot("27-title-continue");
	// --- player
	tap(160, 158, 30); shot("28-player"); tap(100, 78, 90); wait(300); shot("29-player-playing"); CHECK(heard.state == Play::Playing); CHECK(heard.song);
	tap(250, 187, 30); shot("30-player-seek"); CHECK(heard.slot > 3);
	tap(100, 52); wait(60); shot("31-player-own-song"); for (int i = 0; i < 1500 && heard.finished == 0; i++) frame(); CHECK(heard.finished); wait(80); CHECK(heard.state == Play::Playing); // moved on by itself
	{ tap(100, 52); wait(60); tap(284, 218); int fin = heard.finished, slot0 = 0, stopped = 0; for (int i = 0; i < 2400; i++) { frame(); stopped += heard.state != Play::Playing; slot0 += heard.slot == 0 && heard.step == 0; } shot("31b-repeat-one"); CHECK(!stopped); CHECK(heard.finished == fin); CHECK(slot0 > 8); tap(284, 218); }
	press(key::B, 40);
	// --- settings
	tap(50, 200, 30); nextName = ""; tap(240, 54); { char t[96] = ""; storage::readSettings(t, sizeof t); CHECK(strstr(t, "\nartist \n")); } nextName = "NEON FOX"; tap(240, 54); nextName = "MY TUNE"; wait(20); shot("32-settings"); for (int i = 0; i < 4; i++) tap(262, 80); wait(5); shot("33-night"); tap(160, 220, 40); CHECK(have("settings.txt"));
	tap(160, 114, 60); shot("34-continued"); boot(); wait(190); shot("35-relaunch-night");
	// --- old, damaged and long-named files
	{ std::string cp = "cp '" + std::string(FIXTURES) + "/version1.cwp' " CHIPWAVE_ROOT "/ChipWave/OLD.cwp"; CHECK(!system(cp.c_str())); }
	{ FILE* f = fopen(CHIPWAVE_ROOT "/ChipWave/BROKEN.cwp", "wb"); fwrite("CWPJ\2\0junk", 1, 10, f); fclose(f); f = fopen((CHIPWAVE_ROOT "/ChipWave/" + std::string(200, 'L') + ".cwp").c_str(), "wb"); fclose(f); }
	tap(240, 40, 30); shot("36-load-list"); tile(0); shot("37-broken"); wait(120); tile(2); tap(160, 145, 60); shot("38-version1"); wait(120);
	{ std::string d = "rm -rf '" CHIPWAVE_ROOT "' && touch '" CHIPWAVE_ROOT "'"; CHECK(!system(d.c_str())); } // no card at all
	boot(); wait(190); shot("39-no-card-title"); tap(80, 40, 40); press(key::A); press(key::Select); tap(80, 122); shot("40-no-card"); press(key::B); press(key::Start); CHECK(heard.state == Play::Playing); press(key::B);
	audioOk = false; wait(120); shot("41-no-sound"); audioOk = true;
	// --- a finished song in the studio
	boot(); wait(190); tap(160, 114, 60); wait(110); press(key::X); press(key::X); press(key::R); press(key::Start); wait(170); shot("42-demo-lead"); press(key::R); wait(200); shot("43-demo-chords"); press(key::L); press(key::L); wait(200); shot("44-demo-drums");
	tap(280, 229); wait(100); shot("45-demo-song");
	} else if (second) {
	// --- instruments, key, timing
	boot(); wait(190); shot("49-asked"); press(key::B, 40); shot("49b-skipped"); boot(); wait(190); tap(80, 40, 150);
	press(key::R); tap(86, 207); shot("50-key"); tap(47, 56); wait(3); tap(260, 86); shot("51-d-minor"); CHECK(heard.state == Play::Stopped);
	press(key::B, 30); shot("52-roll-in-key"); tap(46, 207); tap(60, 120); tap(200, 100); wait(20); shot("53-diatonic-chords"); tap(86, 207); tap(270, 184); press(key::B, 30); shot("54-roll-all");
	tap(235, 40); shot("55-add-instrument"); tap(196, 98); wait(120); shot("56-five-tracks");
	press(key::ZR); shot("57-sound"); tap(74, 67); shot("58-change"); tap(122, 136); tap(90, 220); shot("59-changed");
	for (int i = 0; i < 4; i++) { tap(74, 67); press(key::B); tap(300, 40, 20); tap(48 + i * 74, 174, 30); } wait(120); shot("60-nine-tracks"); press(key::ZR); wait(30); shot("61-mixer-nine");
	tap(125, 167); tap(159, 132); tap(184, 184); tap(68, 64); press(key::Left); press(key::Up); press(key::Up); wait(60);
	tap(227, 100, 5); tap(227, 100); tap(261, 150); tap(295, 95); tap(295, 95, 40); tap(295, 150, 5); tap(295, 150); shot("62-mixer-moved"); press(key::ZL); press(key::ZL);
	tap(130, 16); shot("63-timing"); tap(62, 107); tap(120, 146); shot("64-three-four"); tap(290, 107); shot("65-twelve-eight"); press(key::B, 30); wait(110); press(key::L, 5); shot("66-roll-12-8");
	for (int i = 0; i < 9; i++) press(key::R, 3); for (int i = 0; i < 9; i++) press(key::L, 3); 
	press(key::Select); nextName = "WALTZ"; tap(80, 90); tap(80, 122); wait(120); { auto p = saved("WALTZ"); CHECK(p->synths == 8); CHECK(p->mix[3].volume == 0); CHECK(p->mix[4].volume == 5); CHECK(p->mix[5].mute); CHECK(p->mix[1].pan == 10); CHECK(p->mix[0].volume == 10); CHECK(p->mix[6].volume == 8); CHECK(p->mix[7].volume == 2); CHECK(p->mix[8].volume == 8); CHECK(p->barSteps() == 24); CHECK(p->root == 2 || p->root == 1); CHECK(p->scale == 2); CHECK(p->swing > 0); int out = 0, n = 0; for (int i = 0; i < p->patterns[0].synth[0].count; i++) { n++; out += !p->inScale(p->patterns[0].synth[0].notes[i].pitch); } CHECK(n == 6); CHECK(!out); }
	// --- removing a track, deleting a project
	press(key::B); press(key::R); press(key::ZR); tap(74, 67); tap(215, 220); shot("67-remove-track"); press(key::Right); press(key::A, 120); shot("68-seven");
	press(key::Select); tap(240, 122, 40); tile(0); tap(160, 145); shot("69-ask"); press(key::Right); press(key::A, 60); shot("70-load");
	press(key::Select); nextName = "KEEPER"; tap(80, 90); tap(80, 122); wait(120); tap(240, 122, 30); tap(264, 46); tile(2); shot("72-demo-safe"); press(key::B, 20); tap(56, 46); CHECK(have("WALTZ.cwp")); CHECK(have("KEEPER.cwp"));
	press(key::Down); press(key::Up);
	tile(1); tap(254, 181); shot("73-delete-ask"); press(key::A); CHECK(have("WALTZ.cwp")); tap(254, 181); press(key::Right); press(key::A, 20); shot("74-deleted"); CHECK(!have("WALTZ.cwp")); CHECK(have("KEEPER.cwp"));
	// --- the waltz demo
	boot(); wait(190); tap(240, 40, 40); tap(264, 46); tap(301, 194); tile(10); tap(160, 145, 60); wait(110); shot("75-waltz-drums"); press(key::X); press(key::R); press(key::Start); wait(130); shot("76-waltz-flute"); press(key::ZR); shot("76a-dorian-piano"); press(key::ZL); press(key::ZR); press(key::ZR); wait(40); shot("76b-waltz-mixer"); press(key::B);
	tap(192, 16); for (int i = 0; i < 40; i++) tap(120, 180, 2); tap(147, 219); wait(120); shot("77-many-patterns"); for (int i = 0; i < 3; i++) tap(297, 60); wait(30); shot("78-scrolled-up");
	// --- generators
	boot(); wait(190); tap(80, 40, 40); wait(120); tap(140, 207, 30); shot("80-beat-generator"); tap(270, 52); tap(103, 118); tap(119, 220); shot("81-trap"); tap(199, 220); wait(60); CHECK(heard.state == Play::Playing); shot("82-listening"); tap(278, 220, 10); CHECK(heard.state == Play::Playing); wait(110); shot("83-beat-kept"); press(key::B);
	tap(140, 207, 30); tap(196, 52); tap(136, 118); tap(40, 220, 30); // changed, then cancelled
	press(key::R); tap(156, 207, 30); shot("84-chord-generator"); tap(199, 104); tap(156, 144); tap(156, 166); tap(65, 187); shot("84b-one-bar"); tap(97, 187); tap(293, 166); shot("85-dreamy-arp"); tap(50, 55, 4); { int loud = 0; for (int16_t v : heard.scope) loud += v != 0; CHECK(loud); } shot("86-chord-heard"); wait(40);
	tap(67, 81); tap(141, 81); tap(104, 81); tap(119, 220); shot("86b-locked"); tap(262, 17, 20); shot("86c-key"); tap(12 + 9 * 25 + 11, 56); tap(160, 85 + 24 * 0); press(key::B, 20); shot("86d-new-key"); tap(199, 220); wait(50); shot("87-chords-playing"); tap(278, 220, 10); press(key::B); wait(110); shot("88-chords-kept");
	press(key::R); press(key::R); tap(156, 207, 30); shot("89-bass-generator"); tap(199, 144); tap(129, 187); tap(278, 220, 30);
	press(key::R); press(key::L); press(key::L); press(key::L); // back to the drums
	press(key::Select); nextName = "MADE"; tap(80, 90); tap(80, 122); wait(120); { auto p = saved("MADE"); const Pattern& q = p->patterns[0]; CHECK(q.bars == 3); int claps = 0; for (int s = 0; s < q.steps(); s++) claps += q.drums[CLAP][s] != 0; CHECK(claps); CHECK(q.drums[SHAKER][0] == 0); CHECK(q.synth[0].count > 20); CHECK(q.synth[1].count == 0); CHECK(q.synth[2].count >= 4); CHECK(p->scale); CHECK(p->root == 9); CHECK(!p->artist[0]); }
	nextName = "DUO"; tap(240, 90, 30); shot("92-artist-menu"); tap(80, 122); wait(5); nextName = "MADE"; { auto p = saved("MADE"); CHECK(!strcmp(p->artist, "DUO")); }
	press(key::B); for (int i = 0; i < 24; i++) tap(242, 16, 3); wait(120); press(key::Select); nextName = "UNMADE"; tap(80, 90); tap(80, 122); wait(120); { auto p = saved("UNMADE"); const Pattern& q = p->patterns[0]; int n = 0; for (int d = 0; d < DRUMS; d++) for (int s = 0; s < q.steps(); s++) n += q.drums[d][s] != 0; CHECK(n == 0); CHECK(q.bars == 1); CHECK(!q.synth[0].count); CHECK(!q.synth[2].count); }
	// --- rearranging a song by hand: 1 2 3 4 5 3 4 2 1
	boot(); wait(190); tap(240, 40, 40); openDemo(0); tap(280, 229); wait(110); carry(24, 69, 96, 69, false); shot("90-carrying"); wait(8); shot("91-dropped");
	carry(276, 69, 24, 96); // last of the first row to the second row
	drag(60, 69, 200, 69); wait(8); // a quick swipe moves nothing
	press(key::Select); nextName = "MOVED"; tap(80, 90); tap(80, 122); wait(120); { auto p = saved("MOVED"); static const uint8_t want[] = {1, 2, 0, 3, 2, 4, 3, 0, 2}; CHECK(p->songLen == 9); CHECK(!memcmp(p->song, want, 9)); for (int i = 0; i < p->songLen; i++) printf("%d ", p->song[i] + 1); printf("\n"); }
	// --- octave and transpose, on the new demo
	boot(); wait(190); tap(240, 40, 40); shot("93-load"); openDemo(0); wait(110); shot("94-aquarium"); press(key::X); press(key::X); press(key::R); press(key::Start); wait(300); shot("95-aquarium-flute"); press(key::B);
	press(key::ZR); tap(75, 151); wait(5); shot("96-octave-down"); wait(110); tap(118, 151); wait(120); tap(118, 151); wait(5); shot("97-no-higher"); wait(110);
	press(key::ZL); tap(86, 207); shot("98-key-page"); tap(80, 220, 30); shot("99-transpose"); tap(234, 94); tap(234, 94); tap(234, 94); tap(80, 220); wait(60); shot("99a-up-three"); CHECK(heard.state == Play::Playing); tap(80, 220); tap(38, 94); shot("99b-down-nine"); tap(200, 132, 5); tap(200, 132, 40); tap(86, 94); tap(86, 94); press(key::B); shot("99c-key-moved"); press(key::B, 30);
	nextName = "LOWER"; press(key::Select); tap(80, 90); tap(80, 122); wait(120); { auto p = saved("LOWER"), q = std::make_unique<Project>(); projectDemo(*q, 0); CHECK(p->root == 3); CHECK(p->patterns[2].synth[0].notes[0].pitch == q->patterns[2].synth[0].notes[0].pitch - 2); CHECK(p->patterns[2].synth[1].notes[0].pitch == q->patterns[2].synth[1].notes[0].pitch - 2); }
	}
	if (third) { // --- export
	{ auto p = std::make_unique<Project>(); projectDemo(*p, 0); strcpy(p->name, "LOWER"); CHECK(storage::save(*p) == FileResult::Ok); strcpy(p->name, "KEEPER"); storage::save(*p); strcpy(p->name, "LOWER"); storage::save(*p); }
	boot(); wait(190); nextName = "NEON FOX"; tap(160, 98, 30); tap(240, 192, 150); tap(160, 114, 60); press(key::Select); shot("A00-menu"); tap(80, 156); shot("A0-share"); tap(160, 120, 2); shot("A1-recording"); for (int i = 0; i < 3000; i++) { frame(); struct stat t; if (i % 50 == 0 && !stat(CHIPWAVE_ROOT "/ChipWave/exports/LOWER.wav", &t) && t.st_size > 6900000) break; } wait(240); shot("A2-recorded");
	{ FILE* f = fopen(CHIPWAVE_ROOT "/ChipWave/exports/LOWER.wav", "rb"); CHECK(f); if (f) { uint8_t h[44]; CHECK(fread(h, 1, 44, f) == 44 && !memcmp(h, "RIFF", 4)); fseek(f, 0, SEEK_END); long n = ftell(f); CHECK(uint32_t(n - 44) == (h[40] | h[41] << 8 | h[42] << 16 | uint32_t(h[43]) << 24)); CHECK(n > 6900000); fclose(f); } }
	press(key::A); tap(160, 170, 230); shot("A3-midi"); CHECK(have("exports/LOWER.mid")); press(key::A); tap(160, 120, 2); press(key::B); CHECK(!have("exports/LOWER.wav")); // cancelled half-way: no broken file
	// --- sending, then receiving
	projectDemo(friendSong, 4); srand(5); wait(100);
	tap(160, 60, 30); shot("B0-look"); wait(110); shot("B1-ready"); wait(30); { Input in; in.touching = true; in.tx = 160; for (int k = 0; k < 8; k++) { in.ty = 150 - k * 5; frame(in); } shot("B2-pushing"); for (int k = 0; k < 4; k++) { in.ty = 115 - k * 6; frame(in); } } wait(8); shot("B3-off-it-goes"); wait(120); shot("B4-flying"); wait(200); shot("B5-delivered"); CHECK(friendly.stage() == Transfer::Stage::Done); CHECK(!strcmp(friendly.song(), "LOWER"));
	tap(250, 216, 40); shot("B6-back");
	press(key::Select); tap(240, 122, 30); shot("C0-load-page"); tap(260, 220, 30); shot("C1-listening"); wait(80); shot("C2-found"); tap(160, 60, 40); wait(50); shot("C3-ready"); wait(190); shot("C4-catching"); for (int i = 0; i < 400 && !have("PIXEL CHASE.cwp"); i++) frame(); CHECK(have("PIXEL CHASE.cwp")); wait(30); shot("C5-wriggle"); wait(75); shot("C6-got-it"); CHECK(true); wait(90); shot("C7-playing"); CHECK(heard.state == Play::Playing);
	tap(90, 216, 60); shot("C8-opened"); { nextName = "GIFT COPY"; press(key::Select); tap(80, 90); tap(80, 122); wait(10); auto g = saved("GIFT COPY"); CHECK(g->bpm == 156); press(key::B); } { auto p = saved("PIXEL CHASE"); CHECK(!strcmp(p->artist, "SHAKY RATTLE TEAM")); CHECK(p->bpm == 156); } CHECK(heard.state == Play::Stopped);
	press(key::B); vanish = true; press(key::Select); tap(80, 156); tap(160, 60, 40); wait(320); shot("D0-lost"); vanish = false; radio = false; press(key::A, 40); shot("D1-no-wireless"); radio = true; press(key::B, 30); CHECK(!have("PIXEL CHASE 2.cwp"));
	}
	if (third) { // --- backup and redo
	auto lose = [] { crashed = true; boot(); crashed = false; wait(190); }; // the battery dies: nothing gets a chance to tidy up
	auto kicks = [](const Project& p) { int n = 0; for (int i = 0; i < 16; i++) n += p.patterns[0].drums[KICK][i] != 0; return n; };
	boot(); wait(190); CHECK(!have("backup.dat")); nextName = "LOST ONE"; tap(80, 40, 40); press(key::Select); tap(80, 90); press(key::B); drag(cx(0), 63, cx(7), 63); wait(30); CHECK(!have("backup.dat")); wait(160); CHECK(have("backup.dat")); CHECK(!have("backup.tmp"));
	press(key::Select); shot("G0-backed-up"); press(key::B); lose(); shot("G1-found"); wait(100); shot("G2-pulled-in"); tap(60, 214, 10); shot("G3-really"); CHECK(have("backup.dat")); tap(220, 214, 30); shot("G4-got-it"); wait(60); shot("G5-open-again"); wait(60); CHECK(have("backup.dat"));
	press(key::Select); tap(80, 122); wait(20); CHECK(!have("backup.dat")); { auto p = saved("LOST ONE"); CHECK(kicks(*p) == 8); } press(key::B); // saved, so the backup is gone
	tap(cx(12), 63, 5); app->quit(); lose(); CHECK(have("backup.dat")); shot("G6-has-saved-version"); press(key::A, 90); press(key::Select); tap(80, 122); wait(10); CHECK(!have("backup.dat")); { auto p = saved("LOST ONE"); CHECK(kicks(*p) == 9); } press(key::B); // closed from HOME at once; saving asks nothing
	tap(cx(13), 63, 200); lose(); tap(60, 214, 10); tap(60, 214, 30); shot("G7-bye"); wait(60); CHECK(!have("backup.dat")); lose(); shot("G8-title"); { auto p = saved("LOST ONE"); CHECK(kicks(*p) == 9); }
	{ FILE* f = fopen(CHIPWAVE_ROOT "/ChipWave/backup.dat", "wb"); fwrite("CWBKjunk", 1, 8, f); fclose(f); } lose(); tap(160, 114, 60); // a broken one is passed over
	auto now = [&] { press(key::Select); tap(80, 122); wait(130); press(key::B); return kicks(*saved("LOST ONE")); };
	tap(cx(12), 63); tap(cx(0), 63); CHECK(now() == 7); tap(242, 16); CHECK(now() == 8); tap(242, 16); CHECK(now() == 9); shot("G9-can-redo"); tap(270, 16); CHECK(now() == 8); tap(270, 16); CHECK(now() == 7); tap(270, 16); CHECK(now() == 7);
	tap(242, 16); tap(cx(5), 63); CHECK(now() == 7); tap(270, 16); CHECK(now() == 7); tap(242, 16); tap(242, 16); CHECK(now() == 9); // a new edit ends redo, undo still works
	tap(cx(15), 63, 200); CHECK(have("backup.dat")); press(key::Select); tap(240, 176); press(key::Right); press(key::A, 40); CHECK(!have("backup.dat")); // left on purpose
	}
	if (third) { // --- updating
	auto file = [] { static char t[192]; t[0] = 0; storage::readSettings(t, sizeof t); return std::string(t); }; auto rewrite = [&](const char* s) { storage::writeSettings(s); };
	vanish = false; radio = true; looks = 0;
	rewrite("1 0 1 1 1 1\nartist NEON FOX\n"); newest = "0.9"; boot(); wait(200); shot("E0-hello"); CHECK(looks == 1); CHECK(file().find("version " CHIPWAVE_VERSION) != std::string::npos); boot(); wait(300); CHECK(looks == 1); shot("E1-title-quiet"); // once a day
	{ int d = int(time(nullptr) / 86400); std::string s = "1 0 1 1 1 1\nartist NEON FOX\nupdates 1 " + std::to_string(d - 1) + " \nversion " CHIPWAVE_VERSION "\n"; rewrite(s.c_str()); } newest = "0.99"; boot(); wait(300); shot("E2-news"); CHECK(looks == 2); CHECK(file().find(" 0.99\n") != std::string::npos); boot(); wait(200); CHECK(looks == 2);
	press(key::Up); press(key::A, 30); shot("E3-looking"); wait(140); shot("E4-found"); CHECK(looks == 3); wait(60); press(key::A, 18); shot("E5-countdown"); wait(50); shot("E6-lift-off"); CHECK(installs == 1);
	tap(60, 130, 3); tap(170, 130, 3); tap(290, 130, 4); shot("E7-play-along"); press(key::B, 30); wait(80); shot("E8-higher"); wait(170); shot("E9-space"); for (int i = 0; i < 900 && alive; i++) { frame(); if (i == 120) shot("F0-nearly"); if (i == 330) shot("F1-moon"); } CHECK(!alive); CHECK(app->restart);
	newest = CHIPWAVE_VERSION; rewrite("1 0 1 1 1 1\nartist NEON FOX\nupdates 1 1 0.9\nversion 0.9\n"); boot(); wait(200); tap(50, 200, 30); shot("F2-settings"); tap(266, 220, 30); wait(100); shot("F3-newest"); tap(262, 178); tap(160, 218, 30); press(key::B, 30); CHECK(file().find("updates 0 ") != std::string::npos); looks = 0; boot(); wait(300); CHECK(!looks);
	trouble = "GITHUB DIDN'T ANSWER. CHECK WI-FI AND THE CLOCK."; tap(50, 200, 30); tap(266, 220, 30); wait(100); shot("F4-trouble"); trouble = ""; newest = "0.99"; breakAt = 0.5f; press(key::A, 200); press(key::A, 300); shot("F5-broke"); press(key::B, 30); press(key::B, 30); shot("F6-back"); breakAt = 2;
	{ std::string d = "rm -rf '" CHIPWAVE_ROOT "' && touch '" CHIPWAVE_ROOT "'"; CHECK(!system(d.c_str())); } boot(); wait(500); CHECK(alive); // no card: still fine
	}
	if (fourth) { // --- playing live
	auto down = [](uint32_t k) { Input i; i.down = i.repeat = i.held = k; frame(i); };
	auto until = [](int step, int phase, uint32_t held = 0) { Input i; i.held = held; int n = 0; do frame(i); while (++n < 900 && (heard.lead || heard.step != step || heard.phase < phase)); return n < 900; };
	auto keep = [] { tap(300, 16); tap(80, 122); wait(130); press(key::B); return saved("JAM"); };
	auto drums = [](const Project& p) { int n = 0; for (auto& d : p.patterns[0].drums) for (int i = 0; i < 16; i++) n += d[i] != 0; return n; };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	boot(); wait(190); nextName = "JAM"; tap(80, 40, 40); tap(300, 16); tap(80, 90); press(key::B); wait(120);
	tap(32, 229); shot("J0-pads"); { int h = heard.drumHits[KICK]; tap(45, 115, 3); CHECK(uint8_t(heard.drumHits[KICK] - h) == 1); shot("J1-hit"); press(key::Left); CHECK(uint8_t(heard.drumHits[KICK] - h) == 2); } CHECK(heard.state == Play::Stopped);
	{ auto p = keep(); CHECK(drums(*p) == 0); } // nothing is written without REC
	tap(40, 67, 10); CHECK(heard.state == Play::Playing); CHECK(heard.lead > 0); shot("J2-count-in");
	{ int frames = 10; while (heard.lead && frames < 400) { frame(); frames++; } CHECK(frames > 100 && frames < 135); } // one bar of 120 BPM is 120 frames
	CHECK(heard.step == 0); down(key::Left); CHECK(until(4, 60)); down(key::Down); shot("J3-recording");
	{ CHECK(until(7, 190)); int h = heard.drumHits[KICK]; down(key::Left); CHECK(until(10, 0)); CHECK(uint8_t(heard.drumHits[KICK] - h) == 1); } // early for step 8: once from the finger, not again from the pattern
	{ CHECK(until(15, 200)); down(key::Right); CHECK(until(2, 0)); down(key::X); CHECK(until(6, 0)); shot("J4-second-round"); } // early for the next bar line; then something new
	{ auto p = keep(); auto& g = p->patterns[0]; CHECK(g.drums[DRUM_ROWS[0]][0]); CHECK(g.drums[DRUM_ROWS[1]][4]); CHECK(g.drums[DRUM_ROWS[0]][8]); CHECK(g.drums[DRUM_ROWS[3]][0]); CHECK(g.drums[DRUM_ROWS[6]][2]); CHECK(drums(*p) == 5); CHECK(heard.state == Play::Playing); }
	tap(242, 16); { auto p = keep(); CHECK(drums(*p) == 3); } tap(242, 16); { auto p = keep(); CHECK(drums(*p) == 0); } tap(270, 16); tap(270, 16); { auto p = keep(); CHECK(drums(*p) == 5); } // each round is one undo
	// joining in while it plays, and coming in a little early on the count
	press(key::Start, 2); CHECK(!heard.lead); CHECK(until(12, 40)); down(key::L); CHECK(until(14, 0)); press(key::Start); { auto p = keep(); CHECK(p->patterns[0].drums[DRUM_ROWS[8]][12]); CHECK(drums(*p) == 6); }
	tap(50, 16); wait(20); CHECK(heard.state == Play::Stopped); press(key::Start, 5); while (heard.lead > 1 || heard.phase < 180) frame(); down(key::R); CHECK(until(3, 0)); press(key::Start); { auto p = keep(); CHECK(p->patterns[0].drums[DRUM_ROWS[9]][0]); CHECK(drums(*p) == 7); }
	tap(50, 16); press(key::Start, 30); press(key::Start, 30); CHECK(heard.state == Play::Stopped); // changed my mind during the count-in
	// --- keys
	{ int x = 0; for (int k = 60; k < 200 && !x; k++) x = k; tap(x + 10, 40); } wait(20); shot("J5-piano");
	{ Input i; i.down = i.held = key::Left | key::Up | key::Y; frame(i); i.down = 0; for (int k = 0; k < 20; k++) frame(i); int first = heard.level[1]; for (int k = 0; k < 20; k++) frame(i); CHECK(first > 20 && heard.level[1] > 8); shot("J6-chord"); wait(90); CHECK(heard.level[1] < 3); } // sounds as long as it is held
	press(key::Start, 5); CHECK(until(2, 40)); down(key::Left); CHECK(until(6, 30, key::Left)); frame(); CHECK(until(10, 40)); down(key::Down); CHECK(until(1, 0, key::Down)); shot("J7-held-over"); CHECK(until(3, 0, key::Down)); press(key::Start);
	{ auto p = keep(); auto& l = p->patterns[0].synth[0]; CHECK(l.count == 2); int a = -1, b = -1; for (int i = 0; i < l.count; i++) (l.notes[i].start == 2 ? a : b) = i; CHECK(a >= 0 && b >= 0); if (a >= 0 && b >= 0) { CHECK(l.notes[a].len == 4); CHECK(l.notes[b].start == 10 && l.notes[b].len == 6); } }
	tap(50, 16); tap(302, 67); tap(255, 67); tap(255, 67); tap(161, 67); shot("J8-octave-snap"); drag(20, 200, 300, 200); wait(5); drag(20, 120, 300, 120); wait(100); CHECK(heard.level[1] < 3);
	tap(96, 229); wait(20); tap(86, 207); tap(47, 56); wait(3); tap(260, 86); press(key::B, 30); tap(32, 229); wait(110); shot("J9-in-key"); press(key::Start, 5); wait(20); tap(216, 16); wait(20); shot("JA-new-pattern"); CHECK(heard.state == Play::Stopped);
	press(key::Select); shot("JB-edit"); tap(130, 16); tap(62, 107); press(key::B); tap(32, 229); press(key::Start, 200); shot("JC-meter"); CHECK(heard.state == Play::Playing); tap(300, 16); press(key::B, 20); CHECK(heard.state == Play::Playing);
	press(key::Select); press(key::ZL); { int h = heard.drumHits[KICK] + heard.trackHits[1]; press(key::Left); CHECK(heard.drumHits[KICK] + heard.trackHits[1] != h); } // ZL opens JAM from EDIT
	{ // loudness from where a pad or key is touched
		auto touch = [](int x, int y, int n = 3) { Input i; i.touching = true; i.tx = x; i.ty = y; while (n--) frame(i); };
		boot(); wait(190); nextName = "TOUCH"; tap(80, 40, 40); tap(300, 16); tap(80, 90); press(key::B); wait(120); tap(32, 229); press(key::Start, 5);
		CHECK(until(1, 0)); touch(45, 101); CHECK(until(4, 40)); touch(45, 117); shot("JE-touch"); CHECK(until(8, 40)); touch(45, 133); press(key::Start, 5); tap(50, 16);
		tap(74, 40); tap(220, 67); shot("JF-slide-on"); press(key::Start, 5); CHECK(until(2, 40)); touch(23, 205); touch(23, 205); while (heard.step != 4) touch(23, 205, 1); touch(23, 205, 1); while (heard.step != 8) touch(84, 105, 1); shot("JG-sliding"); frame(); press(key::Start, 5); tap(50, 16);
		tap(300, 16); tap(80, 122); wait(130); press(key::B); auto p = saved("TOUCH"); auto& g = p->patterns[0]; const int row = DRUM_ROWS[0]; CHECK(g.drums[row][1] == LEVEL_SOFT); CHECK(g.drums[row][4] == LEVEL_MID); CHECK(g.drums[row][8] == LEVEL_LOUD);
		auto& l = g.synth[0]; CHECK(l.count == 2); if (l.count == 2) { CHECK(l.notes[0].level == LEVEL_LOUD && !l.notes[0].slide && l.notes[0].start == 2); CHECK(l.notes[1].level == LEVEL_SOFT && l.notes[1].slide && l.notes[1].start == 4 && l.notes[1].pitch > l.notes[0].pitch); }
		tap(96, 229); wait(20); shot("JH-slid-notes"); tap(188, 207); shot("JI-slide-button"); wait(110); tap(224, 229); drag(84, 80, 114, 80); wait(3); tap(74, 205); wait(5); shot("JJ-echo"); CHECK(heard.state == Play::Stopped);
		tap(300, 16); tap(80, 122); wait(130); press(key::B); p = saved("TOUCH"); CHECK(p->mix[1].echo > 4); CHECK(p->echoTime == 4);
	}
	audioOk = false; tap(40, 67); shot("JD-no-sound"); audioOk = true;
	}
	if (sixth) { // --- the first song
	auto song = [](const char* name) { return saved(name); };
	auto hats = [](const Pattern& p) { int n = 0; for (int s = 0; s < 16; s++) n += p.drums[HAT][s] != 0; return n; };
	auto whole = [&](const Pattern& p) { for (int s = 0; s < 16; s++) { CHECK((p.drums[KICK][s] != 0) == (s % 4 == 0)); CHECK((p.drums[SNARE][s] != 0) == (s % 8 == 4)); } CHECK(hats(p) >= 12); CHECK(p.synth[1].count == 6); CHECK(p.synth[1].at(0, 57) >= 0 && p.synth[1].at(8, 53) >= 0); CHECK(p.synth[2].count == 6); CHECK(p.synth[0].count >= 5); };
	auto both = [&](const Project& p, int style) { // the pattern from the first half, and what the second half made of it
		whole(p.patterns[0]); const Pattern &a = p.patterns[0], &b = p.patterns[1]; int rolls = 0; for (int s = 0; s < 16; s++) rolls += hitTimes(a.drums[HAT][s]) > 1; CHECK(rolls == 1); CHECK(p.patternCount == 2); CHECK(p.songLen == 6); CHECK(p.song[0] == 0 && p.song[1] == 1 && p.song[2] == 0);
		CHECK(memcmp(a.drums, b.drums, sizeof a.drums)); CHECK(!memcmp(&a.synth, &b.synth, sizeof a.synth)); if (style < 0) return; auto want = std::make_unique<Pattern>(b); DrumGen g; g.style = style; g.apply(*want, p); CHECK(!memcmp(want->drums, b.drums, sizeof b.drums)); };
	auto finish = [&](int gap) { int n = 0; while (app->lesson != Lesson::Finale && n < 200) { press(key::A, gap); n++; } if (n == 200) printf("      stuck at step %d\n", int(app->lesson)); wait(30); CHECK(app->lesson == Lesson::Finale); return n; };
	const int rollY = 65; auto rx = [](int s) { return 28 + s * 18 + 9; };
	// by touch, a little clumsily, from the very first launch
	boot(); wait(190); nextName = "NEON FOX"; tap(160, 98, 30); tap(240, 192, 150); shot("L0-title"); tap(80, 114, 60); shot("L1-kick");
	tap(cx(2), 150); tap(120, 16); tap(96, 229); tap(300, 207); tap(192, 40); shot("L1b-strays"); // none of these may do anything
	tap(cx(0) + 5, 69); tap(cx(4), 63); tap(cx(4), 63); drag(cx(8), 63, cx(14), 63); wait(4); shot("L2-three-in"); tap(cx(12), 57, 10); shot("L3-boom"); wait(60); shot("L4-play");
	CHECK(heard.state == Play::Stopped); tap(cx(3), 63); tap(20, 16, 70); CHECK(heard.state == Play::Playing); shot("L5-snare"); tap(20, 16); CHECK(heard.state == Play::Playing); // can't be paused by accident
	tap(cx(4), 75); tap(cx(12), 75, 70); shot("L6-hats"); drag(cx(5), 111, cx(9), 130); wait(4); shot("L6b-half"); drag(cx(7), 111, cx(0), 111); wait(4); drag(cx(9), 111, cx(15), 100); wait(70); shot("L6c-hold");
	tap(cx(15), 111, 30); shot("L6d-too-short"); CHECK(hats(app->proj.patterns[0]) == 16); CHECK(app->lesson == Lesson::Hold); { Input i; i.touching = true; i.tx = cx(15) + 9; i.ty = 116; for (int k = 0; k < 12; k++) frame(i); shot("L6e-holding"); for (int k = 0; k < 40; k++) frame(i); } wait(70); shot("L6f-roll"); CHECK(app->hitOpen);
	tap(30, 180); tap(cx(3), 63); CHECK(app->hitOpen); { const Box b = app->hitBox(); tap(b.x + b.w - 17, b.y + 13); tap(b.x + 60, b.y + 62); CHECK(app->hitOpen); CHECK(!hitWhen(app->proj.patterns[0].drums[HAT][15])); tap(b.x + 41 + 3 * 37 + 10, b.y + 38, 20); } shot("L6g-rolled"); CHECK(hitTimes(app->proj.patterns[0].drums[HAT][15]) == 4); wait(60); shot("L7-tab"); CHECK(!app->hitOpen);
	tap(142, 40, 70); shot("L8-chords"); tap(200, 190); drag(rx(1), rollY + 60, rx(3), rollY + 60); wait(4);
	for (int y = 60; y < 200; y += 6) tap(rx(2), y, 6); shot("L8b-one-chord"); for (int y = 60; y < 200; y += 6) tap(rx(10), y, 6); wait(60); shot("L9-bass");
	tap(86, 40, 70); shot("LA-melody"); tap(rx(0), rollY + 100); tap(rx(3), rollY + 80); tap(rx(3), rollY + 80); drag(rx(5), rollY + 50, 319, 239); wait(5); shot("LB-drawing"); tap(10, 100); tap(rx(9), rollY + 30); tap(rx(11), rollY + 20); tap(rx(2), rollY); tap(rx(13), rollY + 40, 5); wait(100); shot("LC1-patterns");
	tap(240, 16); tap(224, 229); CHECK(!app->menuOpen); tap(192, 16, 30); shot("LC2-copy"); CHECK(app->menuOpen); tap(270, 180); tap(200, 219); tap(145, 219); tap(28, 56); CHECK(app->menuOpen && app->proj.patternCount == 1 && app->pat().bars == 1); tap(120, 180, 20); shot("LC3-copied"); wait(60); shot("LC4-drums"); CHECK(!app->menuOpen && app->view == 1);
	tap(30, 40, 70); shot("LC5-gen"); tap(140, 208, 30); shot("LC6-style"); tap(40, 220); tap(280, 220); CHECK(app->menuOpen); tap(48, 76, 80); shot("LC7-keep"); CHECK(app->drumGen.style == 4); tap(70, 119); tap(40, 220); tap(200, 220); CHECK(app->genBars == 1 && app->menuOpen && heard.state == Play::Playing); tap(122, 53, 30); CHECK(app->drumGen.style == 1); wait(100); shot("LC7b-house"); tap(280, 220, 80); shot("LC8-song-tab"); CHECK(!app->menuOpen);
	tap(160, 229); tap(290, 229, 70); shot("LC9-pick"); tap(280, 195); tap(60, 69); CHECK(app->view == 1); tap(24, 69, 80); shot("LCa-parts"); CHECK(app->view == 0 && app->proj.slots() == 2); tap(97, 69); CHECK(app->proj.slots() == 3); tap(80, 195); tap(130, 195); tap(200, 195); CHECK(app->proj.slots() == 3 && !app->menuOpen); tap(60, 69); tap(133, 69); tap(168, 69); shot("LCb-one-more"); tap(204, 69, 80); shot("LCc-play"); CHECK(!heard.song); tap(275, 196, 20); CHECK(heard.song && heard.state == Play::Playing); wait(90); shot("LC-finale");
	nextName = "TWO MINUTES"; tap(90, 162); shot("LD-named"); tap(100, 229); tap(160, 118, 10); shot("LE-saved"); CHECK(have("TWO MINUTES.cwp")); { auto p = song("TWO MINUTES"); both(*p, 1); CHECK(!strcmp(p->artist, "NEON FOX")); CHECK(p->scale == 2 && p->root == 9 && p->fold); }
	CHECK(heard.state == Play::Playing); wait(120); shot("LF-studio"); press(key::B); CHECK(heard.state == Play::Stopped); tap(224, 229); shot("LG-mixer-works"); 
	// from HELP, with the buttons alone
	press(key::ZL); press(key::ZL); press(key::A); app->touched(); press(key::Select); tap(240, 156); wait(5); shot("LH-help"); press(key::X); shot("LI-ask"); press(key::A); press(key::X); press(key::Right); press(key::A, 60); shot("LJ-again");
	{ const int n = finish(12); printf("      %d presses of A\n", n); press(key::A, 40); } shot("LK-buttons");
	CHECK(have("MY FIRST SONG.cwp")); if (have("MY FIRST SONG.cwp")) both(*song("MY FIRST SONG"), -1);
	press(key::B); press(key::B); boot(); wait(190); shot("LL-title-continue"); // a song exists: CONTINUE is back
	// skipping, by stylus and by button, leaves a working studio; a taken name gets a number
	tap(160, 200, 30); tap(190, 220, 60); tap(cx(0), 63); tap(296, 16); wait(5); shot("LM-skipped"); wait(120); tap(cx(5), 63); tap(300, 16); shot("LN-menu"); tap(80, 122); wait(130); press(key::B); CHECK(have("MY FIRST SONG 2.cwp")); if (have("MY FIRST SONG 2.cwp")) { auto p = song("MY FIRST SONG 2"); CHECK(p->patterns[0].drums[KICK][0] && p->patterns[0].drums[KICK][5]); }
	press(key::Select); tap(240, 156); press(key::X, 60); press(key::A); press(key::Select); wait(120); press(key::Start); CHECK(heard.state == Play::Playing); press(key::B);
	// a name that is taken asks first
	press(key::Select); tap(240, 156); press(key::X, 20); press(key::Right); press(key::A, 60); finish(65); wait(130); nextName = "TWO MINUTES"; press(key::Right); press(key::A, 20); shot("LQ-named-again"); tap(160, 118, 40); shot("LR-replace"); press(key::A); press(key::B); shot("LS-kept");
	{ auto p = song("TWO MINUTES"); CHECK(p->patterns[0].synth[0].at(0, 74) >= 0); } press(key::Select); tap(80, 122, 30); press(key::Right); press(key::A, 20); { auto p = song("TWO MINUTES"); CHECK(p->patterns[0].synth[0].at(0, 76) >= 0); whole(p->patterns[0]); }
	// no sound, no card: the lesson can still be finished
	audioOk = false; { std::string d = "rm -rf '" CHIPWAVE_ROOT "' && touch '" CHIPWAVE_ROOT "'"; CHECK(!system(d.c_str())); } boot(); wait(190); shot("LO-no-card"); heard = BlockInfo{}; tap(80, 114, 60); finish(65); shot("LP-silent"); // and given up half-way on the generator's page
	boot(); wait(190); tap(80, 114, 60); for (int n = 0; app->lesson != Lesson::Keep && n < 60; n++) press(key::A, 65); CHECK(app->menuOpen); wait(20); tap(296, 16, 30); shot("LT-skipped-page"); CHECK(!app->menuOpen && app->lesson == Lesson::Off); CHECK(!memcmp(app->proj.patterns[0].drums, app->proj.patterns[1].drums, sizeof app->proj.patterns[0].drums)); wait(20); tap(224, 229); CHECK(app->tab == Tab::Mixer);
	 CHECK(heard.state == Play::Stopped); audioOk = true;
	}
	if (seventh) { // --- my projects
	auto make = [&bad](const char* name, int demo, int bpm) { auto p = std::make_unique<Project>(); projectDemo(*p, demo); strcpy(p->name, name); strcpy(p->artist, "NEON FOX"); p->bpm = bpm; CHECK(storage::save(*p) == FileResult::Ok); };
	auto from = [](const char* file) { static storage::Entry e[storage::LIST_MAX]; int n = storage::list(e, storage::LIST_MAX); for (int i = 0; i < n; i++) if (!strcmp(e[i].name, file)) return std::string(e[i].from); return std::string("?"); };
	auto last = [] { char n[NAME_LEN + 1] = ""; storage::lastName(n); return std::string(n); };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	boot(); wait(190); tap(240, 40, 30); shot("P0-empty"); tap(160, 46, 20); shot("P1-no-presents"); tap(264, 46, 20); shot("P2-demos"); CHECK(true);
	tile(4); shot("P3-demo-details"); tap(276, 36, 40); CHECK(heard.state == Play::Playing); shot("P4-listening"); tap(276, 36, 10); CHECK(heard.state == Play::Stopped);
	// a MIDI from the title screen, then one given up on
	tap(90, 181, 20); shot("P5-formats"); tap(160, 170, 60); shot("P6-punching"); tap(160, 60, 5); shot("P6b-poked"); CHECK(!have("exports/PIXEL CHASE.mid")); wait(170); shot("P7-rolled"); CHECK(have("exports/PIXEL CHASE.mid")); wait(60);
	tap(160, 220, 20); shot("P8-back-at-details"); tap(90, 181, 20); tap(160, 120, 30); shot("P9-climbing"); CHECK(have("exports/PIXEL CHASE.wav")); tap(160, 220, 20); CHECK(!have("exports/PIXEL CHASE.wav"));
	tap(90, 181, 20); tap(160, 120, 90); shot("PA-higher"); wait(500); shot("PB-tape"); CHECK(have("exports/PIXEL CHASE.wav")); press(key::B, 20); press(key::B, 20); press(key::B, 20); shot("PC-title");
	// a full shelf
	{ static const char* const n[] = {"AFTER THE RAIN", "BUBBLE TEA", "CLOUD NINE", "DAYDREAM", "EXTRAORDINARILYLONGNM", "FIREFLY", "GOLDEN HOUR STROLL", "HELLO", "ICE CREAM VAN", "JELLYFISH", "KITE", "LAST TRAIN HOME", "MOON", "NEON"}; for (int i = 0; i < 14; i++) { char s[NAME_LEN + 1]; snprintf(s, sizeof s, "%s", n[i]); make(s, i % 6, 80 + i); } }
	CHECK(storage::setReceived("KITE", "ALEX")); CHECK(storage::setReceived("MOON", "SAM")); CHECK(from("KITE") == "ALEX"); CHECK(from("NEON") == "");
	boot(); wait(190); tap(240, 40, 30); shot("Q0-full"); tap(301, 164); shot("Q1-second-page"); tap(301, 96); for (int i = 0; i < 3; i++) press(key::Down, 4); shot("Q2-by-buttons"); press(key::R); shot("Q3-received"); press(key::L);
	// changing one, without opening it
	tile(1); shot("Q4-details"); nextName = "HELLO"; tap(120, 36, 10); shot("Q5-taken"); CHECK(have("BUBBLE TEA.cwp")); wait(120); nextName = "ZEBRA"; tap(120, 36, 20); shot("Q6-renamed"); CHECK(!have("BUBBLE TEA.cwp")); CHECK(have("ZEBRA.cwp")); CHECK(last() == "NEON");
	nextName = "DUO"; tap(160, 70, 10); CHECK(!strcmp(saved("ZEBRA")->artist, "DUO")); tap(125, 99); tap(35, 99); shot("Q7-artist"); tap(160, 220, 20); CHECK(saved("ZEBRA")->bpm == 81); // the tempo belongs to the studio shot("Q8-back-on-shelf");
	{ auto p = saved("ZEBRA"), q = std::make_unique<Project>(); projectDemo(*q, 1); CHECK(!strcmp(p->name, "ZEBRA")); CHECK(p->patternCount == q->patternCount && !memcmp(p->patterns[0].drums, q->patterns[0].drums, sizeof q->patterns[0].drums)); }
	// a present keeps its giver under a new name
	tap(160, 46, 10); tile(0); shot("Q9-present"); nextName = "KITE TWO"; tap(120, 36, 20); CHECK(from("KITE TWO") == "ALEX"); CHECK(from("KITE") == "?"); tap(254, 181, 20); shot("QA-delete"); press(key::A); CHECK(have("KITE TWO.cwp")); tap(254, 181, 20); tap(228, 148, 20); shot("QB-deleted"); CHECK(!have("KITE TWO.cwp")); CHECK(have("MOON.cwp")); press(key::B, 30);
	// the last song follows its new name
	tap(240, 40, 30); tap(301, 194); press(key::B, 20); { tap(240, 40, 30); for (int i = 0; i < 10; i++) press(key::Right, 3); press(key::A, 30); nextName = "NEON LIGHTS"; shot("QC-neon"); press(key::Up); press(key::Up); press(key::A, 20); CHECK(last() == "NEON LIGHTS"); CHECK(have("NEON LIGHTS.cwp")); press(key::B); press(key::B, 40); shot("QD-title"); }
	// from the studio, with unsaved work that must survive all of it
	tap(160, 114, 60); { auto p = saved("NEON LIGHTS"); CHECK(p->bpm == 93); } tap(cx(15), 171); tap(cx(13), 171); press(key::Select); tap(240, 122, 20); shot("R0-from-studio"); tile(2); tap(276, 36, 60); CHECK(heard.state == Play::Playing); { Input i; frame(i); } tap(90, 181, 20); CHECK(heard.state == Play::Stopped); tap(160, 120, 400); CHECK(have("exports/DAYDREAM.wav")); tap(160, 220, 20); press(key::B, 10); press(key::B, 10); press(key::B, 20); shot("R1-still-here");
	{ int h = heard.drumHits[SHAKER] + heard.drumHits[CRASH] + heard.drumHits[RIDE] + heard.drumHits[BELL] + heard.drumHits[ZAP]; press(key::Start, 200); int g = heard.drumHits[SHAKER] + heard.drumHits[CRASH] + heard.drumHits[RIDE] + heard.drumHits[BELL] + heard.drumHits[ZAP]; CHECK(g != h); press(key::B); } // the studio's own song sounds again
	// the open song itself: tempo and name follow, unsaved notes stay
	{ press(key::Select); tap(240, 122, 20); for (int i = 0; i < 10; i++) press(key::Right, 3); press(key::A, 30); shot("R2-open-one"); nextName = "NIGHT LIGHTS"; tap(120, 36, 20); press(key::B); press(key::B); press(key::B, 130); shot("R3-followed"); auto p = saved("NIGHT LIGHTS"); CHECK(p->bpm == 93); int before = 0, after = 0; for (auto& d : p->patterns[0].drums) for (int s = 0; s < 16; s++) before += d[s] != 0; press(key::Select); tap(80, 122, 130); auto q = saved("NIGHT LIGHTS"); for (auto& d : q->patterns[0].drums) for (int s = 0; s < 16; s++) after += d[s] != 0; CHECK(after != before); CHECK(q->bpm == 93); press(key::B); }
	{ press(key::Select); tap(240, 122, 20); for (int i = 0; i < 10; i++) press(key::Right, 3); press(key::A, 30); shot("R4-saved-one"); tap(160, 145, 30); shot("R5-right-back"); }
	// sharing from the shelf, and back
	press(key::Select); tap(240, 122, 20); tile(0); tap(160, 181, 40); shot("R6-sharing"); wait(120); press(key::A, 420); shot("R7-delivered"); CHECK(friendly.stage() == Transfer::Stage::Done); CHECK(!strcmp(friendly.song(), "AFTER THE RAIN")); tap(250, 216, 40); shot("R8-details-again"); press(key::B); press(key::B); press(key::B, 20); shot("R9-studio");
	// receiving lands on its own shelf
	projectDemo(friendSong, 4); strcpy(friendSong.name, "CATCH"); press(key::Select); tap(240, 122, 20); tap(260, 220, 30); wait(80); tap(160, 60, 40); for (int i = 0; i < 1200 && !have("CATCH.cwp"); i++) frame(); CHECK(have("CATCH.cwp")); CHECK(from("CATCH") != "" && from("CATCH") != "?"); wait(200); press(key::A, 40); shot("RA-caught"); press(key::B); press(key::B, 20);
	// making a new one from the + tile, with a question about unsaved work; and the monkey-ish corner: no card
	tap(cx(3), 171); press(key::Select); tap(240, 122, 20); for (int i = 0; i < 12; i++) press(key::Right, 3); shot("RB-plus"); press(key::A, 20); shot("RC-ask"); press(key::Right); press(key::A, 40); shot("RD-new");
	{ std::string d = "rm -rf '" CHIPWAVE_ROOT "' && touch '" CHIPWAVE_ROOT "'"; CHECK(!system(d.c_str())); } boot(); wait(190); tap(240, 40, 30); shot("RE-no-card"); tap(264, 46, 10); tile(0); tap(90, 181, 20); tap(160, 170, 30); shot("RF-no-card-export"); press(key::A); press(key::A, 5);
	}
	if (ninth) { // --- pump, wobble, rolls, timing, scrollbars and undo
	auto keep = [](const char* name) { nextName = name; press(key::Select); tap(80, 90); tap(80, 122); wait(130); press(key::B); return saved(name); };
	auto rest = [](int x, int y, int frames) { Input i; i.touching = true; i.tx = x; i.ty = y; while (frames--) frame(i); wait(3); };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	boot(); wait(190); tap(80, 40, 40); Pattern& g = app->pat(); const int top = DRUM_ROWS[0], low = DRUM_ROWS[10];
	rest(cx(4), 63, 30); shot("X0-hold-new"); CHECK(app->hitOpen); CHECK(hitLevel(g.drums[top][4]) == LEVEL_MID); { const Box c = app->drumCell(top, 4); (void)c; }
	auto pop = [](int column, int line) { tap(55 + column, 63 + 18 + line, 5); }; (void)pop;
	auto find = [&](int times, int when) { return g.drums[app->drumRow][app->step] == hitMake(LEVEL_MID, times, when); };
	press(key::Right); press(key::Right); CHECK(find(3, ON_TIME)); press(key::Down); press(key::Right); CHECK(find(3, LATE)); press(key::Left); press(key::Left); press(key::Left); CHECK(find(3, EARLY)); shot("X1-by-buttons"); press(key::A); CHECK(!app->hitOpen); CHECK(find(3, EARLY));
	rest(cx(4), 63, 30); CHECK(app->hitOpen); CHECK(find(3, EARLY)); { int hits = 0; for (int x = 20; x < 300; x += 6) for (int y : {106, 133}) { if (!app->hitOpen) rest(cx(4), 63, 30); const uint8_t was = g.drums[top][4]; tap(x, y, 3); hits += was != g.drums[top][4]; } CHECK(hits >= 5); } tap(300, 190); CHECK(!app->hitOpen); CHECK(g.drums[top][4]);
	tap(cx(4), 63); CHECK(!g.drums[top][4]); tap(cx(4), 63); CHECK(g.drums[top][4] == hitMake(LEVEL_MID)); drag(cx(4), 63, cx(9), 63); wait(2); CHECK(!g.drums[top][4]); drag(cx(12), 63, cx(15), 63); wait(2); CHECK(g.drums[top][13] && g.drums[top][15]); drag(cx(12), 63, cx(15), 63); wait(2); CHECK(!g.drums[top][12] && !g.drums[top][15]);
	rest(cx(15), 63 + 120, 30); shot("X2-corner"); CHECK(app->hitOpen && g.drums[low][15]); press(key::Down); press(key::Right); press(key::B); { Input i; i.held = i.down = key::A; frame(i); i.down = 0; for (int k = 0; k < 30; k++) frame(i); wait(3); } CHECK(app->hitOpen); CHECK(g.drums[low][15] == hitMake(LEVEL_MID, 1, LATE)); press(key::A); press(key::A); CHECK(!g.drums[low][15]); press(key::A); tap(12, 207); tap(12, 207); CHECK(g.drums[low][15] == hitMake(app->level));
	{ static const uint8_t v[] = {hitMake(2, 2), hitMake(3, 3), hitMake(1, 4), hitMake(2, 1, EARLY), hitMake(3, 1, LATE), hitMake(2, 4, LATE), hitMake(2), hitMake(3, 2, EARLY)}; for (int d = 0; d < DRUMS; d++) for (int k = 0; k < 16; k++) if ((k + d) % 3 == 0) g.drums[d][k] = v[(k / 3 + d) % 8]; wait(2); shot("X3-all-kinds"); auto p = keep("ROLLED"); CHECK(!memcmp(p->patterns[0].drums, g.drums, sizeof g.drums)); tap(130, 16); tap(290, 107); press(key::B, 20); shot("X4-twelve-eight"); }
	// the MOVE view
	boot(); wait(190); tap(240, 40, 30); openDemo(9); press(key::R); tap(160, 229); tap(285, 62); shot("Y0-move"); ProjectHead& h = app->proj; for (int i = 0; i < 9; i++) h.move[i] = MOTION_NONE; shot("Y0b-nothing"); tap(270, 91); tap(240, 121); shot("Y1-pump"); CHECK(h.move[1].pump > 5 && h.move[1].wobble > 3); tap(270, 148); CHECK(h.move[1].pitch == 1); shot("Y2-pitch"); for (int i = 0; i < 9; i++) tap(130, 152, 3); CHECK(h.move[1].rate == 0); for (int i = 0; i < 9; i++) tap(52, 152, 3); CHECK(h.move[1].rate == RATES - 1); tap(130, 152); tap(130, 152); tap(210, 148); press(key::Start, 100); shot("Y3-playing"); press(key::B); press(key::L); shot("Y4-drums"); press(key::R);
	{ auto p = keep("MOVED"); CHECK(!memcmp(p->move, h.move, sizeof h.move)); }
	// scrollbars: drag, tap, and never past the ends
	boot(); wait(190); tap(240, 40, 30); tap(264, 46); { Input i; i.touching = true; i.tx = 301; for (int y = 80; y < 230; y += 5) { i.ty = y; frame(i); } } wait(3); CHECK(app->scroll == 2); shot("Z0-shelf-end"); tap(301, 66); CHECK(app->scroll == 0); press(key::B, 20);
	boot(); wait(190); tap(80, 40, 40); tap(192, 16); for (int i = 0; i < 70; i++) tap(30, 180, 2); wait(100); const int end = app->scroll; CHECK(end == 5); tap(297, 46); CHECK(app->scroll == 0); shot("Z1-patterns"); tap(297, 150); CHECK(app->scroll == 5); press(key::B, 20); tap(288, 229); drag(304, 60, 304, 200); wait(2); CHECK(app->songScroll == 5); shot("Z2-song"); tap(304, 60); CHECK(!app->songScroll);
	// undo, one thing at a time
	boot(); wait(190); tap(240, 40, 30); openDemo(9); { ProjectHead& h = app->proj; const int before = app->historyCount; tap(224, 229); drag(20, 150, 20, 110); wait(2); CHECK(app->historyCount == before + 1); const int v = h.mix[0].volume; tap(242, 16); shot("Z3-undone"); CHECK(h.mix[0].volume != v); tap(270, 16); CHECK(h.mix[0].volume == v); }
	// and anything at all: whatever was done, undo leads back to the start and redo to the end
	int rounds = 0, steps = 0, kinds[3] = {};
	for (int seed = 0; seed < 90; seed++) {
		srand(seed); paint = false; boot(); wait(190); tap(240, 40, 30); openDemo(seed % DEMOS % 12); auto start = std::make_unique<Project>(app->proj); auto last = std::make_unique<Project>();
		for (int k = 0; k < 14; k++) {
			const int what = rand() % 12;
			if (what == 0) { tap(192, 16); tap(6 + rand() % 308, 170 + rand() % 60); if (app->page == Page::Confirm) press(key::A, 20); press(key::B, 20); }
			else if (what == 1) { tap(130, 16); tap(10 + rand() % 300, 60 + rand() % 90); press(key::B, 20); }
			else if (what == 2) { app->openMenu(Page::Key); wait(12); tap(12 + rand() % 296, 50 + rand() % 110); if (rand() % 2) { tap(80, 220); wait(8); tap(rand() % 2 ? 86 : 234, 94); tap(28 + rand() % 260, 132); } press(key::B, 20); press(key::B, 20); }
			else if (what == 3 && app->track) { app->ask(Ask::RemoveTrack); wait(12); press(key::A, 20); }
			else if (what == 4 && app->proj.synths < SYNTHS) { app->adding = true; app->openMenu(Page::Instruments); wait(12); tap(48 + rand() % 200, 60 + rand() % 100, 20); if (app->menuOpen) press(key::B, 20); }
			else if (what == 5) press(rand() % 2 ? key::L : key::R);
			else { tap(rand() % 5 * 64 + 30, 229); for (int j = 0; j < 3; j++) { const int x = 6 + rand() % 306, y = 36 + rand() % 178; if (app->menuOpen || app->tab == Tab::Jam) break; rand() % 3 ? tap(x, y) : (drag(x, y, x + rand() % 60 - 30, y + rand() % 60 - 30), wait(2)); } if (app->menuOpen) press(key::B, 20); if (app->menuOpen) press(key::B, 20); }
			if (app->scene != Scene::Studio) break;
		}
		if (app->scene != Scene::Studio || app->menuOpen || app->historyCount >= 24 || !app->historyCount) continue;
		int all = 0; for (int i = 0; i < app->historyCount; i++) { auto& e = app->history[(app->historyTop + 23 - i) % 24]; kinds[e.kind]++; all += e.kind == App::Snapshot::All; } if (all >= 4) continue; // the oldest may be gone
		*last = app->proj; const int n = app->historyCount; auto same = [&](const Project& a) { static std::vector<uint8_t> x(MAX_FILE_SIZE), y(MAX_FILE_SIZE); const size_t p = projectEncode(a, x.data()), q = projectEncode(app->proj, y.data()); return p == q && !memcmp(x.data(), y.data(), p); };
		while (app->historyCount) tap(242, 16, 2); const bool back = same(*start); while (app->redoCount) tap(270, 16, 2); const bool forth = same(*last); if (!back || !forth) { bad++; printf("FAIL  undo, seed %d: %d steps, back %d, forth %d, %s\n", seed, n, back, forth, app->proj.name); }
		rounds++; steps += n;
	}
	paint = true; printf("      %d songs, %d steps (%d notes, %d settings, %d everything)\n", rounds, steps, kinds[0], kinds[1], kinds[2]); CHECK(rounds > 40 && kinds[0] > 20 && kinds[1] > 40 && kinds[2] > 10);
	}
	if (eleventh) { // --- many notes at once, variations, and no stylus at all
	auto hits = [&] { int n = 0; for (auto& d : app->pat().drums) for (int s = 0; s < app->pat().steps(); s++) n += d[s] != 0; return n; };
	auto chord = [&](uint32_t a, std::initializer_list<uint32_t> keys, int each = 1) { Input i; i.down = i.held = a; frame(i); i.down = 0; for (uint32_t k : keys) for (int n = 0; n < each; n++) { i.down = i.repeat = k; i.held = a | k; frame(i); i.down = i.repeat = 0; i.held = a; frame(i); } wait(3); };
	auto same = [&](const Pattern& p) { return !memcmp(&p, &app->pat(), sizeof p); };
	auto cy = [&](int line) { return 62 + line * 12; };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n"); boot(); wait(190); tap(80, 40, 40); CHECK(app->scene == Scene::Studio); app->selectTrack(T_DRUMS); app->stop(); wait(5); shot("S0-select-button");
	app->pat().clear(1); for (int s : {0, 4, 8, 12}) app->pat().drums[KICK][s] = hitMake(LEVEL_LOUD); app->pat().drums[SNARE][4] = hitMake(LEVEL_MID, 3); app->pat().drums[SNARE][12] = hitMake(LEVEL_MID, 1, LATE); app->patDirty = true; app->forgetHistory(); wait(2);
	auto base = std::make_unique<Pattern>(app->pat()), other = std::make_unique<Pattern>();
	tap(188, 208); CHECK(app->selecting); shot("S1-selecting"); CHECK(hits() == 6);
	{ Input i; i.touching = true; for (int k = 0; k <= 8; k++) { i.tx = cx(0) + (cx(5) - cx(0)) * k / 8; i.ty = cy(0) + 12 * k / 8; frame(i); } shot("S2-box"); wait(4); } CHECK(app->chosen.count == 3); CHECK(same(*base)); shot("S3-chosen");
	drag(cx(4), cy(0), cx(6), cy(2)); wait(3); CHECK(app->pat().drums[RIM][2] == base->drums[KICK][0] && app->pat().drums[RIM][6] && app->pat().drums[CLAP][6] == base->drums[SNARE][4] && !app->pat().drums[KICK][0] && hits() == 6); CHECK(app->chosen.count == 3); shot("S4-moved");
	drag(cx(6), cy(2), cx(0), cy(2)); wait(3); CHECK(app->pat().drums[RIM][0] && hits() == 6); // stops at the edge, together
	CHECK(app->historyCount == 2); while (app->historyCount) app->undo(); wait(2); CHECK(same(*base)); CHECK(app->chosen.count == 0);
	drag(cx(0), cy(0), cx(5), cy(1)); wait(2); tap(56, 208); CHECK(app->clip.count == 3); shot("S5-copied"); tap(98, 208); CHECK(app->pat().drums[KICK][8] && app->pat().drums[SNARE][12] == base->drums[SNARE][4]); // the same place is taken, so right after it
	app->undo(); wait(2); CHECK(same(*base)); tap(216, 16, 20); CHECK(app->view == 1); CHECK(app->selecting); { const int had = hits(); tap(98, 208, 20); CHECK(app->chosen.count == 3 && hits() >= 3); shot("S6-other-pattern"); tap(136, 208); CHECK(hits() <= had + 1); app->undo(); app->undo(); }
	press(key::B); CHECK(!app->selecting); app->selectPattern(0); wait(3); CHECK(same(*base)); tap(188, 208); tap(30, cy(0)); CHECK(app->chosen.count == 4); tap(20, 208); CHECK(app->chosen.count == 6); tap(20, 208); CHECK(!app->chosen.count); tap(cx(1), cy(4)); CHECK(!app->chosen.count && same(*base)); // an empty cell
	tap(136, 208); CHECK(same(*base)); tap(56, 208); // nothing chosen: only advice
	// by buttons
	press(key::B); app->drumRow = KICK; app->step = 0; chord(key::Y, {key::Right, key::Right, key::Right, key::Right, key::Down}); CHECK(app->selecting && app->chosen.count == 3); shot("S7-by-buttons"); CHECK(!app->metronome);
	chord(key::A, {key::Right, key::Down}); CHECK(app->pat().drums[SNARE][1] && app->pat().drums[RIM][5] == base->drums[SNARE][4]); CHECK(hits() == 6); app->undo(); wait(2); CHECK(same(*base));
	chord(key::Y, {key::Left, key::Left, key::Left, key::Left, key::Left, key::Up, key::Up}); CHECK(app->chosen.count == 3); chord(key::A, {key::X, key::Y}); CHECK(app->clip.count == 3 && app->pat().drums[KICK][8]); chord(key::A, {key::B}); CHECK(!app->chosen.count); while (app->historyCount) app->undo(); wait(2); CHECK(same(*base));
	press(key::B); CHECK(!app->selecting); press(key::Y); CHECK(app->metronome); press(key::Y); CHECK(!app->metronome);
	// notes, in and out of a key
	for (int key = 0; key < 2; key++) {
		boot(); wait(190); tap(240, 40, 40); openDemo(0); CHECK(app->scene == Scene::Studio); app->selectTrack(T_CHORDS); app->stop(); wait(4); if (!key) { app->proj.scale = 0; app->rowCount = 0; wait(2); } *base = app->pat(); const int n = app->roll().count; CHECK(n > 3);
		tap(207, 208); CHECK(app->selecting); tap(20, 208); CHECK(app->chosen.count == n); shot(key ? "S8-all-notes" : "S8-no-key"); app->step = app->chosen.item[0].start; app->pitch() = app->chosen.item[0].pitch; app->showPitch(); wait(1);
		chord(key::A, {key::Up, key::Up, key::Down, key::Down}); CHECK(app->roll().count == n); { bool ok = true; for (int i = 0; i < n; i++) ok &= app->roll().at(base->synth[T_CHORDS - 1].notes[i].start, base->synth[T_CHORDS - 1].notes[i].pitch) >= 0; CHECK(ok); } // up and back again is where it was
		{ Input i; i.down = i.held = key::A; frame(i); i.down = 0; for (int k = 0; k < 90; k++) { i.repeat = k % 2 ? 0 : key::Up; frame(i); } int top = 0; for (int k = 0; k < app->roll().count; k++) top = std::max<int>(top, app->roll().notes[k].pitch); CHECK(top <= NOTE_MAX && app->roll().count == n && app->chosen.count == n); for (int k = 0; k < 90; k++) { i.repeat = k % 2 ? 0 : key::Down; frame(i); } wait(2); CHECK(app->roll().count == n); } // against the ceiling and the floor
		while (app->historyCount) app->undo();
		wait(2); CHECK(same(*base)); tap(20, 208); tap(56, 208); app->selectTrack(T_LEAD); wait(2); CHECK(!app->chosen.count); const int lead = app->roll().count; tap(98, 208, 20); CHECK(app->roll().count > lead || app->chosen.count); app->selectTrack(T_DRUMS); wait(2); { auto now = std::make_unique<Pattern>(app->pat()); tap(98, 208); CHECK(same(*now)); } // not onto the drums
	}
	// variations
	boot(); wait(190); tap(240, 40, 40); openDemo(0); wait(20); app->selectPattern(2); wait(2);
	for (int t = 0; t < 4; t++) { app->selectTrack(t); wait(2); *base = app->pat(); const int undos = app->historyCount; tap(t ? 207 : 188, 208); tap(172, 208, 30); CHECK(app->menuOpen && app->page == Page::Vary); CHECK(!same(*base)); CHECK(heard.state == Play::Playing); { char n[32]; snprintf(n, sizeof n, "SV%d-vary", t); shot(n); }
		*other = app->pat(); press(key::X); press(key::Right); CHECK(app->variation.amount == 1); tap(118, 220); CHECK(!same(*other)); tap(40, 220, 30); CHECK(!app->menuOpen && same(*base) && app->historyCount == undos); // cancelled
		tap(172, 208, 30); press(key::Left); *other = app->pat(); press(key::A, 30); CHECK(!app->menuOpen && same(*other) && app->historyCount == undos + 1); app->undo(); wait(2); CHECK(same(*base)); press(key::B); app->stop(); wait(4); }
	app->selectTrack(T_DRUMS); wait(2); tap(188, 208); drag(cx(8), cy(0), cx(15), cy(11)); wait(2); { const int n = app->chosen.count; CHECK(n > 0); } tap(172, 208, 30); shot("SW-part-of-it"); CHECK(!app->variation.whole); { bool kept = true; for (int d = 0; d < DRUMS; d++) for (int s = 0; s < 5; s++) kept &= app->pat().drums[d][s] == base->drums[d][s]; CHECK(kept); } press(key::B, 30); press(key::B);
	// X, held: the whole screen by buttons
	auto holdx = [&] { Input i; i.down = i.held = key::X; frame(i); i.down = 0; for (int k = 0; k < 24; k++) frame(i); wait(4); };
	{ const int v = app->view; press(key::X); CHECK(app->view == (v + 1) % app->proj.patternCount); holdx(); CHECK(app->walk && app->view == (v + 1) % app->proj.patternCount); } shot("SX-walking"); press(key::Right); press(key::Right); press(key::Right); press(key::Right); press(key::A); CHECK(app->selecting && !app->walk); press(key::B);
	holdx(); for (int i = 0; i < 5; i++) press(key::Up); shot("SX-header"); press(key::B); CHECK(!app->walk);
	app->tab = Tab::Mixer; app->selectTrack(T_LEAD); wait(3); holdx(); shot("SY-pan"); { const int was = app->proj.mix[T_LEAD].pan; press(key::Left); CHECK(app->proj.mix[T_LEAD].pan == was - 1 || !was); press(key::Down); const int e = app->proj.mix[T_LEAD].echo; press(key::Right); CHECK(app->proj.mix[T_LEAD].echo == e + 1 || e == PARAM_MAX); } for (int i = 0; i < 3; i++) press(key::Down); shot("SY-echo"); press(key::B); press(key::Up); // the usual mixer again
	// each slider of the SOUND tab, for the drums and an instrument
	for (int t = 0; t < 2; t++) for (int view = 0; view < 3; view++) {
		app->tab = Tab::Sound; app->selectTrack(t); app->soundView = view; app->drumRow = KICK; tap(2, 214); wait(3); auto before = std::make_unique<Project>(app->proj); std::vector<int> found;
		press(key::Right); if (!t) { CHECK(app->drumRow != KICK); press(key::Right); press(key::Right); press(key::Up); press(key::Up); press(key::Up); }
		for (int i = 0; i < 14; i++) press(key::Up, 2);
		for (int i = 0; i < 14; i++) press(key::Right, 2);
		for (int i = 0; i < 14; i++) { press(key::Down, 2); if (!ui::walkOnSlider()) continue; *before = app->proj; press(key::Left, 2); int at = app->headChange(*before, app->proj); if (at < 0) { press(key::Right, 2); at = app->headChange(*before, app->proj); } CHECK(at >= 0); size_t k = 0; while (k < sizeof(ProjectHead) && ((char*)static_cast<ProjectHead*>(before.get()))[k] == ((char*)static_cast<ProjectHead*>(&app->proj))[k]) k++; if (std::find(found.begin(), found.end(), int(k)) == found.end()) found.push_back(int(k)); }
		const int want = t ? view == 0 ? 4 : view == 1 ? 3 : 2 : view == 0 ? 3 : view == 1 ? 2 : 1; printf("      track %d view %d: %zu sliders\n", t, view, found.size()); CHECK(int(found.size()) == want); { char n[32]; snprintf(n, sizeof n, "SZ-%d-%d", t, view); shot(n); }
	}
	app->tab = Tab::Edit; app->openMenu(Page::Patterns); wait(20); holdx(); shot("SY-patterns"); { const int n = app->proj.patternCount; press(key::A, 5); CHECK(app->proj.patternCount == n + 1); } press(key::B); CHECK(app->menuOpen && !app->walk); press(key::B, 20); CHECK(!app->menuOpen);
	// anything goes, in any order, with everything held at once
	srand(5); for (int k = 0; k < 6000; k++) { Input i; static const uint32_t pads[] = {key::A, key::B, key::X, key::Y, key::Left, key::Right, key::Up, key::Down, key::L, key::R}; static uint32_t heldNow = 0; const uint32_t was = heldNow; if (rand() % 3 == 0) heldNow ^= pads[rand() % 10]; i.held = heldNow; i.down = heldNow & ~was; i.repeat = i.down | (k % 4 ? 0 : heldNow); i.touching = k / 40 % 3 == 0; i.tx = rand() % 320; i.ty = 30 + rand() % 210; if (i.touching && k % 40) { static int lx, ly; if (k % 40 == 1) { lx = i.tx; ly = i.ty; } i.tx = lx + rand() % 60 - 30; i.ty = ly + rand() % 40 - 20; } if (app->scene != Scene::Studio) break; if (k % 200 == 0) { app->menuOpen = false; app->tab = Tab::Edit; app->selectTrack(rand() % app->proj.tracks()); if (!app->selecting) app->selStart(); } frame(i);
		for (auto& l : app->pat().synth) for (int n = 0; n < l.count; n++) if (l.notes[n].start + l.notes[n].len > app->pat().steps() || l.notes[n].pitch > NOTE_MAX || l.notes[n].pitch < NOTE_MIN || !l.notes[n].len) { CHECK(!"a note went astray"); k = 9999; break; } }
	}
	if (tenth) { // --- the book
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	boot(); wait(190); tap(160, 202, 30); shot("O0-topics"); CHECK(app->page == Page::Help); tap(56, 55); shot("O1-start"); CHECK(app->helpTopic == 0);
	int pages = 1; std::string seen; while (app->helpTopic >= 0 && pages < 200) { char n[32]; snprintf(n, sizeof n, "Oz%02d-%d-%d", pages, app->helpTopic, app->helpEntry); wait(30); shot(n); press(key::A, 3); pages++; } pages--; printf("      %d pages\n", pages); CHECK(pages > 60 && pages < 100); shot("O2-all-read");
	press(key::B, 60); wait(30); boot(); wait(190); tap(160, 202, 30); { int n = 0; for (int b : app->settings.learned) for (; b; b >>= 1) n += b & 1; CHECK(n == pages); } CHECK(!strcmp(app->settings.artist, "NEON FOX")); // remembered
	press(key::Down); press(key::Right); shot("O3-by-buttons"); press(key::A); CHECK(app->helpTopic == 4); press(key::Up); CHECK(app->helpTopic == 3 && app->helpEntry == 8); shot("O4-back-a-topic"); press(key::R); press(key::L); CHECK(app->helpTopic == 3 && app->helpEntry == 0); drag(299, 60, 299, 190); wait(5); shot("O5-scrolled"); CHECK(app->scroll == 3); press(key::B); CHECK(app->menuOpen && app->helpTopic == -1); press(key::B, 30); CHECK(!app->menuOpen);
	// from the studio: each page that offers it leads to a working place, and nothing in the song changes on the way
	for (int start = 0; start < 2; start++) {
		openDemo(0); if (start) press(key::R); auto before = std::make_unique<Project>(app->proj); int shown = 0;
		press(key::Select); tap(240, 156); CHECK(app->focus == (start ? 2 : 1)); app->helpOpen(0, 0); int t = 0, e = 0, n = 0;
		while (n++ < pages + 3) { // walks with NEXT, and tries SHOW ME wherever it is
			press(key::A, 12); // SHOW ME when there is one, NEXT when not
			if (!app->menuOpen || app->page != Page::Help) { shown++; wait(12); if (app->menuOpen) { press(key::B, 12); if (app->menuOpen) press(key::B, 12); } CHECK(!app->menuOpen); if (app->tab == Tab::Jam) press(key::Select, 5); press(key::Select); tap(240, 156); app->helpOpen(t, e); if (const int at = app->headChange(*before, app->proj); at >= 0) { printf("FAIL  %s changed by page %d-%d\n", app->changeName(at), t, e); bad++; *before = app->proj; } app->helpTurn(1); t = app->helpTopic < 0 ? t : app->helpTopic; e = app->helpEntry; }
			if (app->helpTopic < 0) break;
			t = app->helpTopic; e = app->helpEntry;
		}
		printf("      %d places shown\n", shown); CHECK(shown > 40); CHECK(app->helpTopic == -1); press(key::B); press(key::B, 30); CHECK(!memcmp(before->patterns, app->proj.patterns, sizeof before->patterns)); CHECK(!memcmp(static_cast<ProjectHead*>(before.get()), static_cast<ProjectHead*>(&app->proj), sizeof(ProjectHead))); press(key::Select); tap(240, 176, 60); if (app->scene != Scene::Title) { press(key::Right); press(key::A, 60); } CHECK(app->scene == Scene::Title); if (!start) tap(240, 40, 30);
	}
	audioOk = false; boot(); wait(190); tap(160, 202, 30); shot("O6-no-sound"); CHECK(app->focus == 11); audioOk = true;
	}
	if (eighth) { // --- the filter, kits, own sounds and song tools
	auto stick = [](float x, int n) { Input i; i.cx = x; while (n--) frame(i); };
	auto keep = [](const char* name) { nextName = name; press(key::Select); tap(80, 90); tap(80, 122); wait(130); press(key::B); return saved(name); };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	boot(); wait(190); tap(240, 40, 30); openDemo(1); tap(160, 229); shot("T0-drums");
	int hits = heard.drumHits[KICK]; tap(301, 198, 50); CHECK(heard.drumHits[KICK] != hits); shot("T1-breaks"); tap(240, 198); tap(240, 198); shot("T2-lofi"); tap(230, 62); shot("T3-drum-filter");
	drag(20, 210, 300, 172); wait(2); shot("T4-drum-sweep"); press(key::R); shot("T5-synth-filter"); drag(20, 175, 160, 210); drag(160, 210, 306, 180); wait(2); shot("T6-drawn"); tap(230, 91); tap(240, 121); tap(300, 151); shot("T7-knobs");
	press(key::Start, 200); shot("T8-playing"); press(key::B); tap(270, 16); 
	{ auto p = keep("SWEPT"); CHECK(p->kit == 3); CHECK(p->patterns[0].swept(0)); CHECK(p->patterns[0].swept(1)); CHECK(p->filter[1].cutoff == 5); CHECK(p->filter[1].reso > 4); CHECK(p->filter[1].bite == 10); }
	tap(90, 152); { auto p = keep("WAVY"); const int n = p->patterns[0].steps(); int up = 0, high = 0; for (int s = 1; s < n; s++) { up += p->patterns[0].sweep[1][s] > p->patterns[0].sweep[1][s - 1]; high = std::max(high, int(p->patterns[0].sweep[1][s])); } CHECK(up > 4 && up < n - 4); CHECK(high > 36); shot("T9-wave"); }
	tap(123, 152); { auto p = keep("CLEAN"); CHECK(!p->patterns[0].swept(1)); CHECK(p->patterns[0].swept(0)); } tap(242, 16); { auto p = keep("BACK"); CHECK(p->patterns[0].swept(1)); }
	tap(170, 62); shot("U0-tone");
	// a sound of my own, used in another song
	tap(74, 67, 20); shot("U1-instruments"); tap(152, 220); shot("U2-empty-bank"); nextName = "ACID WORM"; tap(48, 60, 30); shot("U3-saved"); CHECK(have("sounds.txt")); tap(52, 220, 30); shot("U4-named"); { auto p = keep("OWN"); CHECK(!strcmp(p->label[0], "ACID WORM")); }
	boot(); wait(190); tap(80, 40, 40); press(key::R); tap(160, 229); tap(74, 67, 20); tap(152, 220); shot("U5-next-song"); tap(48, 60); tap(52, 220, 30); shot("U6-in-use"); { auto p = keep("REUSED"); CHECK(!strcmp(p->label[0], "ACID WORM")); CHECK(p->filter[1].cutoff == 5); CHECK(p->filter[1].bite == 10); }
	tap(235, 40, 20); tap(152, 220); shot("U7a-adding"); tap(48, 60, 30); shot("U7-as-new-track"); { auto p = keep("ADDED"); CHECK(!strcmp(p->label[p->synths - 1], "ACID WORM")); }
	tap(74, 67, 20); press(key::Y); press(key::X); shot("U8-which"); tap(48, 60, 20); shot("U9-sure"); press(key::A); tap(260, 220); tap(48, 60, 20); press(key::Right); press(key::A, 20); shot("UA-gone"); tap(52, 220, 20); tap(9 + 4, 67); { auto p = keep("PLAIN"); CHECK(!p->label[p->synths - 1][0]); CHECK(p->filter[p->synths].cutoff == 10); }
	{ FILE* f = fopen("sd/ChipWave/sounds.txt", "wb"); fputs("junk\n1 2 3\n99 0 0 0 0 0 0 0 0 BAD\n2 2 0 4 5 0 4 8 6 GOOD ONE\n2 2 0 4 5 0 4 8 6 a very very long name for it\n2 2 0 4 5 0 4 8 6 \n", f); fclose(f); }
	boot(); wait(190); tap(80, 40, 40); press(key::R); tap(160, 229); tap(74, 67, 20); press(key::Y); shot("UB-two-good-ones"); press(key::B, 20);
	// the parts of a song
	boot(); wait(190); tap(240, 40, 30); openDemo(1); app->proj.part[0] = 0; tap(288, 229); shot("V0-song"); tap(24, 69); tap(198, 196, 20); shot("V1-part"); tap(60, 161); tap(60, 67); tap(160, 91); shot("V2-changed"); tap(60, 220); tap(260, 161); shot("V3-fill"); press(key::R); press(key::Down); press(key::Right); press(key::A); tap(160, 161); shot("V4-third"); tap(260, 220, 20); shot("V5-marks");
	{ auto p = keep("PARTS"); CHECK(p->part[0] == (PART_FADE_IN | 1 | 1 << 4)); CHECK(p->part[1] == PART_FILL); CHECK(p->part[2] & PART_FADE_OUT); }
	tap(24, 69); tap(84, 196); carry(24, 69, 24 + 36 * 3, 69); shot("V6-moved"); { auto p = keep("MOVED"); CHECK(p->part[0] == (PART_FADE_IN | 1 | 1 << 4)); CHECK(p->part[3] == p->part[0]); CHECK(p->part[1] == PART_FILL); }
	tap(24, 69); tap(275, 196, 60); CHECK(heard.song); shot("V7-play"); press(key::B);
	// a sweep played in JAM, and recorded
	boot(); wait(190); tap(240, 40, 30); openDemo(1); press(key::R); tap(32, 229); stick(-0.6f, 20); shot("W0-live"); wait(5); press(key::Start, 2); while (heard.lead) frame(); wait(20); stick(-1, 30); stick(-0.5f, 40); wait(10); press(key::Start, 10); shot("W1-got-it"); tap(96, 229); { auto p = keep("LIVE"); int n = 0; for (int s = 0; s < p->patterns[0].steps(); s++) n += p->patterns[0].sweep[1][s] != 0; printf("      %d steps swept\n", n); CHECK(n > 5 && n < 16); } tap(160, 229); tap(230, 62); shot("W2-in-the-lane"); tap(242, 16); { auto p = keep("UNLIVE"); CHECK(!p->patterns[0].swept(1)); }
	}
	if (fifth) {
	auto down = [](uint32_t k) { Input i; i.down = i.repeat = i.held = k; frame(i); };
	storage::writeSettings("1 0 1 1 1 1\nartist NEON FOX\nupdates 0 0 0\nversion " CHIPWAVE_VERSION "\n");
	{ // an ordinary player: always a little early, never quite even. Every hit should land where it was meant.
		paint = false; srand(argc > 3 ? atoi(argv[3]) : 7); int wrong = 0, total = 0;
		for (int bpm : {argc > 3 ? atoi(argv[3]) : 120}) for (int early : {-40, -20, 0, 20, 40, 60}) {
			static char title[24]; snprintf(title, sizeof title, "P %d %d", bpm, early + 40); boot(); wait(190); nextName = title; tap(80, 40, 40); tap(300, 16); tap(80, 90); press(key::B); for (int b = 120; b != bpm; b += bpm > b ? 1 : -1) press(bpm > b ? key::PadRight : key::PadLeft, 0); tap(32, 229); press(key::Start, 2); while (heard.lead) frame();
			const double LAG = 40; /* the script itself is this late */ const int groove[] = {0, 2, 4, 6, 7, 8, 10, 12, 14, 15}; const double step = 15000.0 / bpm, t0 = 0; double now = 0; (void)t0; std::vector<std::pair<double, int>> hits;
			for (int round = 0; round < 4; round++) for (int g : groove) { double u = 0; for (int k = 0; k < 6; k++) u += rand() / double(RAND_MAX) - 0.5; if (round || g) hits.push_back({(round * 16 + g) * step - early - LAG + u * 21, round * 16 + g}); } // jitter: 15 ms on average
			size_t h = 0; now = 0; int seen[16] = {}; auto pads = std::vector<uint32_t>{key::Left, key::Down, key::Up, key::Right}; std::vector<std::vector<int>> want(4, std::vector<int>(16));
			for (; h < hits.size(); now += 1000 / 60.0) { if (hits[h].first <= now) { int round = hits[h].second / 16, s = hits[h].second % 16; want[round][s] = 1; down(pads[round]); h++; } else frame(); }
			wait(30); press(key::Start, 5); tap(50, 16); tap(300, 16); tap(80, 122); wait(130); press(key::B); auto p = saved(title); if (p->bpm != bpm) { printf("FAIL  tempo %d\n", p->bpm); bad++; } if (getenv("SHOW")) for (int r = 0; r < 4; r++) { for (int s = 0; s < 16; s++) putchar(p->patterns[0].drums[DRUM_ROWS[r]][s] ? '#' : '.'); puts(""); } int miss = 0; for (int r = 0; r < 4; r++) for (int s = 0; s < 16; s++) { bool got = p->patterns[0].drums[DRUM_ROWS[r]][s]; miss += got != bool(want[r][s]) && (early < 60 || r >= 2); total += want[r][s]; } (void)seen;
			printf("      %d BPM, %d ms early: %d of 39 off\n", bpm, early, miss); if (early == 60) CHECK(miss <= 2); /* more than half a step early at speed: learned by the third round */ else wrong += miss;
		}
		printf("      in all %d of %d\n", wrong, total); CHECK(wrong <= total / 25);
	}
	}
	printf("max draws per frame: %d\n", maxDraws); CHECK(maxDraws < 4000);
	return bad;
}

// Desktop tests for the portable core: timing, sound, editing and project file safety.
#include "../../source/core/export.h"
#include "../../source/core/transfer.h"
#include "../../source/core/update.h"
#include "../../source/core/generate.h"
#include "../../source/core/engine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <algorithm>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s  ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); puts(""); failures += !ok_; } while (0)
static int16_t buf[BLOCK * 2];
static BlockInfo bi;

struct Rig { // engine plus a project to feed it
	std::unique_ptr<Project> p{new Project};
	std::unique_ptr<Engine> e{new Engine};
	Rig() { projectNew(*p, "T"); }
	void send() { e->setHead(*p); for (int i = 0; i < MAX_PATTERNS; i++) e->setPattern(i, p->patterns[i]); }
	void run(int blocks) { while (blocks--) e->render(buf, bi); }
};
static int peakNow() { int m = 0; for (int16_t v : bi.scope) m = abs(v) > m ? abs(v) : m; return m; }

static void writeWav(const char* path, const std::vector<int16_t>& s) {
	FILE* f = fopen(path, "wb");
	uint32_t bytes = s.size() * 2;
	auto w32 = [&](uint32_t x) { fwrite(&x, 4, 1, f); };
	auto w16 = [&](uint16_t x) { fwrite(&x, 2, 1, f); };
	fwrite("RIFF", 4, 1, f); w32(36 + bytes); fwrite("WAVEfmt ", 8, 1, f);
	w32(16); w16(1); w16(2); w32(SAMPLE_RATE); w32(SAMPLE_RATE * 4); w16(4); w16(16);
	fwrite("data", 4, 1, f); w32(bytes); fwrite(s.data(), 1, bytes, f);
	fclose(f);
}
static double power(const std::vector<double>& x, double f) {
	double re = 0, im = 0;
	for (size_t i = 0; i < x.size(); i++) { double a = 2 * M_PI * f * i / SAMPLE_RATE; re += x[i] * cos(a); im += x[i] * sin(a); }
	return (re * re + im * im) / x.size() / x.size();
}
static double freq(int note) { return 440 * pow(2, (note - 69) / 12.0); }
static std::vector<double> capture(Rig& r, int skip, int blocks) {
	r.run(skip);
	std::vector<double> x;
	while (blocks--) { r.run(1); for (int k = 0; k < BLOCK; k++) x.push_back(buf[k * 2]); }
	return x;
}
static bool same(const Project& a, const Project& b) {
	std::vector<uint8_t> x(MAX_FILE_SIZE), y(MAX_FILE_SIZE);
	size_t n = projectEncode(a, x.data()), m = projectEncode(b, y.data());
	return n == m && !memcmp(x.data(), y.data(), n);
}

struct Air { std::vector<std::vector<uint8_t>> box; }; // a very bad radio: loses, repeats and reorders
struct BadPipe final : Pipe { Air *out, *in; int loss; BadPipe(Air* o, Air* i, int l) : out(o), in(i), loss(l) {}
	bool send(const void* d, int n) override { if (out->box.size() > 7) return rand() % 2; if (rand() % 100 < loss) return true; std::vector<uint8_t> v((const uint8_t*)d, (const uint8_t*)d + n); if (loss && rand() % 20 == 0) out->box.push_back(v); if (loss && rand() % 50 == 0) v[rand() % 5] ^= 1; out->box.insert(loss && rand() % 4 == 0 ? out->box.begin() : out->box.end(), v); return true; }
	int receive(void* d, int max) override { if (in->box.empty()) return 0; auto v = in->box.front(); in->box.erase(in->box.begin()); if ((int)v.size() > max) return 0; memcpy(d, v.data(), v.size()); return v.size(); } };

static uint32_t be(const uint8_t* p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
static bool keepBytes(const void* d, size_t n, void* s) { static_cast<std::string*>(s)->append((const char*)d, n); return true; }
static bool fullCard(const void*, size_t, void*) { return false; }
static void updates() {
	using namespace update; Offer o;
	CHECK(crc32(0, "123456789", 9) == 0xCBF43926, "checksums are standard CRC-32");
	CHECK(compare("0.9", "0.10") < 0 && compare("0.10", "0.10.0") == 0 && compare("0.10.1", "0.10") > 0 && compare("1.0", "0.99.99") > 0 && compare("junk", "0.1") < 0, "0.9 is older than 0.10");
	CHECK(validVersion("0.10") && validVersion("1.2.3") && !validVersion("1") && !validVersion("1.2.3.4") && !validVersion("1.") && !validVersion("") && !validVersion("../../x") && !validVersion("1.2/3") && !validVersion("9999.1"), "only real versions are accepted");
	const char* good = "CHIP WAVE UPDATE 1\nversion = 0.11\nnote = New songs\nnote = Smile \xF0\x9F\x99\x82\nfuture = thing\n3dsx = 1000 00ff00ff\ncia = 2000 deadbeef\n";
	CHECK(parse(good, o) && !strcmp(o.version, "0.11") && o.noteCount == 2 && !strcmp(o.notes[0], "NEW SONGS") && o.size[App3dsx] == 1000 && o.crc[AppCia] == 0xDEADBEEF, "a release's description is read");
	char url[160]; fileUrl(o, AppCia, url); CHECK(!strcmp(url, "https://github.com/shakyrattle/Chip-Wave/releases/download/v0.11/chipwave.cia"), "%s", url);
	CHECK(!parse("<html>Not found</html>", o) && !parse("", o) && !parse("CHIP WAVE UPDATE 12\nversion = 1.0\n", o) && !parse("CHIP WAVE UPDATE 1\nversion = 1.0/../evil\n", o) && !parse("CHIP WAVE UPDATE 1\ncia = 5 5\n", o), "anything else is refused");
	CHECK(parse("CHIP WAVE UPDATE 1\nversion = 1.0\ncia = 99999999999 1\n3dsx = -5 1\n", o) && !o.size[AppCia] && !o.size[App3dsx], "silly sizes are ignored");
	srand(4); std::string g(good); for (int i = 0; i < 100000; i++) { std::string b = g; for (int k = rand() % 6; k >= 0; k--) b[rand() % b.size()] = char(rand()); b.resize(rand() % (b.size() + 1)); if (parse(b.c_str(), o)) { bool fine = validVersion(o.version) && o.noteCount <= NOTES; if (!fine) { CHECK(false, "corrupt text got through"); break; } } }
	std::string file(5000, 0), got; for (char& c : file) c = char(rand()); o = {}; strcpy(o.version, "1.0"); o.size[App3dsx] = 5000; o.crc[App3dsx] = crc32(0, file.data(), 5000); volatile uint32_t done;
	auto feed = [&](std::string d, Sink::Write w) { got.clear(); Sink s(o, App3dsx, w, &got, &done); for (size_t i = 0; i < d.size(); i += 700) if (!s.take(d.data() + i, std::min<size_t>(700, d.size() - i))) break; return std::pair(s.complete(), s.result); };
	CHECK(feed(file, keepBytes).first && got == file, "a good download is complete");
	std::string damaged = file; damaged[9] ^= 1; CHECK(feed(damaged, keepBytes).second == Verdict::Damaged && got.size() < 5000, "a damaged one never gets its last piece");
	CHECK(!feed(file.substr(0, 4000), keepBytes).first && !feed(file + "x", keepBytes).first, "nor does one that is too short or too long"); CHECK(feed(file, fullCard).second == Verdict::WriteFailed, "a full card is noticed");
}
static int sharing() {
	updates();
	auto a = std::make_unique<Project>(), b = std::make_unique<Project>();
	auto carry = [&](const char* what, int loss) {
		int worst = 0, bad = 0;
		for (int seed = 0; seed < 12; seed++) {
			srand(seed); Air there, back; BadPipe p(&there, &back, loss), q(&back, &there, loss); auto s = std::make_unique<Transfer>(), r = std::make_unique<Transfer>();
			s->offer(*a, "NEON FOX"); r->ask("DUO"); int f = 0;
			for (; f < 60 * 120 && (s->stage() != Transfer::Stage::Done || r->stage() != Transfer::Stage::Done); f++) { if (f == 200) s->launch(); s->tick(p); r->tick(q); if (r->stage() == Transfer::Stage::Failed || s->stage() == Transfer::Stage::Failed) break; }
			bad += r->stage() != Transfer::Stage::Done || s->stage() != Transfer::Stage::Done || projectDecode(r->data(), r->size(), *b) != FileResult::Ok || !same(*a, *b) || strcmp(r->peer(), "NEON FOX") || strcmp(s->peer(), "DUO") || strcmp(r->song(), a->name);
			worst = f - 200 > worst ? f - 200 : worst;
		}
		CHECK(!bad, "%s crosses a link losing %d%% in at most %.1f s (%d of 12 failed)", what, loss, worst / 60.0, bad);
	};
	projectDemo(*a, 0); carry("a song", 0); carry("a song", 30);
	projectNew(*a, "BIGGEST"); a->patternCount = MAX_PATTERNS; a->meter = 8; while (a->synths < SYNTHS) a->addSynth(5);
	for (auto& p : a->patterns) { p.bar = 24; p.clear(4); for (auto& l : p.synth) for (int i = 0; i < MAX_NOTES; i++) l.add({uint8_t(i), uint8_t(36 + i % 60), 1, 2}); }
	carry("the biggest project", 10);
	{ projectDemo(*a, 0); Air x, y; BadPipe p(&x, &y, 0), q(&y, &x, 0); Transfer s, r; s.offer(*a, "A"); r.ask("B"); for (int i = 0; i < 60; i++) { s.tick(p); r.tick(q); } CHECK(s.stage() == Transfer::Stage::Ready && r.stage() == Transfer::Stage::Ready, "they meet and wait for the launch");
	  for (int i = 0; i < 60 * 8; i++) r.tick(q); CHECK(r.stage() == Transfer::Stage::Failed, "a friend who walks away is noticed");
	  srand(1); r.ask("B"); for (int i = 0; i < 200000; i++) { uint8_t v[1100]; int n = rand() % 80; if (rand() % 9 == 0) n = 1000 + rand() % 60; for (int k = 0; k < n; k++) v[k] = rand(); memcpy(v, "CWT\1", 4); v[4] = rand() % 5; x.box.push_back(std::vector<uint8_t>(v, v + n)); r.tick(q); y.box.clear(); if (r.stage() == Transfer::Stage::Failed || r.stage() == Transfer::Stage::Done) r.ask("B"); } CHECK(true, "200000 forged packets do no harm"); }
	// --- MIDI, read back by a small independent parser
	for (int d = 0; d < DEMOS; d++) {
		projectDemo(*a, d); size_t n = midiEncode(*a, nullptr); std::vector<uint8_t> m(n + 1, 0xAA); size_t n2 = midiEncode(*a, m.data());
		size_t at = 14; int tracks = 0, on = 0, off = 0, stuck = 0, bad = m[n] != 0xAA || n != n2 || memcmp(m.data(), "MThd", 4) || be(&m[12], 2) != 480; uint32_t longest = 0;
		while (at + 8 <= n && !bad) {
			bad += memcmp(&m[at], "MTrk", 4) != 0; size_t end = at + 8 + be(&m[at + 4], 4); at += 8; if (end > n) { bad++; break; } uint32_t t = 0; int held[16][128] = {}; bool ended = false;
			while (at < end) { uint32_t dt = 0; do dt = dt << 7 | (m[at] & 127); while (m[at++] & 128); t += dt; int s = m[at++];
				if (s == 0xFF) { int type = m[at++], len = m[at++]; ended = type == 0x2F; at += len; } else if (s >> 4 == 0xC) at++; else { int k = m[at], v = m[at + 1]; at += 2; bad += k > 127 || v > 127; if (s >> 4 == 9) { on++; held[s & 15][k]++; } else if (s >> 4 == 8) { off++; held[s & 15][k]--; } } }
			bad += at != end || !ended; tracks++; longest = t > longest ? t : longest; for (auto& c : held) for (int k : c) stuck += k != 0;
		}
		uint32_t want = a->songBars() * a->barSteps() * 120; int notes = 0; for (int i = 0; i < a->slots(); i++) { const Pattern& p = a->patterns[a->slot(i)]; for (int t = 0; t < a->synths; t++) if (a->heard(i, 1 + t)) notes += p.synth[t].count; if (a->heard(i, 0)) for (int d = 0; d < DRUMS; d++) for (int k = 0; k < p.steps(); k++) { const int h = a->drumAt(i, d, k); notes += h && !a->drum[d].mute ? hitTimes(h) : 0; } }
		CHECK(!bad && at == n && tracks == a->tracks() + 1 && on == notes && off == on && !stuck && longest == want, "%s as MIDI: %d tracks, %d notes (%d expected), %d stuck, %zu KB", a->name, tracks, on, notes, stuck, n / 1024);
	}
	{ // WAV
		projectNew(*a, "SHORT"); a->patterns[0].drums[KICK][0] = 3; a->patterns[0].synth[0].add({0, 69, 16, 2}); auto w = std::make_unique<WavExport>(); CHECK(w->begin(*a), "export starts");
		int16_t o[BLOCK * 2]; uint32_t blocks = 0; int loud = 0, last = 0; while (w->render(o)) { blocks++; last = 0; for (int16_t v : o) { loud = abs(v) > loud ? abs(v) : loud; last = abs(v) > last ? abs(v) : last; } }
		uint8_t h[44]; WavExport::header(blocks, h); double sec = blocks * double(BLOCK) / SAMPLE_RATE;
		CHECK(sec > 3.4 && sec < 3.6 && loud > 5000 && last < 40 && abs(int(blocks) - int(WavExport::expectedBlocks(*a))) < 3, "a 2 second song makes a %.2f s WAV that fades out", sec);
		CHECK(!memcmp(h, "RIFF", 4) && h[22] == 2 && (h[24] | h[25] << 8) == 22050 && uint32_t(h[40] | h[41] << 8 | h[42] << 16) == blocks * 1024, "with a correct header");
	}
	return failures != 0;
}
static int generators() {
	{ // chord generator: every key, meter and option gives playable notes that belong together
		auto p = std::make_unique<Project>(); projectNew(*p, "GEN"); auto pat = std::make_unique<Pattern>();
		int made = 0, range = 0, overlap = 0, outside = 0, empty = 0, late = 0, leap = 0, same = 0, uneven = 0, badLock = 0;
		for (int m = 0; m < METERS; m++) for (int sc = 0; sc < SCALES; sc++) 
		for (int mood = 0; mood < MOODS; mood++) for (int rh = 0; rh < RHYTHMS; rh++) for (int v : {1, 3, 4}) for (int per = 1; per <= 2; per++) {
			p->meter = m; p->scale = sc; p->root = made % 12;
			ChordGen g; g.mood = mood; g.rhythm = rh; g.voices = v; g.perBar = per; g.speed = 1 << made / 5 % 3; g.useKey(*p);
			uint8_t was[4]; memcpy(was, g.degree, 4); g.roll(made * 7 + 1); same += !memcmp(was, g.degree, 4);
			pat->bar = p->barSteps(); pat->clear(1 + made % 4); g.apply(*pat, 2, *p); made++;
			const NoteList& l = pat->synth[2]; empty += !l.count; bool first = false;
			for (int i = 0; i < l.count; i++) { const Note& n = l.notes[i];
				range += n.pitch < NOTE_MIN || n.pitch > NOTE_MAX || !n.len || n.start + n.len > pat->steps(); first |= n.start < p->barSteps() / 2;
				outside += !(SCALE[g.scale].notes >> ((n.pitch - g.root + 120) % 12) & 1);
				for (int j = i + 1; j < l.count; j++) { const Note& o = l.notes[j]; overlap += o.pitch == n.pitch && o.start < n.start + n.len && n.start < o.start + o.len; } }
			std::vector<bool> on(MAX_STEPS); for (int i = 0; i < l.count; i++) on[l.notes[i].start] = true;
			for (int s = 0; s < pat->steps(); s++) uneven += rh != 11 && on[s] != on[s % pat->bar]; // no bar runs out of notes
			{ ChordGen k = g; k.locked = made % 16; k.roll(made); int moved = 0; for (int c = 0; c < 4; c++) { moved += k.degree[c] != g.degree[c]; badLock += (k.locked >> c & 1) && k.degree[c] != g.degree[c]; } badLock += k.locked != 15 && !moved;
			  k = g; k.rollOne(made % 4, made); for (int c = 0; c < 4; c++) badLock += (k.degree[c] != g.degree[c]) != (c == made % 4); }
			late += !first; uint8_t c[4][4]; g.voice(60, c);
			if (v > 1) for (int k = 1; k < 4; k++) { int move = 0; for (int i = 0; i < v; i++) move += c[k][i] - c[k - 1][i]; leap += abs(move) > 7 * v; }
		}
		CHECK(!range && !overlap && !outside && !empty && !late && !leap && !same && !uneven && !badLock, "%d chord progressions: %d out of range, %d overlaps, %d off key, %d empty, %d late, %d leaps, %d repeats, %d uneven, %d lock or re-roll mistakes", made, range, overlap, outside, empty, late, leap, same, uneven, badLock);
		pat->bar = 16; pat->clear(1); pat->drums[KICK][3] = 2; p->meter = 2; ChordGen g; pat->setBars(4); g.apply(*pat, 0, *p);
		CHECK(pat->bars == 4 && pat->drums[KICK][3] == 2 && pat->drums[KICK][51] == 2, "one bar grows to four and the drums repeat along");
		pat->setBars(2); CHECK(pat->bars == 2 && pat->drums[KICK][19] == 2 && !pat->drums[KICK][35], "and shrinks again, cutting only the end");
		for (int i = 0; i < pat->synth[0].count; i++) CHECK(pat->synth[0].notes[i].start + pat->synth[0].notes[i].len <= 32, "chord note %d stays inside two bars", i);
	}
	{ // variations: every demo track in every pattern, as a whole and in part
		auto p = std::make_unique<Project>(); auto v = std::make_unique<Pattern>(), w = std::make_unique<Pattern>();
		int made = 0, same = 0, range = 0, overlap = 0, outside = 0, key = 0, differs = 0, tail = 0, anchors = 0, few = 0, touched[3] = {};
		for (int demo = 0; demo < DEMOS; demo++) {
			projectDemo(*p, demo);
			for (int i = 0; i < p->patternCount; i++) for (int t = 0; t < p->tracks(); t++) for (int k = 0; k < 6; k++) {
				const Pattern& o = p->patterns[i]; Variation x; x.amount = k % 3; x.seed = 40 + k + i * 7; x.whole = k < 3;
				int there = 0, marked = 0;
				if (t) { for (int n = 0; n < o.synth[t - 1].count; n++) { there++; marked += x.note[n] = o.synth[t - 1].notes[n].start < o.bar; } }
				else for (int d = 0; d < DRUMS; d++) for (int s = 0; s < o.steps(); s++) if (o.drums[d][s]) { there++; marked += x.hit[d][s] = s < o.bar; }
				*v = o; *w = o; const bool did = x.apply(*v, *p, t); x.apply(*w, *p, t); differs += memcmp(v.get(), w.get(), sizeof *v) != 0;
				if (!(x.whole ? there : marked)) { few += did || memcmp(v.get(), &o, sizeof o); continue; }
				made++; same += !memcmp(v.get(), &o, sizeof o);
				for (int q = 0; q < TRACKS; q++) if (q != t) outside += q ? memcmp(&v->synth[q - 1], &o.synth[q - 1], sizeof(NoteList)) != 0 : memcmp(v->drums, o.drums, sizeof o.drums) != 0;
				if (!t) {
					for (int s = 0; s < o.steps(); s++) { if (s % o.bar == 0 && o.drums[KICK][s]) anchors += v->drums[KICK][s] == 0; for (int d = 0; d < DRUMS; d++) { touched[k % 3] += x.whole && v->drums[d][s] != o.drums[d][s]; if (!x.whole && s >= o.bar + 3) outside += v->drums[d][s] != o.drums[d][s]; range += hitTimes(v->drums[d][s]) > ROLL_MAX || (v->drums[d][s] && !hitLevel(v->drums[d][s])); } }
					for (int d = 0; d < DRUMS; d++) for (int s = o.steps(); s < MAX_STEPS; s++) tail += v->drums[d][s] != o.drums[d][s];
					continue;
				}
				const NoteList &l = v->synth[t - 1], &b = o.synth[t - 1]; bool inKey = p->scale != 0; for (int n = 0; n < b.count; n++) inKey &= p->inScale(b.notes[n].pitch);
				range += l.count > MAX_NOTES || !l.count;
				for (int n = 0; n < l.count; n++) { const Note& a = l.notes[n]; range += a.pitch < NOTE_MIN || a.pitch > NOTE_MAX || !a.len || a.start + a.len > o.steps() || !a.level; key += inKey && !p->inScale(a.pitch);
					for (int m = n + 1; m < l.count; m++) overlap += l.notes[m].pitch == a.pitch && l.notes[m].start < a.start + a.len && a.start < l.notes[m].start + l.notes[m].len; }
			}
		}
		CHECK(made > 1000 && same * 20 < made && !range && !overlap && !outside && !key && !differs && !tail && !anchors && !few, "%d variations: %d unchanged, %d out of range, %d overlaps, %d changes elsewhere, %d out of key, %d not repeatable, %d after the end, %d lost downbeats, %d from nothing", made, same, range, overlap, outside, key, differs, tail, anchors, few);
		CHECK(touched[0] < touched[1] && touched[1] < touched[2], "more change is more change: %d, %d, %d", touched[0], touched[1], touched[2]);
	}
	{ // beat generator
		auto p = std::make_unique<Project>(); projectNew(*p, "GEN"); auto a = std::make_unique<Pattern>(), b = std::make_unique<Pattern>();
		int made = 0, silent = 0, bad = 0, differs = 0, thin = 0, stuck = 0;
		for (int m = 0; m < METERS; m++) for (int st = 0; st < STYLES; st++) for (int bars = 1; bars <= 4; bars++) {
			p->meter = m; int hits[2] = {}, changed = 0;
			for (int e = 0; e <= 10; e += 5) for (int seed = 1; seed < 9; seed++) {
				DrumGen g; g.style = st; g.energy = e; g.seed = seed; g.fill = seed & 1;
				a->bar = b->bar = p->barSteps(); a->clear(bars); b->clear(bars); g.apply(*a, *p); g.apply(*b, *p); made++;
				differs += memcmp(a->drums, b->drums, sizeof a->drums) != 0; silent += !a->drums[KICK][0];
				g.seed += 100; g.apply(*b, *p); changed += memcmp(a->drums, b->drums, sizeof a->drums) != 0;
				for (int d = 0; d < DRUMS; d++) for (int s = 0; s < MAX_STEPS; s++) { bad += a->drums[d][s] > LEVEL_LOUD || (s >= a->steps() && a->drums[d][s]); if (e != 5) hits[e / 10] += a->drums[d][s] != 0; }
			}
			thin += hits[1] <= hits[0]; stuck += !changed;
		}
		CHECK(!silent && !bad && !differs && !thin && !stuck, "%d beats: %d without a downbeat, %d bad steps, %d not repeatable, %d where energy adds nothing, %d where rolling changes nothing", made, silent, bad, differs, thin, stuck);
	}
	return failures != 0;
}

int main(int argc, char** argv) {
	if (argc > 2 && !strcmp(argv[2], "--sharing")) return sharing();
	if (argc > 2 && !strcmp(argv[2], "--generators")) return generators(); // on its own, so run.sh can do it alongside
	const char* outDir = argc > 1 ? argv[1] : ".";

	if (argc > 3 && !strcmp(argv[2], "--tempo")) { // ten minutes at one awkward tempo; run.sh starts several at once
		int bpm = atoi(argv[3]), swing = argc > 4 ? atoi(argv[4]) : 0;
		Rig r; r.p->bpm = bpm; r.p->swing = swing; r.p->patterns[0].clear(4);
		for (auto& s : r.p->patterns[0].drums[HAT]) s = LEVEL_MID;
		r.send(); r.e->command({Command::PlayPattern, 0});
		uint32_t total = 0; uint8_t last = 0; long blocks = 600L * SAMPLE_RATE / BLOCK;
		for (long i = 0; i < blocks; i++) { r.run(1); total += uint8_t(bi.drumHits[HAT] - last); last = bi.drumHits[HAT]; }
		long expect = (long)floor(double(blocks) * BLOCK / SAMPLE_RATE * bpm * 4 / 60 - 1e-9) + 1;
		CHECK(labs((long)total - expect) <= (swing ? 1 : 0), "%3d BPM, swing %d: %u steps in 10 min (expected %ld)", bpm, swing, total, expect);
		return failures;
	}
	{ // pattern switching, pause, stop
		Rig r; projectDemo(*r.p, 0); r.send(); r.e->command({Command::PlayPattern, 1}); r.run(20);
		r.e->command({Command::SetPattern, 2}); r.p->bpm = 180; r.send();
		int prev = bi.step, switched = -1, lastOld = 0;
		for (int i = 0; i < 400 && switched < 0; i++) { r.run(1); if (bi.pattern == 2) switched = bi.step; else lastOld = prev = bi.step; }
		CHECK(switched == 0 && lastOld == 15, "queued pattern starts at the next bar line, not after all 4 bars");
		r.e->command({Command::TogglePause}); r.run(1); int at = bi.step; r.run(50);
		CHECK(bi.state == Play::Paused && bi.step == at, "pause holds position");
		r.e->command({Command::TogglePause}); r.run(30); CHECK(bi.state == Play::Playing && bi.step != at, "and resumes");
		r.e->command({Command::Stop}); r.run(1); CHECK(bi.state == Play::Stopped && bi.step == 0, "stop resets position");
		r.run(500); CHECK(peakNow() == 0, "output decays to true silence after stop (%d)", peakNow());
	}
	{ // song order, seeking and ending
		Rig r; r.p->patternCount = 3; r.p->bpm = 180; r.p->patterns[1].clear(2);
		const uint8_t order[] = {2, 0, 1, 0}; memcpy(r.p->song, order, 4); r.p->songLen = 4; r.send();
		r.e->command({Command::PlaySong, 0, 0}); std::vector<int> heard; uint8_t fin = bi.finished; int slot = -1;
		r.run(1); fin = bi.finished; int blocks = 1;
		while (bi.state == Play::Playing && blocks < 9999) { if (bi.slot != slot) { slot = bi.slot; heard.push_back(bi.pattern); } r.run(1); blocks++; }
		CHECK(heard == (std::vector<int>{2, 0, 1, 0}), "song plays its patterns in order");
		CHECK(uint8_t(bi.finished - fin) == 1, "song reports its end once");
		double secs = blocks * double(BLOCK) / SAMPLE_RATE, want = r.p->songBars() * 240.0 / 180;
		CHECK(fabs(secs - want) < 0.03, "song lasts %.2f s (expected %.2f)", secs, want);
		r.e->command({Command::PlaySong, 2, 1}); r.run(1); CHECK(bi.slot == 2 && bi.pattern == 1, "seek starts at the chosen part");
		r.run(600); CHECK(bi.state == Play::Playing, "looping song keeps going");
		r.p->patternCount = 1; r.p->songLen = 0; r.send(); r.run(400); CHECK(bi.pattern == 0, "survives patterns vanishing mid-play");
	}
	for (int w = 0; w < WAVE_COUNT; w++) { // pitch
		if (w == WAVE_NOISE) continue;
		for (int n : {40, 69, 95}) {
			Rig r; r.p->synth[0] = {0, uint8_t(w), 0, 10, 0, 0}; r.send(); r.e->command({Command::HitNote, 0, uint8_t(n), LEVEL_LOUD});
			auto x = capture(r, 3, 24); double best = 0, bc = 0;
			for (double c = -80; c <= 80; c += 2) { double m = power(x, freq(n) * pow(2, c / 1200)); if (m > best) { best = m; bc = c; } }
			CHECK(fabs(bc) <= 8, "wave %d note %d is %+.0f cents off", w, n, bc);
		}
	}
	{ // polyphony: every chord tone present, and far louder than a tone that isn't in it
		Rig r; r.p->synth[1] = {1, WAVE_SOFT, 0, 5, 0, 0}; Pattern& p = r.p->patterns[0];
		for (uint8_t n : {57, 60, 64, 67}) p.synth[1].add({0, n, 16, LEVEL_LOUD});
		r.send(); r.e->command({Command::PlayPattern, 0}); auto x = capture(r, 4, 60);
		double least = 1e18; for (int n : {57, 60, 64, 67}) least = fmin(least, power(x, freq(n)));
		double wrong = fmax(power(x, freq(58)), power(x, freq(62)));
		CHECK(least > wrong * 50, "four-note chord sounds all four notes at once (%.0fx above the rest)", least / wrong);
	}
	{ // too many notes: steals voices quietly instead of breaking
		Rig r; Pattern& p = r.p->patterns[0];
		while (r.p->synths < SYNTHS) r.p->addSynth(r.p->synths); for (int t = 0; t < SYNTHS; t++) for (int n = 0; n < 30; n++) p.synth[t].add({uint8_t(n % 16), uint8_t(40 + n), 16, LEVEL_LOUD});
		r.send(); r.e->command({Command::PlayPattern, 0}); int peak = 0;
		for (int i = 0; i < 800; i++) { r.run(1); int m = peakNow(); if (m > peak) peak = m; }
		CHECK(peak > 5000 && peak <= 32000, "240 overlapping notes on 8 instruments stay within range (peak %d)", peak);
	}
	{ // mixer
		Rig r; projectDemo(*r.p, 0); r.p->mix[T_LEAD].solo = 1; r.send(); r.e->command({Command::PlayPattern, 2}); r.run(100);
		CHECK(bi.level[T_LEAD] > 0 && !bi.level[T_DRUMS] && !bi.level[T_BASS], "solo silences the other tracks");
		r.p->mix[T_LEAD].pan = 0; for (auto& c : r.p->mix) c.echo = 0; r.send(); r.run(300); int l = 0, rr = 0;
		for (int i = 0; i < 40; i++) { r.run(1); for (int k = 0; k < BLOCK; k++) { l += abs(buf[k * 2]); rr += abs(buf[k * 2 + 1]); } }
		CHECK(l > 1000 && rr < l / 50, "pan moves a track to one side");
	}
	{ // looping one song: the restart lands exactly on the beat, with no silence and no "finished"
		Rig r; r.p->bpm = 97; r.p->patterns[0].drums[KICK][0] = LEVEL_LOUD; r.send();
		r.e->command({Command::PlaySong, 0, 0}); r.e->command({Command::SetLoop, 1}); r.run(1);
		uint8_t fin = bi.finished, last = bi.drumHits[KICK]; std::vector<int> at; bool played = true;
		for (int i = 1; at.size() < 20; i++) { r.run(1); played &= bi.state == Play::Playing; if (bi.drumHits[KICK] != last) { last = bi.drumHits[KICK]; at.push_back(i); } }
		double bar = 240.0 / 97 * SAMPLE_RATE / BLOCK, worst = 0; for (size_t i = 0; i < at.size(); i++) worst = fmax(worst, fabs(at[i] - bar * (i + 1)));
		CHECK(played && bi.finished == fin && worst <= 1.0, "a looped song restarts on time, 20 times over (worst %.2f blocks)", worst);
		r.e->command({Command::SetLoop, 0}); r.run(300); CHECK(uint8_t(bi.finished - fin) == 1, "and ends normally once looping is turned off");
	}
	{ // swing: the off-beat is late, the beat is not
		for (int wide = 0; wide < 2; wide++) {
			Rig r; r.p->bpm = 60; r.p->swing = 10; r.p->swingWide = wide; for (int s = 0; s < 16; s += 1 + wide) r.p->patterns[0].drums[HAT][s] = LEVEL_LOUD; r.send();
			r.e->command({Command::PlayPattern, 0}); std::vector<int> at; uint8_t last = 0; for (int i = 0; at.size() < 5; i++) { r.run(1); if (bi.drumHits[HAT] != last) { last = bi.drumHits[HAT]; at.push_back(i); } }
			double pair = 2.0 * (1 + wide) * SAMPLE_RATE / 4 / BLOCK; CHECK(fabs(at[1] - pair * .75) <= 1.01 && fabs(at[2] - pair) <= 1.01 && fabs(at[4] - 2 * pair) <= 1.01, "full swing on %s puts the off-beat at 75%%", wide ? "8ths" : "16ths");
		}
	}
	for (int m = 0; m < METERS; m++) { // every time signature, with swing, keeps its bar length
		Rig r; r.p->meter = m; r.p->bpm = 120; r.p->swing = 7; r.p->swingWide = m & 1; int bar = r.p->barSteps(); for (auto& p : r.p->patterns) { p.bar = bar; p.clear(2); }
		r.p->patterns[0].drums[KICK][0] = LEVEL_LOUD; r.send(); r.e->command({Command::PlayPattern, 0}); r.run(1); uint8_t last = bi.drumHits[KICK]; int at = 0, hits = 0, i = 0;
		while (hits < 10) { r.run(1); i++; if (bi.drumHits[KICK] != last) { last = bi.drumHits[KICK]; hits++; at = i; } }
		double want = 10.0 * 2 * bar * SAMPLE_RATE / 8 / BLOCK; CHECK(fabs(at - want) <= 1.01, "%d/%d: %d steps a bar, 20 bars take %.0f blocks (expected %.0f)", METER[m].beats, METER[m].unit, bar, double(at), want);
	}
	{ // vibrato wobbles around the note, not away from it
		Rig r; r.p->synth[0] = {0, WAVE_SOFT, 0, 10, 0, 10}; r.p->patterns[0].clear(4); r.p->patterns[0].synth[0].add({0, 69, 64, LEVEL_LOUD}); r.send(); r.e->command({Command::PlayPattern, 0});
		auto x = capture(r, 100, 150); double c = 0; for (size_t i = 1; i < x.size(); i++) c += x[i - 1] < 0 && x[i] >= 0; c *= double(SAMPLE_RATE) / x.size(); CHECK(fabs(c - 440) < 6, "vibrato averages %.1f Hz on A4", c);
	}
	for (int d = 0; d < DEMOS; d++) { // demos, rendered in full
		Rig r; projectDemo(*r.p, d); r.send(); std::vector<int16_t> all; r.e->command({Command::PlaySong, 0, 0}); r.run(1);
		int peak = 0, hot = 0; double sq = 0;
		while (bi.state == Play::Playing) { all.insert(all.end(), buf, buf + BLOCK * 2); r.run(1); }
		for (int i = 0; i < 100; i++) { all.insert(all.end(), buf, buf + BLOCK * 2); r.run(1); }
		for (int16_t v : all) { peak = abs(v) > peak ? abs(v) : peak; hot += abs(v) > 31900; sq += double(v) * v; }
		double rms = 20 * log10(sqrt(sq / all.size()) / 32768), pct = 100.0 * hot / all.size();
		CHECK(peak < 32001 && rms > -26 && rms < -9 && pct < 0.5, "%s: %.0f s, peak %d, RMS %.1f dBFS, %.2f%% at the limit", DEMO_NAME[d], all.size() / 2.0 / SAMPLE_RATE, peak, rms, pct);
		char path[512]; snprintf(path, sizeof path, "%s/demo%d.wav", outDir, d + 1); writeWav(path, all);
	}
	for (int d = 0; d < DRUMS; d++) {
		Rig r; r.send(); r.run(10); r.e->command({Command::HitDrum, uint8_t(d), LEVEL_LOUD}); int peak = 0, len = 0;
		for (int i = 0; i < 300; i++) { r.run(1); int m = peakNow(); peak = m > peak ? m : peak; if (m > 300) len = i + 1; }
		CHECK(peak > 2500, "drum %d: peak %5d, audible %4.0f ms", d, peak, len * 1000.0 * BLOCK / SAMPLE_RATE);
	}
	{ // note editing rules
		auto l = std::make_unique<NoteList>(); l->count = 0;
		l->add({0, 60, 8, 2}); l->add({4, 60, 4, 2}); CHECK(l->count == 2 && l->notes[0].len == 4, "a new note trims the one it lands on");
		l->add({0, 60, 16, 2}); CHECK(l->count == 1, "a longer note replaces the ones it covers");
		l->add({0, 64, 16, 2}); CHECK(l->count == 2, "different pitches stack");
		auto p = std::make_unique<Pattern>(); p->bar = 16; p->clear(1); p->drums[0][3] = 2; p->synth[0].add({8, 60, 8, 2}); p->bars = 2; p->copyBar(0, 1);
		CHECK(p->drums[0][19] == 2 && p->synth[0].at(24, 60) >= 0, "adding a bar copies the last one");
		p->synth[0].add({14, 70, 6, 2}); p->removeLastBar(); CHECK(p->synth[0].count == 2 && p->synth[0].notes[1].len == 2, "removing a bar trims notes that crossed into it");
		Rig r; r.p->patternCount = 4; const uint8_t o[] = {0, 2, 3, 2, 1}; memcpy(r.p->song, o, 5); r.p->songLen = 5; r.p->deletePattern(2);
		{ // time signature: 4/4 -> 3/4 -> back, converted from the same original
			auto q = std::make_unique<Pattern>(), o = std::make_unique<Pattern>(); o->bar = 16; o->clear(2); o->drums[0][16] = o->drums[0][27] = o->drums[0][30] = 2; o->synth[7].add({0, 60, 16, 2}); o->synth[7].add({14, 62, 6, 2}); o->synth[7].add({18, 64, 2, 2});
			q->rebar(*o, 12); CHECK(q->bars == 2 && q->steps() == 24 && q->drums[0][12] && q->drums[0][23] && q->synth[7].count == 2 && q->synth[7].at(11, 60) >= 0 && q->synth[7].at(12, 60) < 0 && q->synth[7].at(14, 64) >= 0, "changing to 3/4 keeps each bar's downbeat");
			q->rebar(*o, 16); CHECK(!memcmp(q.get(), o.get(), sizeof *o), "and going back restores everything");
		}
		{ // keys
			ProjectHead& h = *r.p; h.root = 9; h.scale = 2; bool ok = h.inScale(60) && !h.inScale(61) && h.inScale(69) && !h.inScale(68); CHECK(ok && h.scaleMove(57, 2) == 60 && h.scaleMove(57, 4) == 64 && h.scaleMove(57, -1) == 55, "A minor contains the right notes");
			CHECK(h.scaleMove(94, 50) <= NOTE_MAX && h.scaleMove(37, -50) >= NOTE_MIN, "and never leaves the keyboard"); h.scale = 0; CHECK(h.inScale(61) && h.scaleMove(60, 1) == 61, "no key allows every note");
		}
		{ // tracks
			auto t = std::make_unique<Project>(); projectDemo(*t, DEMOS - 1); int bells = t->patterns[0].synth[4].count, harp = t->synth[3].kind; t->mix[3].solo = 1; t->removeSynth(2);
			CHECK(t->synths == 4 && t->synth[2].kind == harp && t->patterns[0].synth[3].count == bells && t->audible(T_DRUMS), "removing an instrument moves the others up and drops its solo"); while (t->synths > 1) t->removeSynth(0); t->removeSynth(0); CHECK(t->synths == 1, "the last instrument stays");
		}
		CHECK(r.p->songLen == 3 && r.p->song[1] == 2 && r.p->song[2] == 1, "deleting a pattern renumbers the song");
	}
	{ // removing a bar from the middle
		auto p = std::make_unique<Pattern>(); p->bar = 12; p->clear(3); p->drums[ZAP][0] = 1; p->drums[ZAP][12] = 2; p->drums[ZAP][24] = 3; auto& s = p->synth[7];
		s.add({4, 60, 4, 2}); s.add({10, 62, 6, 2}); s.add({8, 64, 20, 2}); s.add({13, 65, 2, 2}); s.add({26, 67, 5, 2}); p->removeBar(1);
		CHECK(p->bars == 2 && p->drums[ZAP][0] == 1 && p->drums[ZAP][12] == 3 && !p->drums[ZAP][24], "removing the middle bar closes the gap");
		CHECK(s.count == 4 && s.notes[s.at(4, 60)].len == 4 && s.notes[s.at(10, 62)].len == 2 && s.notes[s.at(8, 64)].len == 8 && s.at(13, 65) < 0 && s.at(14, 67) >= 0, "with notes shortened or moved to match");
		p->removeBar(0); p->removeBar(0); CHECK(p->bars == 1 && p->drums[ZAP][0] == 3, "and the last bar can't be removed");
	}
	{ // hats: the open one is bright and rings, the closed one is short and cuts it off
		auto bright = [](Rig& r, int skip) { auto x = capture(r, skip, 4); double hi = 0, all = 1e-12; for (size_t i = 2; i < x.size(); i++) { double h = x[i] - 2 * x[i - 1] + x[i - 2]; hi += h * h; all += x[i] * x[i]; } return hi / all; };
		Rig r; r.send(); r.run(10); r.e->command({Command::HitDrum, OPEN_HAT, 3}); r.run(1); int start = peakNow(); double b = bright(r, 0); r.run(8); int later = peakNow();
		CHECK(b > 8 && later > start / 4, "open hat is bright (%.1f of 16) and still ringing after 150 ms (%d of %d)", b, later, start);
		r.e->command({Command::HitDrum, HAT, 3}); r.run(12); CHECK(peakNow() < later / 4, "closed hat chokes the open one");
	}
	{ // octave shift and transpose
		auto a = std::make_unique<Project>(), b = std::make_unique<Project>(); int wrong = 0, key = 0, drums = 0, range = 0, lost = 0;
		for (int d = 0; d < DEMOS; d++) for (int by = -12; by <= 12; by++) {
			projectDemo(*a, d); projectDemo(*b, d); uint32_t jumped = b->transpose(a->patterns, a->root, by);
			key += b->root != (a->scale ? (a->root + by + 12) % 12 : a->root); // LUCKY SEVENS has no key
			for (int i = 0; i < a->patternCount; i++) { drums += memcmp(a->patterns[i].drums, b->patterns[i].drums, sizeof a->patterns[i].drums) != 0;
				for (int t = 0; t < a->synths; t++) { const NoteList &x = a->patterns[i].synth[t], &y = b->patterns[i].synth[t]; lost += x.count != y.count;
					for (int k = 0; k < x.count && k < y.count; k++) { int move = y.notes[k].pitch - x.notes[k].pitch - by; wrong += move % 12 != 0 || (move && !(jumped >> t & 1)) || x.notes[k].start != y.notes[k].start; range += y.notes[k].pitch < NOTE_MIN || y.notes[k].pitch > NOTE_MAX || !b->inScale(y.notes[k].pitch) != !a->inScale(x.notes[k].pitch); } } }
			b->transpose(a->patterns, a->root, 0); wrong += !same(*a, *b);
		}
		CHECK(!wrong && !key && !drums && !range && !lost, "transposing %d demos by -12..12: %d wrong, %d keys, %d drums, %d out of range or key, %d lost notes", DEMOS, wrong, key, drums, range, lost);
		projectNew(*a, "WIDE"); for (int n = NOTE_MIN; n <= NOTE_MAX; n++) a->patterns[0].synth[0].add({uint8_t((n - NOTE_MIN) % 16), uint8_t(n), 1, 2});
		*b = *a; CHECK(b->transpose(a->patterns, 0, 5) == 1 && b->patterns[0].synth[0].count > 50, "even a track using every note survives"); for (int k = 0; k < b->patterns[0].synth[0].count; k++) range += b->patterns[0].synth[0].notes[k].pitch > NOTE_MAX; CHECK(!range, "and stays in range");
		projectDemo(*a, 0); *b = *a; CHECK(a->shiftOctave(1, 1) && !same(*a, *b) && a->shiftOctave(1, -1) && same(*a, *b), "octave up and back down is exact");
		CHECK(!a->shiftOctave(2, -1) && same(*a, *b), "a bass that can't go lower is left alone");
		for (int d = 0; d < DEMOS; d++) { projectDemo(*a, d); int off = 0, notes = 0, full = 0; for (int i = 0; i < a->patternCount; i++) for (int t = 0; t < a->synths; t++) { full += a->patterns[i].synth[t].count >= MAX_NOTES; for (int k = 0; k < a->patterns[i].synth[t].count; k++) { notes++; off += !a->inScale(a->patterns[i].synth[t].notes[k].pitch); } }
			CHECK(!off && !full && notes > 200, "%s: %d notes, %d outside its key", a->name, notes, off); }
	}
	{ // echo and slides
		Rig r; for (auto& c : r.p->mix) c.pan = PAN_CENTRE; r.p->mix[0].echo = 8; r.p->echoTime = 2; r.p->echoFade = 5; r.send(); r.run(60); r.e->command({Command::HitDrum, RIM, 3});
		std::vector<int> L, R; for (int b = 0; b < 200; b++) { r.run(1); for (int k = 0; k < BLOCK; k++) { L.push_back(abs(buf[k * 2])); R.push_back(abs(buf[k * 2 + 1])); } }
		auto at = [&](std::vector<int>& x, int n) { int c = n * SAMPLE_RATE / 4, m = 0; for (int i = c - 40; i < c + 1200; i++) if (i >= 0) m = std::max(m, x[i]); return m; };
		int before = 0; for (int i = SAMPLE_RATE / 4 - 1500; i < SAMPLE_RATE / 4 - 60; i++) before = std::max(before, L[i]);
		CHECK(at(L, 1) > 1000 && before < at(L, 1) / 8, "an echo comes back after exactly two steps (%d, %d just before)", at(L, 1), before);
		CHECK(at(L, 1) > at(R, 1) * 2 && at(R, 2) > at(L, 2) * 2 && at(L, 1) > at(R, 2) && at(R, 2) > at(L, 3) && at(L, 3) > at(R, 4), "and bounces between the sides, fading: %d %d %d %d", at(L, 1), at(R, 2), at(L, 3), at(R, 4));
		r.run(2000); CHECK(peakNow() == 0, "until there is true silence");
		projectDemo(*r.p, 4); for (auto& c : r.p->mix) c.echo = 10; r.p->echoFade = 10; r.p->echoTime = 1; r.send(); r.e->command({Command::PlaySong, 0, 1}); int peak = 0; for (int i = 0; i < 6000; i++) { r.run(1); peak = std::max(peak, peakNow()); if (i % 200 == 0) { r.p->bpm = 60 + rand() % 121; r.p->echoTime = 1 + rand() % 4; r.e->setHead(*r.p); } }
		r.e->command({Command::Stop}); int blocks = 0; while (blocks < 9000) { r.run(1); blocks++; if (!peakNow()) break; } CHECK(peak < 32001 && blocks < 9000, "everything at full echo stays in range and dies away in %.0f s", blocks * double(BLOCK) / SAMPLE_RATE);
	}
	{
		auto pitchAt = [](const std::vector<double>& x, size_t from, size_t n) { int c = 0; size_t first = 0, last = 0; for (size_t i = from + 1; i < from + n; i++) if (x[i - 1] < 0 && x[i] >= 0) { if (!c++) first = i; last = i; } return c > 1 ? (c - 1) * double(SAMPLE_RATE) / (last - first) : 0; };
		for (bool on : {false, true}) {
			Rig r; r.p->synth[0] = {0, WAVE_SOFT, 0, 2, 0, 0}; auto& l = r.p->patterns[0].synth[0]; l.add({0, 57, 8, 2}); l.add({8, 69, 8, 2}); l.notes[0].slide = l.notes[1].slide = on; r.send(); r.e->command({Command::PlayPattern, 0});
			auto x = capture(r, 0, 170); const size_t half = SAMPLE_RATE; double a = pitchAt(x, 2000, 4000), early = pitchAt(x, half + 100, 700), late = pitchAt(x, half + 4000, 5000); int jump = 0; for (size_t i = half - 300; i < half + 2000; i++) jump = std::max(jump, int(fabs(x[i] - x[i - 1])));
			CHECK(fabs(a - 220) < 3 && fabs(late - 440) < 4 && (on ? early > 215 && early < 330 : early > 425), "a note %s: %.0f Hz, %.0f as the next starts, %.0f in the end", on ? "that slides" : "that doesn't slide", a, early, late);
		}
		Rig r; r.p->synth[0] = {0, WAVE_SOFT, 2, 2, 0, 0}; r.send(); r.run(2); r.e->command({Command::HoldNote, 0, 57, 2}); r.run(20); r.e->command({Command::LetGo, 0, 57}); r.e->command({Command::HoldNote, 0, 69, 2 | 4}); auto x = capture(r, 0, 40); double early = pitchAt(x, 100, 700), late = pitchAt(x, 5000, 4000); CHECK(early < 330 && fabs(late - 440) < 4, "a finger slides too: %.0f to %.0f Hz", early, late); r.e->command({Command::LetGo, 0, 69}); r.run(60); CHECK(peakNow() == 0, "and lets go of the right note");
	}
	{ // the filter
		auto tone = [&](Filter f, int sweep, uint8_t wave) { // how much of a bright sound is left
			Rig r; r.p->synth[0] = {0, wave, 0, 4, 0, 0}; r.p->filter[1] = f; r.p->patterns[0].synth[0].add({0, 45, 16, 3}); if (sweep) memset(r.p->patterns[0].sweep[1], sweep, 16); r.send(); r.e->command({Command::PlayPattern, 0});
			auto x = capture(r, 0, 120); double all = 0, high = 0; for (size_t i = 6000; i < 20000; i++) { all += double(x[i]) * x[i]; const double d = x[i] - x[i - 1]; high += d * d; } return std::pair<double, double>(sqrt(all / 14000), sqrt(high / 14000));
		};
		auto open = tone(FILTER_OPEN, 0, WAVE_SAW), half = tone({5, 0, 0}, 0, WAVE_SAW), shut = tone({0, 0, 0}, 0, WAVE_SAW), swept = tone(FILTER_OPEN, 21, WAVE_SAW), ring = tone({5, 10, 0}, 0, WAVE_SAW);
		CHECK(half.second < open.second * 0.5 && shut.second < half.second * 0.5 && shut.first > 20, "closing it takes the brightness away: %.0f, %.0f, %.0f", open.second, half.second, shut.second);
		CHECK(fabs(swept.second - half.second) < half.second * 0.1, "a sweep does what the knob does: %.0f and %.0f", swept.second, half.second);
		CHECK(ring.second > half.second * 1.2 && ring.first < open.first * 2, "resonance rings: %.0f, and stays in hand: %.0f of %.0f", ring.second, ring.first, open.first);
		Rig r; r.p->filter[1] = {2, 10, 10}; r.p->filter[0] = {4, 10, 0}; for (int s = 0; s < 16; s++) { r.p->patterns[0].drums[s % DRUMS][s] = 3; r.p->patterns[0].synth[0].add({uint8_t(s), uint8_t(36 + s * 4), 1, 3}); r.p->patterns[0].sweep[0][s] = 1 + s % 2 * 40; r.p->patterns[0].sweep[1][s] = 41 - s % 3 * 20; } r.p->bpm = 240; r.send(); r.e->command({Command::PlayPattern, 0});
		double top = 0; for (float v : capture(r, 0, 1500)) top = std::max(top, fabs(double(v))); CHECK(top < 32767 && top > 1000, "wild sweeps at full resonance stay finite: %.0f", top);
		r.e->command({Command::Stop}); r.run(400); CHECK(peakNow() == 0, "and fall silent afterwards");
		for (int k = 0; k < KITS; k++) { Rig q; q.p->kit = k; for (int d = 0; d < DRUMS; d++) q.p->patterns[0].drums[d][d] = 3; q.send(); q.e->command({Command::PlayPattern, 0}); double e = 0, m = 0; auto x = capture(q, 0, 160); for (float v : x) { e += double(v) * v; m = std::max(m, fabs(double(v))); } CHECK(m > 5000 && m < 32767, "the %s kit: peak %.0f, RMS %.1f dBFS", KIT_NAME[k], m, 20 * log10(sqrt(e / x.size()) / 32768)); }
	}
	{ // rolls and timing
		auto when = [](int v, int at, int bpm, bool song) { Rig r; r.p->bpm = bpm; r.p->drum[RIM].volume = 10; r.p->patterns[0].drums[RIM][at] = v; if (song) { r.p->patternCount = 2; r.p->arrange(); r.p->song[0] = 1; r.p->song[1] = 0; } r.send(); r.e->command({song ? Command::PlaySong : Command::PlayPattern, 0, 0}); std::vector<double> t; int seen = 0; for (int b = 0; b < 172 * (song ? 2 : 1); b++) { r.run(1); while (seen != bi.drumHits[RIM]) { seen++; t.push_back(b * double(BLOCK) / SAMPLE_RATE); } } return t; };
		auto t = when(hitMake(2), 4, 120, false); CHECK(t.size() == 1 && fabs(t[0] - 0.5) < 0.013, "a plain step is on time: %.3f", t[0]);
		t = when(hitMake(2, 1, LATE), 4, 120, false); CHECK(t.size() == 1 && fabs(t[0] - 0.525) < 0.013, "a late one lags by a fifth of a step: %.3f", t[0]);
		t = when(hitMake(2, 1, EARLY), 4, 120, false); CHECK(t.size() == 1 && fabs(t[0] - 0.475) < 0.013, "an early one pulls ahead: %.3f", t[0]);
		t = when(hitMake(2, 4), 1, 60, false); CHECK(t.size() == 4 && fabs(t[1] - 0.3125) < 0.013 && fabs(t[3] - 0.4375) < 0.013, "a roll of four fills its step: %zu hits", t.size());
		t = when(hitMake(2, 3, EARLY), 0, 120, false); CHECK(t.size() == 4 && t[0] < 0.013 && t[3] > 1.95 && t[3] < 1.99, "an early roll on the first step starts at once, and comes early the next time: %zu hits, %.3f", t.size(), t.size() > 3 ? t[3] : 0);
		t = when(hitMake(2, 1, EARLY), 0, 120, true); CHECK(t.size() >= 1 && fabs(t[0] - 1.975) < 0.013, "it also reaches back into the part before: %.3f", t.size() ? t[0] : -1);
		{ Rig r; r.p->patternCount = 1; auto& g = r.p->patterns[0]; for (int s = 0; s < 16; s++) g.drums[HAT][s] = hitMake(2, 1 + s % 4, s % 3); r.send(); r.e->command({Command::PlayPattern, 0}); r.run(172 * 40); const int n = bi.drumHits[HAT]; CHECK(n > 3 && abs(((40 * 40 + 4) % 256) - n) <= 14, "none are lost or doubled over 40 rounds: %d", n); for (int i = 0; i < 30; i++) { r.e->command({Command::Stop}); r.run(1); r.e->command({Command::PlayPattern, 0}); r.run(1 + i); } }
		{ auto a = std::make_unique<Project>(); projectNew(*a, "M"); a->bpm = 120; auto& g = a->patterns[0]; g.drums[SNARE][0] = hitMake(2, 1, EARLY); g.drums[SNARE][2] = hitMake(3, 4); g.drums[SNARE][3] = hitMake(2, 2, EARLY); g.drums[SNARE][5] = hitMake(2, 2, LATE); std::vector<uint8_t> m(midiEncode(*a, nullptr)); midiEncode(*a, m.data()); std::vector<uint32_t> on; size_t i = 14; i += 8 + be(&m[i + 4], 4); size_t end = i + 8 + be(&m[i + 4], 4); i += 8; uint32_t t = 0; while (i < end) { uint32_t d = 0; do d = d << 7 | (m[i] & 127); while (m[i++] & 128); t += d; int s = m[i++]; if (s == 0xFF) { i++; i += m[i] + 1; } else if (s >> 4 == 12) i++; else { if (s == 0x99) on.push_back(t); i += 2; } }
		  const std::vector<uint32_t> want = {0, 240, 270, 300, 330, 336, 396, 624, 684}; CHECK(on == want, "MIDI has every roll and nudge at its place (%zu)", on.size()); }
	}
	{ // pump and wobble
		auto level = [](Rig& r, double from, double to) { double e = 0; int n = 0; static std::vector<double> x; static Rig* last; if (last != &r || from == 0) { x = capture(r, 0, 180); last = &r; } for (int i = int(from * SAMPLE_RATE); i < int(to * SAMPLE_RATE); i++) { e += x[i] * x[i]; n++; } return sqrt(e / n); };
		auto rig = [](Rig& r) { r.p->bpm = 120; r.p->drum[KICK].volume = 0; r.p->synth[0] = {0, WAVE_SAW, 0, 0, 0, 0}; r.p->patterns[0].synth[0].add({0, 69, 16, 2}); };
		Rig a1; rig(a1); a1.p->patterns[0].drums[KICK][8] = 3; a1.p->move[1].pump = 10; a1.send(); a1.e->command({Command::PlayPattern, 0}); const double before = level(a1, 0, 0.05), high = level(a1, 0.6, 0.95), dip = level(a1, 1.02, 1.06), later = level(a1, 1.5, 1.7); (void)before;
		CHECK(dip < high * 0.15 && later > high * 0.97, "a kick ducks the pumping track and lets it back: %.0f, %.0f, %.0f", high, dip, later);
		Rig a2; rig(a2); a2.p->patterns[0].drums[KICK][8] = 3; a2.p->move[2].pump = 10; a2.send(); a2.e->command({Command::PlayPattern, 0}); level(a2, 0, 0.05); CHECK(level(a2, 1.02, 1.06) > high * 0.97, "and leaves the others alone");
		Rig a3; rig(a3); a3.p->move[1] = {0, 10, 3, 0}; a3.send(); a3.e->command({Command::PlayPattern, 0}); level(a3, 0, 0.05); const double top = level(a3, 1.95, 2), low = level(a3, 0.45, 0.55); CHECK(low < top * 0.5, "the filter wobbles in time, half a bar each: %.0f, %.0f", top, low);
		for (int m = 0; m < RATES; m++) { Rig q; rig(q); for (auto& v : q.p->move) v = {10, 10, uint8_t(m), uint8_t(m & 1)}; for (auto& v : q.p->filter) v.reso = 10; q.p->patterns[0].drums[KICK][0] = 3; q.send(); q.e->command({Command::PlayPattern, 0}); double top = 0; for (double v : capture(q, 0, 400)) top = std::max(top, fabs(v)); CHECK(top > 500 && top < 32767, "everything at full, wobbling every %s: peak %.0f", RATE_NAME[m], top); }
		Rig a4; rig(a4); a4.p->synth[0].wave = WAVE_SOFT; a4.p->move[1] = {0, 10, 4, 1}; a4.send(); a4.e->command({Command::PlayPattern, 0}); auto x = capture(a4, 0, 172); auto pitch = [&](double from) { int n = 0; for (int i = int(from * SAMPLE_RATE); i < int((from + 0.2) * SAMPLE_RATE); i++) n += x[i] <= 0 && x[i + 1] > 0; return n / 0.2; }; const double up = pitch(0.4), down = pitch(1.4); CHECK(up > 455 && up < 472 && down > 410 && down < 425, "the pitch sways a semitone: %.0f and %.0f Hz around 440", up, down);
	}
	for (int d = 0; d < DEMOS; d++) { // only one demo fades in; the others are there from the first second
		Rig r; projectDemo(*r.p, d); r.send(); r.e->command({Command::PlaySong, 0, 0}); double e[5] = {}, top = 0; for (double& x : e) { for (double v : capture(r, 0, SAMPLE_RATE / BLOCK)) x += v * v; top = std::max(top, x); } const double dB = 10 * log10(e[0] / top); int moves = 0, hits = 0; for (auto& m : r.p->move) moves += m.pump || m.wobble; for (int i = 0; i < r.p->patternCount; i++) for (auto& row : r.p->patterns[i].drums) for (int v : row) hits += v > 3;
		CHECK(d == 1 ? r.p->part[0] & PART_FADE_IN && dB < -12 : !(r.p->partOf(0) & PART_FADE_IN) && dB > -4, "%s starts at %.1f dB; %d tracks move, %d rolls and nudges", r.p->name, dB, moves, hits);
	}
	{ // the parts of a song
		Rig r; r.p->bpm = 240; r.p->patternCount = 1; auto& p = r.p->patterns[0]; p.drums[HAT][0] = p.drums[HAT][12] = 2; p.synth[0].add({0, 69, 16, 2}); r.p->synth[0] = {0, WAVE_SQUARE, 0, 0, 0, 0}; r.p->arrange(); for (int i = 0; i < 3; i++) r.p->insertPart(1, 0);
		r.p->part[1] = 1 << 1; r.p->part[2] = 1; r.p->part[3] = PART_FADE_OUT; r.send(); r.e->command({Command::PlaySong, 0, 0}); auto x = capture(r, 0, 4 * SAMPLE_RATE / BLOCK); double e[8] = {}; for (int i = 0; i < 8; i++) for (int k = 2000; k < 9000; k++) e[i] += fabs(x[i * SAMPLE_RATE / 2 + k]) / 7000;
		CHECK(e[0] > 500 && e[1] > 500 && e[2] < e[0] * 0.05 && e[4] > e[0] * 0.8, "a muted track rests for its part only: %.0f, %.0f, %.0f", e[0], e[2], e[4]);
		CHECK(e[7] < e[6] * 0.35 && e[6] < e[4], "the last part fades away: %.0f, %.0f", e[6], e[7]);
		int before = r.e ? 0 : 1; (void)before; r.p->part[1] = PART_FILL; r.p->part[3] = 0; int fill = 0, usual = 0; for (int s = 0; s < 16; s++) for (int d = 0; d < DRUMS; d++) { fill += r.p->drumAt(1, d, s) != 0; usual += r.p->drumAt(0, d, s) != 0; }
		CHECK(usual == 2 && fill > 6 && r.p->drumAt(1, HAT, 0) == 2 && !r.p->drumAt(1, HAT, 12) && r.p->drumAt(2, CRASH, 0) && !r.p->drumAt(1, CRASH, 0), "a fill takes the last half bar and hands over with a crash: %d hits", fill);
		for (int m = 0; m < METERS; m++) { r.p->meter = m; for (auto& q : r.p->patterns) { q.bar = r.p->barSteps(); q.clear(1); } for (int i = 0; i < 4; i++) { r.p->part[i] = PART_FILL; int n = 0; for (int s = 0; s < r.p->barSteps(); s++) for (int d = 0; d < DRUMS; d++) n += r.p->drumAt(i, d, s) != 0; if (n < 3) { failures++; printf("FAIL  an empty fill in meter %d\n", m); } } }
		auto q = std::make_unique<Project>(); projectDemo(*q, 1); q->arrange(); const int n = q->synths; q->part[0] = 1 | 1 << 2 | 1 << n | PART_FILL; q->filter[2] = {1, 2, 3}; strcpy(q->label[1], "HERS"); q->patterns[0].sweep[2][3] = 9; q->removeSynth(0);
		CHECK(q->part[0] == (1 | 1 << 1 | 1 << (n - 1) | PART_FILL) && q->filter[1].reso == 2 && !strcmp(q->label[0], "HERS") && q->patterns[0].sweep[1][3] == 9 && q->filter[n].cutoff == PARAM_MAX, "removing a track takes only its own things along");
		q->song[0] = 0; q->song[1] = 1; q->part[1] = PART_FADE_IN; q->movePart(0, 1); CHECK(q->part[0] == PART_FADE_IN && q->part[1] & PART_FILL && q->song[1] == 0, "a moved part keeps its settings"); q->deletePattern(1); CHECK(q->part[0] & PART_FILL, "so does one whose neighbour goes");
		Pattern& w = q->patterns[0]; w.clear(2); for (int s = 0; s < 32; s++) w.sweep[1][s] = 1 + s; w.removeBar(0); CHECK(w.sweep[1][0] == 17 && !w.sweep[1][16], "removing a bar moves its sweep"); w.setBars(2); CHECK(w.sweep[1][16] == 17, "and adding one copies it");
	}
	{ // files
		auto a = std::make_unique<Project>(), b = std::make_unique<Project>(); std::vector<uint8_t> f(MAX_FILE_SIZE + 1);
		for (int d = 0; d < DEMOS; d++) { projectDemo(*a, d); size_t n = projectEncode(*a, f.data()); CHECK(projectDecode(f.data(), n, *b) == FileResult::Ok && same(*a, *b), "demo %d survives save and load (%zu bytes)", d + 1, n); }
		projectNew(*a, "BIGGEST"); a->patternCount = MAX_PATTERNS; a->songLen = MAX_SLOTS; a->meter = 8; while (a->synths < SYNTHS) a->addSynth(5); for (auto& l : a->label) strcpy(l, "ELEVEN CHAR"); for (auto& b : a->part) b = PART_ALL; a->kit = KITS - 1; for (auto& f : a->filter) f = {3, 9, 7}; for (auto& m : a->move) m = {10, 10, RATES - 1, 1};
		for (auto& p : a->patterns) { p.bar = 24; p.clear(4); memset(p.drums, hitMake(3, 4, LATE), sizeof p.drums); memset(p.sweep, SWEEP_MAX + 1, sizeof p.sweep); for (auto& l : p.synth) for (int i = 0; i < MAX_NOTES; i++) l.add({uint8_t(i), uint8_t(36 + i % 60), 1, 2}); }
		size_t big = projectEncode(*a, f.data()); CHECK(big <= MAX_FILE_SIZE && projectDecode(f.data(), big, *b) == FileResult::Ok && same(*a, *b), "a completely full project survives too (%zu KB)", big / 1024);

		projectDemo(*a, 1); size_t n = projectEncode(*a, f.data()); std::vector<uint8_t> g; int slipped = 0;
		for (size_t i = 0; i < n; i += i < 400 ? 1 : 7) for (int bit = 0; bit < 8; bit++) { g.assign(f.begin(), f.begin() + n); g[i] ^= 1 << bit; slipped += projectDecode(g.data(), n, *b) == FileResult::Ok; }
		for (size_t k = 0; k < n; k += k < 400 ? 1 : 7) { std::vector<uint8_t> v(f.begin(), f.begin() + k); slipped += projectDecode(v.data(), k, *b) == FileResult::Ok; }
		CHECK(!slipped, "flipped bits and truncated files are rejected (%d slipped through)", slipped);
		// Garbage with a VALID checksum must be survived as well: the reader itself is under test here.
		auto crc = [](const uint8_t* p, size_t len) { uint32_t c = ~0u; while (len--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; };
		srand(3); int wrong = 0;
		for (int i = 0; i < 4000; i++) {
			std::vector<uint8_t> v(f.begin(), f.begin() + 16 + rand() % (n - 16)); for (int k = 0; k < 6; k++) { size_t at = 16 + rand() % (v.size() - 15); if (at < v.size()) v[at] = rand(); }
			v[4] = 1 + rand() % 8; uint32_t len = v.size() - 16, c = crc(v.data() + 16, len); memcpy(&v[8], &len, 4); memcpy(&v[12], &c, 4);
			if (projectDecode(v.data(), v.size(), *b) == FileResult::Ok) wrong += b->patternCount < 1 || b->patternCount > MAX_PATTERNS;
		}
		CHECK(!wrong, "4000 forged files are read without a crash");
		g.assign(f.begin(), f.begin() + n); g[4] = 9; CHECK(projectDecode(g.data(), n, *b) == FileResult::NewerVersion, "newer version is recognised");
		CHECK(projectDecode((const uint8_t*)"hello world", 11, *b) == FileResult::NotAProject, "foreign file is recognised");

		auto open = [](const char* name, Project& p) { char path[64]; snprintf(path, sizeof path, "tools/host/fixtures/version%s.cwp", name); FILE* h = fopen(path, "rb"); std::vector<uint8_t> v(MAX_FILE_SIZE); size_t k = h ? fread(v.data(), 1, v.size(), h) : 0; if (h) fclose(h); if (projectDecode(v.data(), k, p) != FileResult::Ok) v.clear(); else v.resize(k); return v; };
		for (const char* name : {"7a", "7b", "7c"}) { // files made by the real 0.17: saved again they gain the motion block and nothing else changes
			auto v = open(name, *b); std::vector<uint8_t> w(MAX_FILE_SIZE); w.resize(projectEncode(*b, w.data())); size_t extra = b->tracks() * sizeof(Motion), at = 0; while (at < v.size() && (at < 16 || v[at] == w[at])) at++; bool fine = v.size() > 1000 && v[4] == 7 && w.size() == v.size() + extra && b->move[1].rate == 2 && !b->move[1].pump;
			size_t from = 0; for (size_t i = 16; fine && i <= at; i++) if (!memcmp(&v[i], &w[i + extra], v.size() - i)) from = i; CHECK(fine && from, "%s, saved by Chip Wave 0.17, opens with everything intact", b->name); }
		FILE* old = fopen("tools/host/fixtures/version1.cwp", "rb"); size_t m = old ? fread(f.data(), 1, f.size(), old) : 0; if (old) fclose(old);
		CHECK(projectDecode(f.data(), m, *b) == FileResult::Ok, "a project saved by Chip Wave 1 opens");
		CHECK(!strcmp(b->name, "SUNSET ARCADE") && b->bpm == 124 && b->patternCount == 4 && b->synth[0].wave == WAVE_SAW && b->drum[SNARE].mute, "with its name, tempo and sounds");
		old = fopen("tools/host/fixtures/version2.cwp", "rb"); g.resize(9999); m = old ? fread(g.data(), 1, g.size(), old) : 0; if (old) fclose(old);
		{ FILE* f5 = fopen("tools/host/fixtures/version5.cwp", "rb"); std::vector<uint8_t> v(9999); size_t k = f5 ? fread(v.data(), 1, v.size(), f5) : 0; if (f5) fclose(f5); CHECK(projectDecode(v.data(), k, *a) == FileResult::Ok && !strcmp(a->artist, "SHAKY RATTLE TEAM"), "a project saved by Chip Wave 0.8 opens"); }
		{ FILE* f6 = fopen("tools/host/fixtures/version6.cwp", "rb"); std::vector<uint8_t> v(MAX_FILE_SIZE); size_t k = f6 ? fread(v.data(), 1, v.size(), f6) : 0; if (f6) fclose(f6); auto q = std::make_unique<Project>(); open("7a", *q); CHECK(k > 6 && v[4] == 6 && q->bpm == 78 && v[4] == 6 && projectDecode(v.data(), k, *b) == FileResult::Ok && same(*q, *b), "a project saved by Chip Wave 0.16 opens with everything intact"); }
		a->artist[0] = 0; a->root = a->scale = 0; a->synth[1].wave = WAVE_SOFT; a->mix[T_BASS].pan = 2;
		CHECK(projectDecode(g.data(), m, *b) == FileResult::Ok && same(*a, *b), "a project saved by Chip Wave 2 opens with everything intact");
		old = fopen("tools/host/fixtures/version3.cwp", "rb"); m = old ? fread(g.data(), 1, g.size(), old) : 0; if (old) fclose(old);
		open("7b", *a); a->artist[0] = 0; a->drum[BELL].tone = 9; a->mix[3].pan = 1; CHECK(projectDecode(g.data(), m, *b) == FileResult::Ok && same(*a, *b), "a project saved by Chip Wave 0.4 opens with everything intact");
		old = fopen("tools/host/fixtures/version4.cwp", "rb"); m = old ? fread(g.data(), 1, g.size(), old) : 0; if (old) fclose(old);
		a->patterns[1].drums[ZAP][5] = 2; CHECK(projectDecode(g.data(), m, *b) == FileResult::Ok && same(*a, *b), "a project saved by Chip Wave 0.6 opens with everything intact");
		strcpy(a->artist, "ABCDEFGHIJKLMNOPQRST"); { std::vector<uint8_t> v(MAX_FILE_SIZE); size_t k = projectEncode(*a, v.data()); CHECK(projectDecode(v.data(), k, *b) == FileResult::Ok && !strcmp(b->artist, a->artist), "the longest artist name survives"); }
		projectDecode(f.data(), 829, *b);
		const Pattern& p = b->patterns[0];
		CHECK(p.drums[KICK][0] == LEVEL_LOUD && p.drums[KICK][7] == LEVEL_MID && !p.drums[KICK][1] && p.synth[0].count == 10 && p.synth[0].at(0, 69) >= 0 && p.synth[0].at(5, 81) >= 0, "and every step and note");
	}
	printf("\n%s\n", failures ? "TESTS FAILED" : "all tests passed");
	return failures != 0;
}

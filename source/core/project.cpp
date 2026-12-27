#include "project.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>

const DrumSound DRUM_DEFAULT[DRUMS] = {
	{5, 5, 8, 0}, {5, 4, 8, 0}, {5, 4, 8, 0}, {5, 4, 7, 0}, {5, 4, 7, 0}, {5, 4, 8, 0},
	{5, 3, 6, 0}, {5, 5, 7, 0}, {5, 4, 8, 0}, {5, 4, 7, 0}, {5, 5, 7, 0}, {5, 5, 7, 0},
};
const Preset PRESET[PRESETS] = {
	{"LEAD", 0.42f, 67, {0, WAVE_SQUARE, 0, 4, 2, 0}},    {"CHORDS", 0.27f, 55, {1, WAVE_PULSE, 1, 5, 3, 0}},
	{"BASS", 0.60f, 38, {2, WAVE_TRIANGLE, 0, 2, 0, 0}},  {"PLUCK", 0.36f, 60, {3, WAVE_THIN, 0, 3, 8, 0}},
	{"KEYS", 0.32f, 55, {4, WAVE_PULSE, 0, 4, 6, 0}},     {"ORGAN", 0.30f, 55, {5, WAVE_ORGAN, 1, 2, 0, 1}},
	{"STRINGS", 0.26f, 60, {6, WAVE_SAW, 5, 6, 0, 3}},    {"FLUTE", 0.48f, 67, {7, WAVE_SOFT, 3, 3, 0, 4}},
	{"PAD", 0.34f, 55, {8, WAVE_SOFT, 7, 8, 0, 2}},       {"BELLS", 0.40f, 72, {9, WAVE_ORGAN, 0, 8, 7, 0}},
	{"BRASS", 0.34f, 60, {10, WAVE_SAW, 3, 3, 2, 2}},     {"ARCADE", 0.36f, 67, {11, WAVE_THIN, 0, 2, 0, 5}},
	{"SUB", 0.66f, 38, {12, WAVE_SOFT, 0, 2, 0, 0}},      {"GUITAR", 0.32f, 50, {13, WAVE_SAW, 0, 4, 6, 1}},
	{"HARP", 0.48f, 60, {14, WAVE_TRIANGLE, 0, 6, 7, 0}}, {"WIND", 0.24f, 72, {15, WAVE_NOISE, 6, 6, 0, 6}},
};
const Meter METER[METERS] = {{4, 4}, {3, 4}, {2, 4}, {5, 4}, {6, 8}, {5, 8}, {7, 8}, {9, 8}, {12, 8}};
const Scale SCALE[SCALES] = {
	{"OFF", 0xFFF}, {"MAJOR", 0xAB5}, {"MINOR", 0x5AD}, {"DORIAN", 0x6AD}, {"PHRYGIAN", 0x5AB}, {"LYDIAN", 0xAD5},
	{"MIXOLYDIAN", 0x6B5}, {"HARMONIC MIN", 0x9AD}, {"MAJOR PENTA", 0x295}, {"MINOR PENTA", 0x4A9}, {"BLUES", 0x4E9}, {"JAPANESE", 0x18D},
};

bool NoteList::add(Note n) {
	int end = n.start + n.len;
	for (int i = 0; i < count; i++) {
		Note& o = notes[i];
		if (o.pitch != n.pitch || o.start >= end || o.start + o.len <= n.start) continue;
		if (o.start < n.start) o.len = n.start - o.start;
		else removeAt(i--);
	}
	if (count >= MAX_NOTES) return false;
	notes[count++] = n;
	return true;
}
void NoteList::removeAt(int i) {
	memmove(notes + i, notes + i + 1, (count - i - 1) * sizeof(Note));
	count--;
}
int NoteList::at(int step, int pitch) const {
	for (int i = 0; i < count; i++)
		if (notes[i].covers(step, pitch)) return i;
	return -1;
}

bool Pattern::empty() const {
	for (auto& s : synth)
		if (s.count) return false;
	for (auto& d : drums)
		for (int s = 0; s < steps(); s++)
			if (d[s]) return false;
	return true;
}
void Pattern::clear(int newBars) {
	uint8_t keep = bar;
	memset(static_cast<void*>(this), 0, sizeof *this);
	bar = keep;
	bars = newBars;
}
void Pattern::copyBar(int from, int to) {
	for (auto& d : drums) memcpy(d + to * bar, d + from * bar, bar);
	for (auto& s : synth) {
		int lo = from * bar, n = s.count;
		for (int i = 0; i < n; i++) {
			Note c = s.notes[i];
			if (c.start < lo || c.start >= lo + bar) continue;
			c.start += (to - from) * bar;
			if (c.start + c.len > steps()) c.len = steps() - c.start;
			if (s.count < MAX_NOTES) s.notes[s.count++] = c;
		}
	}
}
void Pattern::setBars(int n) {
	const int old = bars;
	while (bars > n && bars > 1) removeLastBar();
	while (bars < n && bars < MAX_BARS) {
		bars++;
		copyBar((bars - 1) % old, bars - 1);
	}
}
void Pattern::removeBar(int gone) {
	if (bars <= 1) return;
	const int lo = gone * bar, hi = lo + bar, end = steps();
	for (auto& d : drums) {
		memmove(d + lo, d + hi, end - hi);
		memset(d + end - bar, 0, bar);
	}
	bars--;
	for (auto& s : synth)
		for (int i = 0; i < s.count; i++) {
			Note& n = s.notes[i];
			const int to = n.start + n.len;
			if (n.start >= hi) n.start -= bar;
			else if (n.start >= lo) s.removeAt(i--);
			else if (to > lo) n.len = (to > hi ? to - bar : lo) - n.start; // reached into or across it
		}
}
void Pattern::rebar(const Pattern& src, int nb) {
	int old = src.bar, fit = old < nb ? old : nb;
	bar = nb;
	clear(src.bars);
	for (int d = 0; d < DRUMS; d++)
		for (int b = 0; b < bars; b++) memcpy(drums[d] + b * nb, src.drums[d] + b * old, fit);
	auto map = [&](int s) { return s / old * nb + (s % old < nb ? s % old : nb); };
	for (int t = 0; t < SYNTHS; t++)
		for (int i = 0; i < src.synth[t].count; i++) {
			Note n = src.synth[t].notes[i];
			if (n.start % old >= nb) continue;
			int from = map(n.start), to = map(n.start + n.len);
			n.start = from;
			n.len = to > from ? to - from : 1;
			synth[t].notes[synth[t].count++] = n;
		}
}

int ProjectHead::beatSteps() const {
	const Meter& m = METER[meter];
	return m.unit == 4 ? 4 : m.beats % 3 ? 2 : 6; // 6/8 is felt in two, 7/8 in eighths
}
int ProjectHead::stepUnits(int s) const {
	int half = swingWide ? 2 : 1, pair = half * 2;
	if (s / pair * pair + pair > barSteps()) return 20; // an unpaired tail stays straight, so bars keep their length
	return s % pair < half ? 20 + swing : 20 - swing;
}
int ProjectHead::scaleMove(int p, int by) const {
	int dir = by < 0 ? -1 : 1;
	for (by *= dir; by; by--) {
		int q = p + dir;
		while (q >= NOTE_MIN && q <= NOTE_MAX && !inScale(q)) q += dir;
		if (q < NOTE_MIN || q > NOTE_MAX) break;
		p = q;
	}
	return p;
}
bool ProjectHead::audible(int t) const {
	bool anySolo = false;
	for (auto& c : mix) anySolo |= c.solo;
	return !mix[t].mute && (!anySolo || mix[t].solo);
}
int Project::barsBefore(int s) const {
	int n = 0;
	for (int i = 0; i < s && i < slots(); i++) n += patterns[slot(i)].bars;
	return n;
}
int Project::songBars() const { return barsBefore(slots()); }
void Project::arrange() {
	if (songLen) return;
	for (int i = 0; i < patternCount; i++) song[i] = i;
	songLen = patternCount;
}
void Project::deletePattern(int d) {
	if (patternCount <= 1) return;
	for (int i = d; i + 1 < patternCount; i++) patterns[i] = patterns[i + 1];
	patternCount--;
	int n = 0;
	for (int i = 0; i < songLen; i++)
		if (song[i] != d) song[n++] = song[i] > d ? song[i] - 1 : song[i];
	songLen = n;
}

void Project::addSynth(int preset) {
	if (synths >= SYNTHS) return;
	synth[synths] = PRESET[preset].sound;
	mix[1 + synths] = {8, PAN_CENTRE, 0, 0, 0};
	for (auto& p : patterns) p.synth[synths].count = 0;
	synths++;
}
bool Project::shiftOctave(int t, int dir) {
	for (int i = 0; i < patternCount; i++) {
		const NoteList& l = patterns[i].synth[t];
		for (int k = 0; k < l.count; k++) {
			const int to = l.notes[k].pitch + dir * 12;
			if (to < NOTE_MIN || to > NOTE_MAX) return false;
		}
	}
	for (int i = 0; i < patternCount; i++) {
		NoteList& l = patterns[i].synth[t];
		for (int k = 0; k < l.count; k++) l.notes[k].pitch += dir * 12;
	}
	return true;
}
uint32_t Project::transpose(const Pattern* base, int baseRoot, int by) {
	uint32_t jumped = 0;
	if (scale) root = (baseRoot + by + 24) % 12;
	for (int t = 0; t < synths; t++) {
		int lo = NOTE_MAX, hi = NOTE_MIN, move = by;
		for (int i = 0; i < patternCount; i++)
			for (int k = 0; k < base[i].synth[t].count; k++) {
				const int p = base[i].synth[t].notes[k].pitch;
				lo = p < lo ? p : lo;
				hi = p > hi ? p : hi;
			}
		if (lo <= hi) {
			if (lo + by < NOTE_MIN && hi + by + 12 <= NOTE_MAX) move += 12;
			else if (hi + by > NOTE_MAX && lo + by - 12 >= NOTE_MIN) move -= 12;
			if (move != by || lo + move < NOTE_MIN || hi + move > NOTE_MAX) jumped |= 1u << t;
		}
		for (int i = 0; i < patternCount; i++) {
			const NoteList& from = base[i].synth[t];
			NoteList& l = patterns[i].synth[t];
			l.count = 0;
			for (int k = 0; k < from.count; k++) {
				Note n = from.notes[k];
				int p = n.pitch + move; // only a track spanning nearly the whole range still needs single notes folded
				if (p < NOTE_MIN) p += 12;
				if (p > NOTE_MAX) p -= 12;
				n.pitch = p;
				l.add(n);
			}
		}
	}
	return jumped;
}
void Project::removeSynth(int d) {
	if (synths <= 1) return;
	for (int i = d; i + 1 < synths; i++) {
		synth[i] = synth[i + 1];
		mix[1 + i] = mix[2 + i];
		for (auto& p : patterns) p.synth[i] = p.synth[i + 1];
	}
	synths--;
	mix[1 + synths] = {}; // a leftover solo would silence everyone else
	for (auto& p : patterns) p.synth[synths].count = 0;
}

const char* noteLetter(int note) {
	static const char* n[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return n[note % 12];
}
int noteOctave(int note) { return note / 12 - 1; }

// ---------------------------------------------------------------- file format
// 0 "CWPJ"  4 u16 version  6 u16 header size (16)  8 u32 payload size  12 u32 payload CRC-32
// Version 6 payload, one byte per field (n = synths):
//   name[20], artist[20], bpm, meter, swing, swingWide, root, scale, fold, echoTime, echoFade, n, patternCount, songLen, song[songLen],
//   12 x {tone, decay, volume, mute}, n x {kind, wave, attack, release, pluck, vibrato}, (1 + n) x {volume, pan, mute, solo, echo},
//   per pattern: bars, 12 x steps drum levels, n x {count, count x {start, pitch, len, level + 4 if it slides}}
// Version 5 had no echo and no slides. Version 4 had no artist. Version 3 had only the first 8 drums. Version 2 also had no meter..n (4/4, straight, no key, n = 3) and no kind or vibrato.
static constexpr uint16_t FILE_VERSION = 6;
static constexpr uint32_t HEADER = 16;

static uint32_t crc32(const uint8_t* p, size_t n) {
	static uint32_t table[256];
	if (!table[1])
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t c = i;
			for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
			table[i] = c;
		}
	uint32_t c = ~0u;
	while (n--) c = table[(c ^ *p++) & 255] ^ (c >> 8);
	return ~c;
}
static void put32(uint8_t* p, uint32_t v) {
	for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}
static uint32_t get(const uint8_t* p, int bytes) {
	uint32_t v = 0;
	for (int i = 0; i < bytes; i++) v |= uint32_t(p[i]) << (8 * i);
	return v;
}

size_t projectEncode(const Project& pr, uint8_t* out) {
	uint8_t* p = out + HEADER;
	auto bytes = [&](const void* src, size_t n) { memcpy(p, src, n); p += n; };
	for (const char* s : {pr.name, pr.artist}) {
		memset(p, 0, NAME_LEN);
		memcpy(p, s, strnlen(s, NAME_LEN));
		p += NAME_LEN;
	}
	for (uint8_t v : {pr.bpm, pr.meter, pr.swing, pr.swingWide, pr.root, pr.scale, pr.fold, pr.echoTime, pr.echoFade, pr.synths}) *p++ = v;
	*p++ = pr.patternCount;
	*p++ = pr.songLen;
	bytes(pr.song, pr.songLen);
	bytes(pr.drum, sizeof pr.drum); // these structs are all single bytes, so there is no padding
	bytes(pr.synth, pr.synths * sizeof(SynthSound));
	bytes(pr.mix, pr.tracks() * sizeof(Channel));
	for (int i = 0; i < pr.patternCount; i++) {
		const Pattern& pat = pr.patterns[i];
		*p++ = pat.bars;
		for (auto& d : pat.drums) bytes(d, pat.steps());
		for (int t = 0; t < pr.synths; t++) {
			const NoteList& s = pat.synth[t];
			*p++ = s.count;
			for (int k = 0; k < s.count; k++) {
				const Note& n = s.notes[k];
				for (int v : {int(n.start), int(n.pitch), int(n.len), n.level | n.slide << 2}) *p++ = uint8_t(v);
			}
		}
	}
	uint32_t payload = p - out - HEADER;
	memcpy(out, "CWPJ", 4);
	out[4] = FILE_VERSION; out[5] = 0;
	out[6] = HEADER; out[7] = 0;
	put32(out + 8, payload);
	put32(out + 12, crc32(out + HEADER, payload));
	return HEADER + payload;
}
static_assert(sizeof(Note) == 4 && sizeof(DrumSound) == 4 && sizeof(SynthSound) == 6 && sizeof(Channel) == 5);

namespace {
struct Reader { // refuses to run past the end, and remembers any value that was out of range
	const uint8_t* p;
	const uint8_t* end;
	bool ok = true;
	uint8_t take(int lo, int hi) {
		if (p >= end) { ok = false; return lo; }
		int v = *p++;
		if (v < lo || v > hi) { ok = false; return lo; }
		return v;
	}
	void name(char* dst, bool optional = false) {
		if (end - p < NAME_LEN) { ok = false; dst[0] = 0; return; }
		memcpy(dst, p, NAME_LEN);
		dst[NAME_LEN] = 0;
		p += NAME_LEN;
		if (!dst[0] && !optional) ok = false;
		for (char* c = dst; *c; c++)
			if (*c < 32 || *c > 126) ok = false;
	}
};
}

static constexpr int BAR = 16; // everything before version 3, and most demos, are in 4/4

// Version 1: kick, snare, hat and a one-note-per-step lead, in four one-bar patterns A-D.
static void readV1(Reader& r, Project& o) {
	char name[NAME_LEN + 1];
	r.name(name);
	projectNew(o, name);
	o.bpm = r.take(BPM_MIN, BPM_MAX);
	static const DrumId map[3] = {KICK, SNARE, HAT};
	for (int t = 0; t < 4; t++) {
		uint8_t wave = r.take(0, 3), attack = r.take(0, 10), release = r.take(0, 10), tone = r.take(0, 10);
		uint8_t volume = r.take(0, 10), mute = r.take(0, 1);
		if (t < 3) o.drum[map[t]] = {tone, release, volume, mute};
		else {
			o.synth[0] = {0, wave, attack, release, 0, 0};
			o.mix[T_LEAD].volume = volume;
			o.mix[T_LEAD].mute = mute;
		}
	}
	o.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& p = o.patterns[i];
		p.clear();
		for (int t = 0; t < 4; t++)
			for (int s = 0; s < BAR; s++) {
				uint8_t on = r.take(0, 1), level = r.take(0, 2) + 1, note = r.take(0, NOTE_MAX);
				if (!on) continue;
				if (t < 3) p.drums[map[t]][s] = level;
				else if (note < NOTE_MIN) r.ok = false;
				else p.synth[0].add({uint8_t(s), note, 1, level});
			}
	}
	while (o.patternCount > 1 && o.patterns[o.patternCount - 1].empty()) o.patternCount--;
}

static void readV2to6(Reader& r, Project& o, int version) {
	const bool v3 = version >= 3;
	const int drums = version >= 4 ? DRUMS : 8;
	char name[NAME_LEN + 1];
	r.name(name);
	projectNew(o, name);
	if (version >= 5) r.name(o.artist, true);
	o.bpm = r.take(BPM_MIN, BPM_MAX);
	if (v3) {
		o.meter = r.take(0, METERS - 1);
		o.swing = r.take(0, 10); o.swingWide = r.take(0, 1);
		o.root = r.take(0, 11); o.scale = r.take(0, SCALES - 1); o.fold = r.take(0, 1);
		if (version >= 6) { o.echoTime = r.take(1, ECHO_STEPS); o.echoFade = r.take(0, 10); }
		o.synths = r.take(1, SYNTHS);
	}
	o.patternCount = r.take(1, MAX_PATTERNS);
	o.songLen = r.take(0, MAX_SLOTS);
	memset(o.song, 0, sizeof o.song);
	for (int i = 0; i < o.songLen; i++) o.song[i] = r.take(0, o.patternCount - 1);
	for (int i = 0; i < drums; i++) {
		DrumSound& d = o.drum[i];
		d.tone = r.take(0, 10); d.decay = r.take(0, 10); d.volume = r.take(0, 10); d.mute = r.take(0, 1);
	}
	for (int i = 0; i < o.synths; i++) {
		SynthSound& s = o.synth[i];
		if (v3) s.kind = r.take(0, PRESETS - 1);
		s.wave = r.take(0, v3 ? WAVE_COUNT - 1 : WAVE_SOFT);
		s.attack = r.take(0, 10); s.release = r.take(0, 10); s.pluck = r.take(0, 10);
		if (v3) s.vibrato = r.take(0, 10);
	}
	for (int i = 0; i < o.tracks(); i++) {
		Channel& c = o.mix[i];
		c.volume = r.take(0, 10); c.pan = r.take(0, 10); c.mute = r.take(0, 1); c.solo = r.take(0, 1);
		c.echo = version >= 6 ? r.take(0, 10) : 0;
	}
	for (auto& p : o.patterns) p.bar = o.barSteps();
	for (int i = 0; i < o.patternCount && r.ok; i++) {
		Pattern& p = o.patterns[i];
		p.bars = r.take(1, MAX_BARS);
		for (int k = 0; k < drums; k++)
			for (int s = 0; s < p.steps(); s++) p.drums[k][s] = r.take(LEVEL_OFF, LEVEL_LOUD);
		for (int t = 0; t < o.synths; t++) {
			NoteList& l = p.synth[t];
			int n = r.take(0, MAX_NOTES);
			for (int k = 0; k < n && r.ok; k++) {
				Note& x = l.notes[l.count++];
				x.start = r.take(0, p.steps() - 1);
				x.pitch = r.take(NOTE_MIN, NOTE_MAX);
				x.len = r.take(1, p.steps() - x.start);
				const uint8_t how = r.take(LEVEL_SOFT, version >= 6 ? 4 | LEVEL_LOUD : LEVEL_LOUD);
				if (!(how & 3)) r.ok = false;
				x.level = how & 3;
				x.slide = how >> 2;
			}
		}
	}
}

FileResult projectDecode(const uint8_t* d, size_t size, Project& out) {
	if (size < 6 || memcmp(d, "CWPJ", 4)) return FileResult::NotAProject;
	uint32_t version = get(d + 4, 2);
	if (version > FILE_VERSION) return FileResult::NewerVersion;
	if (version == 0 || size < HEADER || get(d + 6, 2) != HEADER || get(d + 8, 4) != size - HEADER ||
	    get(d + 12, 4) != crc32(d + HEADER, size - HEADER))
		return FileResult::Corrupt;
	Reader r{d + HEADER, d + size};
	version == 1 ? readV1(r, out) : readV2to6(r, out, version);
	return r.ok && r.p == r.end ? FileResult::Ok : FileResult::Corrupt;
}

// ---------------------------------------------------------------- new projects and demos
void projectNew(Project& p, const char* name) {
	memset(static_cast<void*>(&p), 0, sizeof p);
	snprintf(p.name, sizeof p.name, "%s", name);
	p.bpm = BPM_DEFAULT;
	p.patternCount = 1;
	for (auto& pat : p.patterns) { pat.bars = 1; pat.bar = BAR; }
	memcpy(p.drum, DRUM_DEFAULT, sizeof p.drum);
	p.echoTime = 3;
	p.echoFade = 4;
	p.mix[T_DRUMS] = {8, PAN_CENTRE, 0, 0, 0};
	for (int i = 0; i < 3; i++) p.addSynth(i); // lead, chords, bass
	p.mix[T_CHORDS].volume = 7;
}

// Drum rows: 'X' loud, 'x' normal, 'o' soft, '.' rest; repeated to fill the pattern.
static void beat(Pattern& p, DrumId d, const char* s) {
	for (int i = 0, n = strlen(s); i < p.steps(); i++) {
		char c = s[i % n];
		p.drums[d][i] = c == 'X' ? LEVEL_LOUD : c == 'x' ? LEVEL_MID : c == 'o' ? LEVEL_SOFT : LEVEL_OFF;
	}
}
struct Tune { uint8_t start, pitch, len; };
template <size_t N> static void melody(Pattern& p, const Tune (&t)[N], uint8_t level = LEVEL_MID) {
	for (auto& n : t) p.synth[0].add({n.start, n.pitch, n.len, level});
}
typedef uint8_t Chords[4][4]; // one per bar
static uint8_t fit(int start, int len) { return start + len > 4 * BAR ? 4 * BAR - start : len; } // no note outlasts its pattern
// The first `n` notes of each bar's chord, to a 16-step rhythm written like a drum row.
static void comp(Pattern& p, int t, const Chords& c, const char* rhythm, int len, int n = 4, int up = 0) {
	for (int s = 0; s < 4 * BAR; s++) {
		const char x = rhythm[s % BAR];
		if (x == '.') continue;
		for (int i = 0; i < n; i++) p.synth[t].add({uint8_t(s), uint8_t(c[s / BAR][i] + up), fit(s, len), uint8_t(x == 'X' ? LEVEL_LOUD : x == 'x' ? LEVEL_MID : LEVEL_SOFT)});
	}
}
// One chord note at a time: '0'..'3' from the bottom, '4'..'7' the same an octave higher.
static void arp(Pattern& p, int t, const Chords& c, const char* which, int len, int up) {
	for (int s = 0; s < 4 * BAR; s++) {
		const char x = which[s % BAR];
		if (x != '.') p.synth[t].add({uint8_t(s), uint8_t(c[s / BAR][(x - '0') % 4] + (x - '0') / 4 * 12 + up), fit(s, len), uint8_t(s % 4 ? LEVEL_SOFT : LEVEL_MID)});
	}
}
static void bass(Pattern& p, int t, const uint8_t (&root)[4], const char* rhythm, int len = 2) { // '0' root, '5' fifth, '1' octave up
	for (int s = 0; s < 4 * BAR; s++) {
		const char c = rhythm[s % BAR];
		if (c != '.') p.synth[t].add({uint8_t(s), uint8_t(root[s / BAR] + (c == '1' ? 12 : c == '5' ? 7 : 0)), fit(s, len), LEVEL_LOUD});
	}
}
// Six instruments from the presets, and the mixer: drums first, then {volume, pan} for each.
static void band(Project& p, const uint8_t (&kinds)[6], const uint8_t (&mix)[7][2]) {
	while (p.synths < 6) p.addSynth(0);
	for (int i = 0; i < 6; i++) p.synth[i] = PRESET[kinds[i]].sound;
	for (int i = 0; i < 7; i++) p.mix[i] = {mix[i][0], mix[i][1], 0, 0, 0};
}
// The notes starting at these steps slide in; the echo's length in steps, its fade, and how much each track sends.
static void slides(Pattern& p, int t, std::initializer_list<int> at) {
	for (int i = 0; i < p.synth[t].count; i++)
		for (int s : at) if (p.synth[t].notes[i].start == s) p.synth[t].notes[i].slide = 1;
}
static void echo(Project& p, int time, int fade, const uint8_t (&send)[7]) {
	p.echoTime = uint8_t(time);
	p.echoFade = uint8_t(fade);
	for (int i = 0; i < 7; i++) p.mix[i].echo = send[i];
}
template <size_t N> static void order(Project& p, const uint8_t (&o)[N]) { memcpy(p.song, o, N); p.songLen = N; }

const char* const DEMO_NAME[DEMOS] = {"BLUE SKY AQUARIUM", "GLASS GARDEN", "GLOSSY MORNING", "RAINY WINDOW", "PIXEL CHASE", "TEACUP WALTZ"};

// A swung waltz in D dorian with five instruments: shows off everything a project can set.
static void waltz(Project& p) {
	p.bpm = 104;
	p.meter = 1;
	p.swing = 6;
	p.swingWide = 1;
	p.root = 2;
	p.scale = 3;
	p.fold = 1;
	p.synth[0] = PRESET[7].sound; // flute
	p.synth[1] = PRESET[4].sound; // keys
	p.synth[2] = PRESET[12].sound; // sub
	p.addSynth(14); // harp
	p.addSynth(9);  // bells
	p.mix[T_CHORDS].pan = 3;
	p.mix[4].pan = 8;
	p.mix[5].pan = 2;
	p.mix[4].volume = 7;
	p.mix[5].volume = 6;
	p.drum[KICK].volume = 7;
	p.drum[SNARE].volume = 5;
	p.drum[HAT].volume = 5;
	const int bar = p.barSteps();
	for (auto& x : p.patterns) x.bar = bar;
	p.patternCount = 4;
	static const uint8_t chord[2][4][4] = {
		{{57, 60, 62, 65}, {55, 59, 62, 65}, {57, 60, 62, 65}, {55, 59, 62, 65}},
		{{53, 57, 60, 64}, {52, 55, 59, 62}, {50, 53, 57, 60}, {55, 57, 60, 64}},
	};
	static const uint8_t root[2][4] = {{38, 43, 38, 43}, {41, 40, 38, 45}};
	static const Tune song[2][16] = {
		{{0, 69, 4}, {4, 72, 2}, {6, 74, 2}, {8, 76, 4}, {12, 74, 6}, {18, 71, 2}, {20, 67, 4}, {24, 69, 4}, {28, 72, 2}, {30, 74, 2}, {32, 77, 4}, {36, 79, 8}, {44, 76, 4}},
		{{0, 81, 6}, {6, 79, 2}, {8, 76, 4}, {12, 79, 6}, {18, 76, 2}, {20, 74, 4}, {24, 77, 4}, {28, 76, 2}, {30, 74, 2}, {32, 72, 4}, {36, 76, 6}, {42, 74, 2}, {44, 72, 4}},
	};
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		int k = i == 2;
		for (int b = 0; b < 4; b++) {
			int at = b * bar;
			if (i) g.synth[2].add({uint8_t(at), root[k][b], 7, LEVEL_LOUD});
			for (int n = 0; n < 4; n++) {
				uint8_t c = chord[k][b][n];
				if (i) for (int s : {4, 8}) g.synth[1].add({uint8_t(at + s), c, 3, uint8_t(s == 4 ? LEVEL_MID : LEVEL_SOFT)});
				g.synth[3].add({uint8_t(at + n * 2), uint8_t(c + 12), 2, uint8_t(i ? LEVEL_SOFT : LEVEL_MID)});
				if (n < 2) g.synth[3].add({uint8_t(at + 8 + n * 2), uint8_t(chord[k][b][2 - n] + 12), 2, LEVEL_SOFT});
			}
			if (i != 1) g.synth[4].add({uint8_t(at), uint8_t(chord[k][b][3] + 24), 8, LEVEL_MID});
			if (!i) continue;
			g.drums[KICK][at] = LEVEL_LOUD;
			g.drums[SNARE][at + 4] = LEVEL_SOFT;
			g.drums[SNARE][at + 8] = LEVEL_MID;
			for (int s : {4, 6, 8, 10}) g.drums[HAT][at + s] = s % 4 ? LEVEL_SOFT : LEVEL_MID;
		}
		if (i == 1 || i == 2)
			for (const Tune& n : song[k]) if (n.len) g.synth[0].add({n.start, n.pitch, n.len, LEVEL_MID});
	}
	static const uint8_t order[] = {0, 1, 2, 1, 3, 2, 1, 0};
	memcpy(p.song, order, sizeof order);
	p.songLen = sizeof order;
}

// Glossy glass, dewdrops and a clear blue sky: bright major sevenths, marimba-like arpeggios, a bossa beat.
static void aquarium(Project& p) {
	p.bpm = 112;
	p.swing = 2;
	p.root = 5; // F major
	p.scale = 1;
	p.fold = 1;
	p.synth[0] = PRESET[7].sound;  // flute
	p.synth[1] = PRESET[8].sound;  // pad
	p.synth[2] = PRESET[12].sound; // sub
	p.addSynth(14); // harp, the running water
	p.addSynth(9);  // bells, the drops
	p.addSynth(4);  // keys, bossa chords
	p.synth[1].attack = 5;
	p.synth[3].release = 5;
	static const Channel mix[7] = {{6, 5, 0, 0, 0}, {7, 5, 0, 0, 0}, {6, 5, 0, 0, 0}, {6, 5, 0, 0, 0}, {6, 3, 0, 0, 0}, {6, 8, 0, 0, 0}, {6, 6, 0, 0, 0}};
	memcpy(p.mix, mix, sizeof mix);
	echo(p, 3, 5, {0, 4, 0, 0, 2, 6, 0});
	p.drum[SHAKER].volume = 5;
	p.drum[RIM].volume = 5;
	p.drum[HAT].volume = 5;
	p.drum[ZAP] = {8, 1, 4, 0}; // short and high: a water drop
	p.drum[BELL].volume = 4;
	p.drum[RIDE].volume = 4;

	static const uint8_t chord[2][4][4] = {
		{{62, 65, 69, 72}, {62, 64, 67, 69}, {60, 64, 67, 69}, {60, 64, 65, 69}}, // Bb maj9, C 6/9, A min7, D min9
		{{62, 65, 69, 70}, {62, 64, 69, 70}, {60, 64, 67, 69}, {60, 65, 67, 69}}, // G min9, C 13, F maj9, F add9
	};
	static const uint8_t root[2][4] = {{46, 48, 45, 50}, {43, 48, 41, 41}};
	static const Tune tune[2][20] = {
		{{0, 81, 3}, {3, 84, 3}, {6, 86, 4}, {12, 84, 2}, {14, 81, 2}, {16, 79, 6}, {22, 81, 2}, {24, 76, 6},
		 {32, 79, 3}, {35, 76, 3}, {38, 84, 6}, {44, 81, 2}, {46, 79, 2}, {48, 81, 8}, {58, 77, 2}, {60, 79, 2}, {62, 81, 2}},
		{{0, 82, 3}, {3, 81, 3}, {6, 77, 4}, {12, 74, 2}, {14, 77, 2}, {16, 81, 6}, {22, 79, 2}, {24, 74, 4}, {28, 76, 4},
		 {32, 79, 3}, {35, 81, 3}, {38, 84, 6}, {46, 86, 2}, {48, 88, 6}, {54, 86, 2}, {56, 84, 4}, {60, 79, 4}},
	};
	enum { INTRO, GROOVE, SKY, WATER, DRIFT };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == WATER || i == DRIFT;
		const bool band = i == GROOVE || i == SKY || i == WATER;
		for (int b = 0; b < 4; b++) {
			const uint8_t* c = chord[k][b];
			const int at = b * BAR;
			for (int n = 0; n < 4; n++) g.synth[1].add({uint8_t(at), c[n], 15, uint8_t(band ? LEVEL_SOFT : LEVEL_MID)});
			// ripples over two octaves of the chord
			static const uint8_t when[] = {0, 2, 3, 5, 6, 8, 10, 11, 13, 14}, which[] = {0, 2, 1, 3, 2, 4, 3, 5, 4, 2};
			for (int n = 0; n < 10; n++) {
				if (i == DRIFT && n % 3 == 2) continue;
				const int w = which[n];
				g.synth[3].add({uint8_t(at + when[n]), uint8_t(c[w % 4] + 12 + w / 4 * 12), 2, uint8_t(n % 5 ? LEVEL_SOFT : LEVEL_MID)});
			}
			// drops: two high notes that answer each other
			g.synth[4].add({uint8_t(at + (b & 1 ? 4 : 0)), uint8_t(c[3] + 12), 4, LEVEL_MID});
			g.synth[4].add({uint8_t(at + (b & 1 ? 7 : 3)), uint8_t(c[1] + 24), 6, LEVEL_SOFT});
			if (!band) continue;
			for (int s : {0, 3, 6, 10, 13})
				for (int n = 0; n < 3; n++) g.synth[5].add({uint8_t(at + s), c[n], 2, uint8_t(s ? LEVEL_SOFT : LEVEL_MID)});
			const int low = root[k][b], fifth = low + 7;
			g.synth[2].add({uint8_t(at), uint8_t(low), 5, LEVEL_LOUD});
			g.synth[2].add({uint8_t(at + 6), uint8_t(fifth), 2, LEVEL_MID});
			g.synth[2].add({uint8_t(at + 8), uint8_t(fifth), 4, LEVEL_LOUD});
			g.synth[2].add({uint8_t(at + 14), uint8_t(low), 2, LEVEL_MID});
		}
		beat(g, ZAP, i == INTRO || i == DRIFT ? "o.........o....................o" : "..............................o.");
		beat(g, SHAKER, i == DRIFT ? "o...o...o...o..." : "o.xoo.xoo.xoo.xo");
		if (i == INTRO) { g.drums[RIDE][0] = LEVEL_SOFT; continue; }
		beat(g, RIDE, "x...............................");
		if (!band) continue;
		beat(g, KICK, "X.....x.X.....x.");
		beat(g, RIM, "x..x..x...x..x..x..x..x...x..x..");
		beat(g, HAT, "....x.......x...");
		if (i == GROOVE) continue;
		beat(g, CLAP, "............o...");
		for (const Tune& n : tune[k]) if (n.len) g.synth[0].add({n.start, n.pitch, n.len, LEVEL_MID});
		k ? slides(g, 0, {16, 35, 48}) : slides(g, 0, {6, 38, 48});
	}
	static const uint8_t order[] = {INTRO, GROOVE, SKY, WATER, SKY, DRIFT, WATER, SKY, INTRO};
	memcpy(p.song, order, sizeof order);
	p.songLen = sizeof order;
}

// Slow and clear, like light through leaves: marimba, glass bells and strings in D.
static void garden(Project& p) {
	p.bpm = 92;
	p.root = 2;
	p.scale = p.fold = 1;
	band(p, {9, 8, 12, 3, 6, 14}, {{6, 5}, {7, 5}, {7, 5}, {5, 5}, {6, 3}, {5, 7}, {5, 7}});
	p.synth[0].release = 9;
	echo(p, 4, 5, {0, 5, 0, 0, 2, 2, 5});
	p.drum[HAT].volume = p.drum[SHAKER].volume = p.drum[RIM].volume = 4;
	p.drum[ZAP] = {9, 1, 4, 0};
	static const Chords a = {{61, 64, 66, 69}, {61, 62, 66, 69}, {59, 62, 66, 69}, {59, 62, 64, 69}};
	static const Chords b = {{59, 62, 66, 67}, {61, 64, 66, 67}, {61, 64, 66, 69}, {59, 62, 66, 69}};
	static const uint8_t low[2][4] = {{38, 47, 43, 45}, {40, 45, 42, 47}};
	static const Tune one[] = {{0, 85, 6}, {6, 81, 4}, {12, 78, 4}, {16, 81, 8}, {26, 83, 3}, {29, 85, 3}, {32, 86, 6}, {38, 85, 4}, {44, 81, 4}, {48, 83, 6}, {54, 81, 4}, {60, 76, 4}};
	static const Tune two[] = {{0, 83, 4}, {4, 86, 4}, {8, 90, 6}, {14, 88, 2}, {16, 85, 6}, {22, 83, 2}, {24, 81, 8}, {32, 85, 4}, {36, 88, 4}, {40, 90, 8}, {48, 86, 4}, {52, 85, 4}, {56, 83, 6}, {62, 81, 2}};
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const Chords& c = i == 2 ? b : a;
		comp(g, 1, c, "x...............", 16);
		arp(g, 3, c, i == 3 ? "0...2...1...3..." : "0.2.1.3.2.5.3.1.", 2, 12);
		beat(g, ZAP, "......o.....................o...");
		beat(g, SHAKER, "o...o...o...o...");
		if (i) arp(g, 5, c, "...4.....6....5.", 3, 12);
		if (i >= 2) comp(g, 4, c, "o...............", 16, 2, 12);
		slides(g, 4, {16, 32, 48}); // the strings lean from chord to chord
		if (i == 0 || i == 3) continue;
		bass(g, 2, low[i - 1], "0.........0..5..", 5);
		beat(g, KICK, "X.........x.....");
		beat(g, RIM, "....x.......x...");
		beat(g, HAT, "..o...o...o...o.");
		beat(g, RIDE, "o...............................");
		i == 1 ? melody(g, one) : melody(g, two);
	}
	order(p, {0, 1, 2, 1, 3, 2, 1, 0});
}

// The sunniest menu screen of 2007: a light house beat, plucks and glossy chords in E flat.
static void morning(Project& p) {
	p.bpm = 124;
	p.swing = 1;
	p.root = 3;
	p.scale = p.fold = 1;
	band(p, {3, 8, 2, 4, 9, 7}, {{6, 5}, {9, 5}, {6, 5}, {6, 5}, {7, 4}, {5, 8}, {6, 5}});
	p.synth[0].pluck = 5;
	echo(p, 3, 4, {0, 4, 0, 0, 1, 5, 5});
	p.drum[OPEN_HAT].volume = p.drum[SHAKER].volume = 5;
	p.drum[KICK].volume = 7;
	static const Chords a = {{60, 63, 67, 68}, {58, 62, 65, 70}, {58, 62, 65, 67}, {58, 60, 63, 67}};
	static const Chords b = {{60, 63, 67, 68}, {58, 62, 67, 68}, {58, 62, 65, 67}, {58, 60, 63, 67}};
	static const uint8_t low[2][4] = {{44, 46, 43, 48}, {41, 46, 39, 48}};
	static const Tune one[] = {{0, 79, 2}, {3, 82, 2}, {6, 84, 2}, {10, 82, 2}, {12, 79, 2}, {14, 75, 2}, {16, 77, 2}, {19, 79, 2}, {22, 82, 4}, {28, 79, 2}, {30, 77, 2}, {32, 74, 2},
		{35, 77, 2}, {38, 79, 2}, {42, 82, 2}, {44, 84, 2}, {46, 86, 2}, {48, 87, 3}, {51, 84, 3}, {54, 82, 4}, {60, 79, 4}};
	static const Tune two[] = {{0, 84, 3}, {3, 87, 3}, {6, 91, 4}, {12, 87, 2}, {14, 84, 2}, {16, 86, 3}, {19, 82, 3}, {22, 77, 6}, {32, 79, 3}, {35, 82, 3}, {38, 87, 6}, {44, 86, 2}, {46, 82, 2},
		{48, 84, 6}, {54, 82, 2}, {56, 79, 4}, {60, 77, 4}};
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const Chords& c = i == 2 ? b : a;
		comp(g, 1, c, "o...............", 15);
		comp(g, 3, c, "x..x..x...x..x..", 2, 3);
		arp(g, 4, c, "....5.......7...", 4, 12);
		beat(g, SHAKER, "o.oxo.oxo.oxo.ox");
		if (i == 0) continue;
		beat(g, OPEN_HAT, "..o...o...o...o.");
		beat(g, CLAP, "....x.......x...");
		if (i == 3) { // the lights go down for a moment; a flute takes over
			for (const Tune& n : one) if (n.start % 16 < 8) g.synth[5].add({n.start, n.pitch, fit(n.start, n.len + 2), LEVEL_MID});
			slides(g, 5, {6, 22, 38, 54});
			for (int s = 48; s < 64; s++) g.drums[SNARE][s] = s < 56 ? (s & 1 ? LEVEL_OFF : LEVEL_SOFT) : LEVEL_MID;
			continue;
		}
		beat(g, KICK, "X...X...X...X...");
		g.drums[CRASH][0] = LEVEL_SOFT;
		bass(g, 2, low[i - 1], "0..0..5.0..1..5.");
		i == 1 ? melody(g, one) : melody(g, two);
		if (i == 2) for (const Tune& n : two) if (n.len > 3) g.synth[5].add({n.start, uint8_t(n.pitch - 12), n.len, LEVEL_SOFT});
		if (i == 2) slides(g, 5, {22, 38, 48, 56});
	}
	order(p, {0, 1, 2, 1, 2, 3, 1, 2, 0});
}

// Homework, hot chocolate, rain on the glass: slow, swung and dusty.
static void rain(Project& p) {
	p.bpm = 78;
	p.swing = 6;
	p.root = 2;
	p.scale = 2;
	p.fold = 1;
	band(p, {13, 4, 12, 8, 9, 7}, {{6, 5}, {8, 4}, {7, 6}, {5, 5}, {5, 5}, {4, 8}, {6, 5}});
	p.drum[SHAKER] = {3, 5, 3, 0}; // the rain
	echo(p, 2, 5, {0, 3, 1, 0, 0, 6, 5});
	p.drum[HAT].volume = 4;
	p.drum[SNARE] = {3, 4, 6, 0};
	static const Chords a = {{62, 65, 69, 70}, {60, 64, 67, 69}, {62, 65, 69, 70}, {60, 64, 65, 69}};
	static const Chords b = {{62, 65, 69, 70}, {62, 64, 67, 70}, {60, 64, 67, 69}, {60, 64, 65, 69}};
	static const uint8_t low[2][4] = {{46, 45, 43, 38}, {43, 48, 41, 38}};
	static const Tune one[] = {{2, 77, 2}, {4, 81, 4}, {10, 79, 2}, {12, 77, 4}, {18, 76, 2}, {20, 79, 4}, {26, 76, 2}, {28, 72, 4}, {34, 74, 2}, {36, 77, 4}, {42, 76, 2}, {44, 74, 4}, {50, 69, 2}, {52, 72, 4}, {58, 74, 6}};
	static const Tune two[] = {{0, 82, 4}, {6, 81, 2}, {8, 77, 4}, {14, 74, 2}, {16, 76, 4}, {22, 79, 2}, {24, 74, 6}, {32, 72, 4}, {38, 76, 2}, {40, 79, 4}, {46, 77, 2}, {48, 77, 8}, {58, 76, 2}, {60, 74, 4}};
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const Chords& c = i == 2 ? b : a;
		beat(g, SHAKER, "ooxoooooxooooxoo");
		comp(g, 1, c, i == 0 ? "x..............." : "x......o..o.....", i == 0 ? 12 : 5);
		if (i != 1) arp(g, 4, c, "....6......4....", 4, 12);
		if (i == 0) continue;
		comp(g, 3, c, "o...............", 16, 3);
		beat(g, HAT, "x.xox.xox.xox.xo");
		beat(g, KICK, "X......x.x......");
		beat(g, SNARE, "....x.......x..o");
		bass(g, 2, low[i == 2], "0......0..5.....", 6);
		if (i == 1) melody(g, one);
		if (i == 2) melody(g, two);
		i == 1 ? slides(g, 0, {4, 20, 36, 52}) : slides(g, 0, {8, 24, 40}); // bent, like a guitar string
		if (i == 3) for (const Tune& n : one) if (n.start % 8 == 4) g.synth[5].add({n.start, n.pitch, fit(n.start, 6), LEVEL_MID});
	}
	order(p, {0, 1, 2, 1, 3, 2, 1, 0});
}

// Three lives left and the boss is right behind you.
static void chase(Project& p) {
	p.bpm = 156;
	p.root = 9;
	p.scale = 2;
	p.fold = 1;
	band(p, {0, 11, 2, 10, 3, 9}, {{7, 5}, {7, 5}, {5, 7}, {7, 5}, {5, 3}, {5, 4}, {5, 6}});
	p.drum[HAT].volume = 5;
	echo(p, 3, 4, {0, 3, 0, 0, 0, 5, 5});
	static const Chords a = {{57, 60, 64, 69}, {57, 60, 65, 69}, {55, 59, 62, 67}, {55, 59, 64, 67}};
	static const Chords b = {{57, 62, 65, 69}, {55, 59, 62, 67}, {55, 60, 64, 67}, {55, 59, 64, 67}};
	static const uint8_t low[2][4] = {{45, 41, 43, 40}, {38, 43, 48, 40}};
	static const Tune one[] = {{0, 81, 2}, {2, 84, 2}, {4, 88, 4}, {8, 86, 2}, {10, 84, 2}, {12, 83, 2}, {14, 84, 2}, {16, 81, 4}, {20, 77, 2}, {22, 81, 2}, {24, 84, 6}, {30, 81, 2}, {32, 83, 4},
		{36, 79, 2}, {38, 83, 2}, {40, 86, 6}, {46, 88, 2}, {48, 83, 8}, {56, 79, 2}, {58, 83, 2}, {60, 88, 4}};
	static const Tune two[] = {{0, 89, 4}, {4, 86, 2}, {6, 81, 2}, {8, 86, 6}, {14, 84, 2}, {16, 83, 4}, {20, 79, 2}, {22, 83, 2}, {24, 86, 8}, {32, 84, 2}, {34, 88, 2}, {36, 91, 4}, {40, 88, 2},
		{42, 84, 2}, {44, 79, 4}, {48, 83, 4}, {52, 84, 2}, {54, 83, 2}, {56, 79, 4}, {60, 76, 4}};
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const Chords& c = i == 2 ? b : a;
		arp(g, 1, c, "0123412301234123", 1, 12);
		beat(g, HAT, "x.x.x.x.x.x.x.x.");
		bass(g, 2, low[i == 2], i == 3 ? "0...0...0...0..." : "0.10.10.0.10.101", 1);
		if (i == 1 || i == 2) slides(g, 2, {13, 29, 45, 61});
		if (i == 0) { beat(g, KICK, "X...X...X...X..."); continue; }
		if (i == 3) { // hiding in the vents
			comp(g, 4, c, "x..x..x...x.....", 2, 3);
			arp(g, 5, c, "6.......5.......", 4, 12);
			beat(g, RIM, "x..x..x...x.x...");
			beat(g, ZAP, "................................................o...x...X.X.X.X.");
			continue;
		}
		comp(g, 3, c, "X.......x.....x.", 3, 3);
		beat(g, KICK, "X..xX..xX..xX.x.");
		beat(g, SNARE, "....X.......X...");
		beat(g, OPEN_HAT, "..............x.");
		g.drums[CRASH][0] = LEVEL_MID;
		for (int s = 60; s < 64; s++) g.drums[s & 1 ? TOM : SNARE][s] = LEVEL_MID;
		i == 1 ? melody(g, one) : melody(g, two);
		i == 1 ? slides(g, 0, {4, 24, 40, 60}) : slides(g, 0, {8, 24, 36, 48});
	}
	order(p, {0, 1, 1, 2, 1, 3, 2, 1, 2, 0});
}

void projectDemo(Project& p, int which) {
	static void (*const make[DEMOS])(Project&) = {aquarium, garden, morning, rain, chase, waltz};
	projectNew(p, DEMO_NAME[which]);
	strcpy(p.artist, "SHAKY RATTLE TEAM");
	make[which](p);
}

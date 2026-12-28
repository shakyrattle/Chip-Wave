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
const char* const KIT_NAME[KITS] = {"CLASSIC", "BREAKS", "HOUSE", "LO-FI", "ARCADE"};
const char* const RATE_NAME[RATES] = {"1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"};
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
	for (int t = 0; t < TRACKS; t++) if (swept(t)) return false;
	return true;
}
bool Pattern::swept(int t) const {
	for (int s = 0; s < steps(); s++) if (sweep[t][s]) return true;
	return false;
}
void Pattern::clear(int newBars) {
	uint8_t keep = bar;
	memset(static_cast<void*>(this), 0, sizeof *this);
	bar = keep;
	bars = newBars;
}
void Pattern::copyBar(int from, int to) {
	for (auto& d : drums) memcpy(d + to * bar, d + from * bar, bar);
	for (auto& w : sweep) memcpy(w + to * bar, w + from * bar, bar);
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
	for (auto& w : sweep) {
		memmove(w + lo, w + hi, end - hi);
		memset(w + end - bar, 0, bar);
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
	for (int t = 0; t < TRACKS; t++)
		for (int b = 0; b < bars; b++) memcpy(sweep[t] + b * nb, src.sweep[t] + b * old, fit);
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
	memset(part, 0, sizeof part);
	songLen = patternCount;
}
void ProjectHead::insertPart(int at, int pattern) {
	memmove(song + at + 1, song + at, songLen - at);
	memmove(part + at + 1, part + at, (songLen - at) * sizeof *part);
	song[at] = uint8_t(pattern);
	part[at] = 0;
	songLen++;
}
void ProjectHead::removePart(int at) {
	memmove(song + at, song + at + 1, songLen - at - 1);
	memmove(part + at, part + at + 1, (songLen - at - 1) * sizeof *part);
	part[--songLen] = 0;
}
void ProjectHead::movePart(int from, int to) {
	const int pattern = song[from], bits = part[from];
	removePart(from);
	insertPart(to, pattern);
	part[to] = uint16_t(bits);
}
// A fill takes over the last half bar of its part, and the next part comes in with a crash.
int Project::drumAt(int s, int d, int step) const {
	const Pattern& p = patterns[slot(s)];
	const int level = p.drums[d][step];
	if (!step && d == CRASH && s > 0 && partOf(s - 1) & PART_FILL && hitLevel(level) < LEVEL_MID) return LEVEL_MID;
	if (!(partOf(s) & PART_FILL)) return level;
	const int len = p.bar < 16 ? p.bar / 2 : 8, at = step - (p.steps() - len) + 8 - len;
	if (step < p.steps() - len) return level;
	static const char* const fills[4][3] = { // kick, snare, tom
		{"X...X...", "o.xoxxXX", "........"}, {"X.X.....", "x..xX...", ".....xXX"},
		{"X.....X.", "oooxxxXX", "........"}, {"X..X....", "X.x.....", "...x.xXX"},
	};
	const int row = d == KICK ? 0 : d == SNARE ? 1 : d == TOM ? 2 : -1;
	const char c = row < 0 ? '.' : fills[(s * 3 + slot(s)) % 4][row][at];
	return c == 'X' ? LEVEL_LOUD : c == 'x' ? LEVEL_MID : c == 'o' ? LEVEL_SOFT : LEVEL_OFF;
}
void Project::deletePattern(int d) {
	if (patternCount <= 1) return;
	for (int i = d; i + 1 < patternCount; i++) patterns[i] = patterns[i + 1];
	patternCount--;
	int n = 0;
	for (int i = 0; i < songLen; i++)
		if (song[i] != d) { part[n] = part[i]; song[n++] = song[i] > d ? song[i] - 1 : song[i]; }
	songLen = n;
}

void Project::addSynth(int preset) {
	if (synths >= SYNTHS) return;
	synth[synths] = PRESET[preset].sound;
	mix[1 + synths] = {8, PAN_CENTRE, 0, 0, 0};
	filter[1 + synths] = FILTER_OPEN;
	move[1 + synths] = MOTION_NONE;
	memset(label[synths], 0, sizeof label[0]);
	for (auto& p : part) p &= ~(1 << (1 + synths));
	for (auto& p : patterns) { p.synth[synths].count = 0; memset(p.sweep[1 + synths], 0, MAX_STEPS); }
	synths++;
}
bool Project::canShift(int t, int dir) const {
	for (int i = 0; i < patternCount; i++) {
		const NoteList& l = patterns[i].synth[t];
		for (int k = 0; k < l.count; k++) {
			const int to = l.notes[k].pitch + dir * 12;
			if (to < NOTE_MIN || to > NOTE_MAX) return false;
		}
	}
	return true;
}
bool Project::shiftOctave(int t, int dir) {
	if (!canShift(t, dir)) return false;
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
		filter[1 + i] = filter[2 + i];
		move[1 + i] = move[2 + i];
		memcpy(label[i], label[i + 1], sizeof label[0]);
		for (auto& p : patterns) { p.synth[i] = p.synth[i + 1]; memcpy(p.sweep[1 + i], p.sweep[2 + i], MAX_STEPS); }
	}
	for (auto& p : part) { // the mutes move along with their tracks
		const int low = p & ((1 << (1 + d)) - 1), high = (p & PART_TRACKS) >> (2 + d) << (1 + d);
		p = uint16_t((p & ~PART_TRACKS) | low | high);
	}
	synths--;
	memset(label[synths], 0, sizeof label[0]);
	mix[1 + synths] = {}; // a leftover solo would silence everyone else
	filter[1 + synths] = FILTER_OPEN;
	move[1 + synths] = MOTION_NONE;
	for (auto& p : patterns) { p.synth[synths].count = 0; memset(p.sweep[1 + synths], 0, MAX_STEPS); }
}

const char* noteLetter(int note) {
	static const char* n[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return n[note % 12];
}
int noteOctave(int note) { return note / 12 - 1; }

// ---------------------------------------------------------------- file format
// 0 "CWPJ"  4 u16 version  6 u16 header size (16)  8 u32 payload size  12 u32 payload CRC-32
// Version 8 payload, one byte per field (n = synths):
//   name[20], artist[20], bpm, meter, swing, swingWide, root, scale, fold, echoTime, echoFade, n, kit, patternCount, songLen, song[songLen], songLen x u16 PartBits,
//   12 x {tone, decay, volume, mute}, n x {kind, wave, attack, release, pluck, vibrato}, (1 + n) x {volume, pan, mute, solo, echo}, (1 + n) x {cutoff, reso, bite}, (1 + n) x {pump, wobble, rate, pitch}, n x label[11],
//   per pattern: bars, 12 x steps drum hits (level, roll, timing), n x {count, count x {start, pitch, len, level + 4 if it slides}},
//   (1 + n) x {0, or 1 and steps x sweep}
// Version 7 had no pump or wobble, and only levels for the drums. Version 6 had no kit, parts, filters or sweeps. // Version 5 had no echo and no slides. Version 4 had no artist. Version 3 had only the first 8 drums. Version 2 also had no meter..n (4/4, straight, no key, n = 3) and no kind or vibrato.
static constexpr uint16_t FILE_VERSION = 8;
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
	*p++ = pr.kit;
	*p++ = pr.patternCount;
	*p++ = pr.songLen;
	bytes(pr.song, pr.songLen);
	for (int i = 0; i < pr.songLen; i++) { *p++ = uint8_t(pr.part[i]); *p++ = uint8_t(pr.part[i] >> 8); }
	bytes(pr.drum, sizeof pr.drum); // these structs are all single bytes, so there is no padding
	bytes(pr.synth, pr.synths * sizeof(SynthSound));
	bytes(pr.mix, pr.tracks() * sizeof(Channel));
	bytes(pr.filter, pr.tracks() * sizeof(Filter));
	bytes(pr.move, pr.tracks() * sizeof(Motion));
	for (int i = 0; i < pr.synths; i++) bytes(pr.label[i], LABEL_LEN);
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
		for (int t = 0; t < pr.tracks(); t++) {
			const bool any = pat.swept(t);
			*p++ = any;
			if (any) bytes(pat.sweep[t], pat.steps());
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
static_assert(sizeof(Note) == 4 && sizeof(DrumSound) == 4 && sizeof(SynthSound) == 6 && sizeof(Channel) == 5 && sizeof(Filter) == 3 && sizeof(Motion) == 4);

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

static void readV2to8(Reader& r, Project& o, int version) {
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
		if (version >= 7) o.kit = r.take(0, KITS - 1);
	}
	o.patternCount = r.take(1, MAX_PATTERNS);
	o.songLen = r.take(0, MAX_SLOTS);
	memset(o.song, 0, sizeof o.song);
	for (int i = 0; i < o.songLen; i++) o.song[i] = r.take(0, o.patternCount - 1);
	if (version >= 7) for (int i = 0; i < o.songLen; i++) { const int low = r.take(0, 255); o.part[i] = uint16_t(low | r.take(0, PART_ALL >> 8) << 8); }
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
	if (version >= 7)
		for (int i = 0; i < o.tracks(); i++) {
			Filter& f = o.filter[i];
			f.cutoff = r.take(0, 10); f.reso = r.take(0, 10); f.bite = r.take(0, 10);
		}
	if (version >= 8)
		for (int i = 0; i < o.tracks(); i++) {
			Motion& m = o.move[i];
			m.pump = r.take(0, 10); m.wobble = r.take(0, 10); m.rate = r.take(0, RATES - 1); m.pitch = r.take(0, 1);
		}
	if (version >= 7)
		for (int i = 0; i < o.synths; i++) {
			bool over = false;
			for (int k = 0; k < LABEL_LEN; k++) { // only what the font can show, and nothing after the end
				const int c = r.take(0, 95);
				over |= c < 32;
				o.label[i][k] = over ? 0 : char(c);
			}
		}
	for (auto& p : o.patterns) p.bar = o.barSteps();
	for (int i = 0; i < o.patternCount && r.ok; i++) {
		Pattern& p = o.patterns[i];
		p.bars = r.take(1, MAX_BARS);
		for (int k = 0; k < drums; k++)
			for (int s = 0; s < p.steps(); s++) {
				const uint8_t v = r.take(LEVEL_OFF, version >= 8 ? hitMake(LEVEL_LOUD, ROLL_MAX, LATE) : int(LEVEL_LOUD));
				if (v && !hitLevel(v)) r.ok = false;
				p.drums[k][s] = v;
			}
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
		if (version >= 7)
			for (int t = 0; t < o.tracks() && r.ok; t++)
				if (r.take(0, 1)) for (int s = 0; s < p.steps(); s++) p.sweep[t][s] = r.take(0, SWEEP_MAX + 1);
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
	version == 1 ? readV1(r, out) : readV2to8(r, out, version);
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
	for (auto& f : p.filter) f = FILTER_OPEN;
	for (auto& m : p.move) m = MOTION_NONE;
	p.echoTime = 3;
	p.echoFade = 4;
	p.mix[T_DRUMS] = {8, PAN_CENTRE, 0, 0, 0};
	for (int i = 0; i < 3; i++) p.addSynth(i); // lead, chords, bass
	p.mix[T_CHORDS].volume = 7;
}

// Drum rows: 'X' loud, 'x' normal, 'o' soft, '.' rest; '2' '3' '4' a roll of that many, 't' a soft one of three;
// '<' normal and '(' soft but early, '>' and ')' late. Repeated to fill the pattern.
static void beat(Pattern& p, DrumId d, const char* s) {
	for (int i = 0, n = strlen(s); i < p.steps(); i++) {
		const char c = s[i % n];
		p.drums[d][i] = c == 'X' ? hitMake(LEVEL_LOUD) : c == 'x' ? hitMake(LEVEL_MID) : c == 'o' ? hitMake(LEVEL_SOFT) : c >= '2' && c <= '4' ? hitMake(LEVEL_MID, c - '0')
			: c == 't' ? hitMake(LEVEL_SOFT, 3) : c == '<' || c == '>' ? hitMake(LEVEL_MID, 1, c == '<' ? EARLY : LATE) : c == '(' || c == ')' ? hitMake(LEVEL_SOFT, 1, c == '(' ? EARLY : LATE) : 0;
	}
}
struct Tune { uint8_t start, pitch, len; };
template <size_t N> static void tune(Pattern& p, int track, const Tune (&t)[N], uint8_t level = LEVEL_MID) {
	for (auto& n : t) p.synth[track].add({n.start, n.pitch, n.len, level});
}
template <size_t N> static void melody(Pattern& p, const Tune (&t)[N]) { tune(p, 0, t); }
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
// How far each track ducks under the kick; and a wobble for one track.
static void pump(Project& p, const uint8_t (&depth)[7]) { for (int i = 0; i < 7; i++) p.move[i].pump = depth[i]; }
static void sway(Project& p, int track, int depth, int rate, bool pitch = false) { p.move[track] = {p.move[track].pump, uint8_t(depth), uint8_t(rate), pitch}; }
template <size_t N> static void order(Project& p, const uint8_t (&o)[N]) { memcpy(p.song, o, N); p.songLen = N; }

const char* const DEMO_NAME[DEMOS] = {"BLUE SKY AQUARIUM", "GLASS GARDEN", "GLOSSY MORNING", "RAINY WINDOW", "PIXEL CHASE",
	"DOLPHIN PLAZA", "DANDELION WIFI", "JUNGLE COMET", "LUCKY SEVENS", "LASER WAREHOUSE", "ROOFTOP SUNDAY", "LAST NIGHT BUS",
	"MIDNIGHT MARBLE", "POOLSIDE DISCO", "NEON CORNERSHOP", "VINYL WEATHER", "SATELLITE RUN", "PAPER TIGERS", "TEACUP WALTZ"};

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
		beat(g, SHAKER, i == DRIFT ? "o...o...o...o..." : "o.x)o.x)o.x)o.xt");
		if (i == INTRO) { g.drums[RIDE][0] = LEVEL_SOFT; continue; }
		beat(g, RIDE, "x...............................");
		if (!band) continue;
		beat(g, KICK, "X.....x.X.....x.");
		beat(g, RIM, "x..>..x...x..>..x..>..x...x..>..");
		beat(g, HAT, "....x.......x...");
		if (i == GROOVE) continue;
		beat(g, CLAP, "............o...");
		for (const Tune& n : tune[k]) if (n.len) g.synth[0].add({n.start, n.pitch, n.len, LEVEL_MID});
		k ? slides(g, 0, {16, 35, 48}) : slides(g, 0, {6, 38, 48});
	}
	static const uint8_t order[] = {INTRO, GROOVE, SKY, WATER, SKY, DRIFT, WATER, SKY, INTRO};
	memcpy(p.song, order, sizeof order);
	p.songLen = sizeof order;
	sway(p, 2, 4, 5); // the water moves
	sway(p, 1, 2, 3, true);
	pump(p, {0, 0, 3, 0, 2, 0, 2});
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
		beat(g, SHAKER, "o...)...o...)...");
		if (i) arp(g, 5, c, "...4.....6....5.", 3, 12);
		if (i >= 2) comp(g, 4, c, "o...............", 16, 2, 12);
		slides(g, 4, {16, 32, 48}); // the strings lean from chord to chord
		if (i == 0 || i == 3) continue;
		bass(g, 2, low[i - 1], "0.........0..5..", 5);
		beat(g, KICK, "X.........x.....");
		beat(g, RIM, "....x.......x...");
		beat(g, HAT, "..o...)...o...t.");
		beat(g, RIDE, "o...............................");
		i == 1 ? melody(g, one) : melody(g, two);
	}
	order(p, {0, 1, 2, 1, 3, 2, 1, 0});
	p.part[0] = PART_FADE_IN;
	p.part[7] = PART_FADE_OUT;
	sway(p, 2, 3, 5, true); // leans like an old tape
	sway(p, 6, 4, 4);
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
		beat(g, SHAKER, "o.oxo.oxo.oxo.o2");
		if (i == 0) continue;
		beat(g, OPEN_HAT, "..o...o...o...o.");
		beat(g, CLAP, "....x.......x...");
		if (i == 3) { // the lights go down for a moment; a flute takes over
			for (const Tune& n : one) if (n.start % 16 < 8) g.synth[5].add({n.start, n.pitch, fit(n.start, n.len + 2), LEVEL_MID});
			slides(g, 5, {6, 22, 38, 54});
			for (int s = 48; s < 64; s++) g.drums[SNARE][s] = s >= 56 ? hitMake(LEVEL_MID, s < 60 ? 1 : 2) : s & 1 ? hitMake(LEVEL_OFF) : hitMake(LEVEL_SOFT);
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
	pump(p, {0, 0, 6, 3, 4, 2, 0});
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
		comp(g, 3, c, "o...............", 16, 3);
		if (i == 0) continue;
		beat(g, HAT, "x.)ox.)ox.)ox.xt");
		beat(g, KICK, "X......x.x......");
		beat(g, SNARE, "....>.......>..)");
		bass(g, 2, low[i == 2], "0......0..5.....", 6);
		if (i == 1) melody(g, one);
		if (i == 2) melody(g, two);
		i == 1 ? slides(g, 0, {4, 20, 36, 52}) : slides(g, 0, {8, 24, 40}); // bent, like a guitar string
		if (i == 3) for (const Tune& n : one) if (n.start % 8 == 4) g.synth[5].add({n.start, n.pitch, fit(n.start, 6), LEVEL_MID});
	}
	order(p, {0, 1, 2, 1, 3, 2, 1, 0});
	sway(p, 2, 4, 4, true); // a cassette left in the sun
	pump(p, {0, 0, 3, 0, 5, 2, 0});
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
		beat(g, HAT, "x.x.x.x.x.x.x.x.x.x.x.2.x.x.x.4.");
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
		for (int s = 60; s < 64; s++) g.drums[s & 1 ? TOM : SNARE][s] = hitMake(LEVEL_MID, s & 1 ? 1 : 2);
		i == 1 ? melody(g, one) : melody(g, two);
		i == 1 ? slides(g, 0, {4, 24, 40, 60}) : slides(g, 0, {8, 24, 36, 48});
	}
	order(p, {0, 1, 1, 2, 1, 3, 2, 1, 2, 0});
	pump(p, {0, 0, 5, 3, 3, 0, 0});
}

// A sunny square with fountains and a glass dome: marimbas, a whistle and a bossa step in E.
static void plaza(Project& p) {
	p.bpm = 106;
	p.swing = 2;
	p.root = 4;
	p.scale = p.fold = 1;
	band(p, {7, 8, 2, 14, 9, 4}, {{8, 5}, {7, 5}, {5, 5}, {6, 5}, {9, 3}, {8, 8}, {8, 6}});
	p.synth[0].vibrato = 5; // somebody whistling
	p.synth[1].attack = 5;
	p.drum[ZAP] = {9, 1, 5, 0}; // bubbles
	p.drum[SHAKER].volume = p.drum[RIM].volume = 5;
	p.drum[HAT].volume = 4;
	p.drum[BELL] = {8, 3, 3, 0};
	echo(p, 3, 5, {1, 4, 0, 0, 2, 6, 1});
	static const Chords a = {{59, 63, 64, 68}, {59, 61, 64, 68}, {57, 61, 64, 68}, {57, 59, 63, 66}}; // E maj7, C# min7, A maj7, B 7
	static const Chords b = {{57, 61, 64, 68}, {59, 63, 66, 68}, {57, 61, 64, 66}, {57, 59, 64, 66}}; // A maj7, G# min7, F# min7, B 7sus
	static const uint8_t low[2][4] = {{40, 49, 45, 47}, {45, 44, 42, 47}};
	static const Tune one[] = {{0, 83, 3}, {3, 80, 3}, {6, 87, 6}, {14, 85, 2}, {16, 83, 3}, {19, 80, 3}, {22, 76, 6}, {32, 80, 3}, {35, 83, 3}, {38, 88, 6}, {46, 87, 2}, {48, 85, 4}, {54, 83, 2}, {56, 78, 6}};
	static const Tune two[] = {{0, 85, 3}, {3, 88, 3}, {6, 92, 6}, {14, 90, 2}, {16, 87, 6}, {22, 83, 2}, {24, 80, 6}, {32, 81, 3}, {35, 85, 3}, {38, 88, 6}, {46, 85, 2}, {48, 83, 6}, {54, 85, 2}, {56, 88, 3}, {59, 90, 5}};
	enum { FOUNTAIN, SQUARE, DOME, SHADE };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == DOME;
		const Chords& c = k ? b : a;
		comp(g, 1, c, i == FOUNTAIN || i == SHADE ? "x..............." : "o...............", 16);
		arp(g, 3, c, i == SHADE ? "0..2..3..5..3..." : "0.23.25.3.42.53.", 2, 12);
		beat(g, ZAP, i == FOUNTAIN ? "o.....o..............o..o......." : "..........................o..o..");
		beat(g, SHAKER, "o.xoo.xoo.xoo.xo");
		if (i == FOUNTAIN || i == SHADE) arp(g, 4, c, "......7.....6...", 4, 12);
		if (i == FOUNTAIN) continue;
		beat(g, RIM, "x..>..x...x..>..x..>...x..x...>.");
		bass(g, 2, low[k], i == SHADE ? "0.......5......." : "0.....5.5.....0.", i == SHADE ? 6 : 3);
		if (i == SHADE) { beat(g, BELL, "o...............o.......o......."); continue; }
		beat(g, KICK, "X.....x.X.....x.");
		beat(g, CLAP, "....o.......x...");
		beat(g, HAT, "..x...x...x...t.");
		comp(g, 5, c, "x..o..x...o..o..", 2, 3);
		if (k) { tune(g, 0, two); slides(g, 0, {6, 24, 38, 59}); arp(g, 4, c, "7...............", 8, 12); }
		else { tune(g, 0, one); slides(g, 0, {6, 22, 38, 56}); }
	}
	order(p, {FOUNTAIN, SQUARE, DOME, SQUARE, SHADE, DOME, SQUARE, FOUNTAIN});
	sway(p, 2, 4, 5);
	pump(p, {0, 0, 4, 2, 0, 0, 2});
}

// Green hills, a white tower, seeds drifting through a clean blue signal: airy and weightless in D lydian.
static void dandelion(Project& p) {
	p.bpm = 96;
	p.root = 2;
	p.scale = 5;
	p.fold = 1;
	band(p, {9, 8, 12, 3, 15, 6}, {{8, 5}, {9, 5}, {5, 5}, {5, 5}, {8, 4}, {4, 7}, {5, 5}});
	p.synth[0].release = 9;
	p.synth[0].pluck = 3;
	p.synth[3].release = p.synth[3].pluck = 5;
	p.drum[SNARE] = {6, 3, 5, 0};
	p.drum[KICK].volume = 7;
	p.drum[HAT].volume = p.drum[SHAKER].volume = 4;
	p.drum[ZAP] = {10, 2, 4, 0}; // the network says hello
	p.drum[RIDE].volume = 4;
	echo(p, 3, 7, {0, 6, 1, 0, 6, 3, 3});
	static const Chords a = {{61, 64, 66, 69}, {59, 64, 68, 69}, {61, 64, 66, 69}, {59, 62, 66, 69}}; // D maj9, E add11, D maj9, B min7
	static const Chords b = {{59, 62, 66, 69}, {61, 64, 66, 69}, {59, 62, 64, 68}, {61, 64, 68, 69}}; // B min7, F# min7, E 7, A maj7
	static const uint8_t low[2][4] = {{38, 40, 38, 47}, {47, 42, 40, 45}};
	static const Tune one[] = {{0, 81, 4}, {4, 85, 4}, {8, 88, 8}, {20, 83, 4}, {24, 80, 8}, {32, 81, 4}, {36, 85, 4}, {40, 90, 8}, {50, 88, 4}, {54, 85, 2}, {56, 83, 8}};
	static const Tune two[] = {{0, 90, 6}, {6, 86, 4}, {12, 83, 4}, {16, 85, 6}, {22, 81, 4}, {28, 78, 4}, {32, 80, 6}, {38, 83, 4}, {44, 86, 4}, {48, 85, 8}, {58, 88, 6}};
	enum { SEEDS, SIGNAL, HILLS, BREEZE };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == HILLS || i == BREEZE;
		const Chords& c = k ? b : a;
		comp(g, 1, c, "x...............", 16);
		arp(g, 3, c, i == SEEDS || i == BREEZE ? "0..4..2...5..3.." : "0.4.2.5.3.4.2.5.", 2, 12);
		beat(g, ZAP, "o.o.....................o.o...o.");
		if (i == SEEDS || i == BREEZE) for (int b = 0; b < 2; b++) g.synth[4].add({uint8_t(b * 32), uint8_t(b ? 85 : 81), 30, LEVEL_SOFT});
		if (i == SEEDS) continue;
		bass(g, 2, low[k], i == BREEZE ? "0..............." : "0.....0...5.....", i == BREEZE ? 14 : 5);
		beat(g, SHAKER, "o...o...o...o...");
		if (i == BREEZE) { tune(g, 0, two); slides(g, 0, {6, 22, 38}); while (g.synth[0].count > 6) g.synth[0].removeAt(g.synth[0].count - 1); continue; }
		beat(g, KICK, "X......x..x.....X..x......x.....");
		beat(g, SNARE, "....>..)....>..)....>..).o..>...");
		beat(g, HAT, "x.xox.xox.xo3.xo");
		beat(g, RIDE, "o...............................");
		if (i == HILLS) { tune(g, 0, two); comp(g, 5, c, "o...............", 16, 2, 12); slides(g, 5, {16, 32, 48}); }
		else tune(g, 0, one);
	}
	order(p, {SEEDS, SIGNAL, HILLS, SIGNAL, BREEZE, HILLS, SIGNAL, SEEDS});
	sway(p, 2, 3, 5, true);
	sway(p, 4, 4, 4);
	pump(p, {0, 0, 4, 2, 0, 0, 3});
}

// Night flight over the treetops: a chopped-up break at full speed, slow pads and a deep, sliding bass.
static void jungle(Project& p) {
	p.bpm = 168;
	p.swing = 1;
	p.root = 9;
	p.scale = 2;
	p.fold = 1;
	band(p, {7, 8, 12, 10, 9, 14}, {{9, 5}, {7, 5}, {5, 5}, {5, 5}, {6, 3}, {8, 8}, {6, 3}});
	p.synth[2].attack = 1;
	p.synth[3].pluck = 7;
	p.drum[SNARE] = {7, 4, 8, 0}; // tight and high, like an old record played too fast
	p.drum[KICK] = {6, 3, 8, 0};
	p.drum[RIDE].volume = 5;
	p.drum[HAT].volume = 4;
	p.drum[CRASH].volume = 5;
	echo(p, 3, 6, {0, 5, 0, 0, 6, 6, 3});
	static const Chords a = {{60, 64, 67, 71}, {60, 64, 67, 69}, {60, 64, 65, 69}, {59, 62, 64, 67}}; // A min9, A min7, F maj7, E min7
	static const Chords b = {{60, 65, 67, 69}, {59, 62, 67, 69}, {59, 60, 64, 67}, {59, 62, 64, 67}}; // F add9, G add9, C maj7, E min7
	static const uint8_t low[2][4] = {{45, 45, 41, 40}, {41, 43, 36, 40}};
	static const Tune one[] = {{0, 76, 6}, {6, 79, 4}, {12, 83, 10}, {24, 81, 6}, {32, 84, 6}, {38, 83, 4}, {44, 79, 8}, {54, 76, 8}};
	static const Tune two[] = {{0, 81, 4}, {4, 84, 4}, {8, 88, 8}, {18, 86, 4}, {22, 83, 8}, {32, 79, 4}, {36, 83, 4}, {40, 88, 8}, {50, 86, 4}, {54, 83, 4}, {58, 79, 6}};
	enum { MIST, BREAK, FLIGHT, CHOPS, CLEARING };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == FLIGHT;
		const Chords& c = k ? b : a;
		comp(g, 1, c, i == MIST || i == CLEARING ? "x..............." : "o...............", 16);
		arp(g, 5, c, i == MIST ? "0..2..4...3..2.." : "4..2..5...3..6..", 2, 12);
		beat(g, HAT, i == MIST ? "o...o...o...o..." : "..o...o...o...o.");
		if (i == MIST || i == CLEARING) {
			arp(g, 4, c, "......7.......5.", 6, 12);
			g.drums[CRASH][0] = LEVEL_SOFT;
			if (i == CLEARING) {
				tune(g, 0, one);
				slides(g, 0, {6, 38});
				bass(g, 2, low[0], "0...............", 14);
				beat(g, RIM, "x.....x...x.....");
				for (int s = 48; s < 64; s++) if (s % 2 == 0 || s >= 56) g.drums[SNARE][s] = s < 56 ? LEVEL_SOFT : s < 60 ? LEVEL_MID : LEVEL_LOUD;
			}
			continue;
		}
		// two bars of the break, then the answer: the last snare comes late and the kick trips over itself
		if (i != CHOPS) {
			beat(g, KICK,  "X.X.......xX....X.X.......xX....X.X.......X.......XX......X.....");
			beat(g, SNARE, "....X..o.o..X..t....X..o.o..X..o....X..o.o....X..o..X..o.3....X.");
			beat(g, RIDE,  "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.......");
		} else { // the same break, cut into pieces and glued back wrong
			beat(g, KICK,  "X.X...X.X.....x.X.X.......XX....X..X..X.....X.X.X.......X.......");
			beat(g, SNARE, "....X..o....X.3.....X.XoX..oX..t....X..o.oX.X......oXoXoX.x2X2X4");
			beat(g, RIDE,  "x.x.x.x.x.x.x.x.");
			beat(g, TOM,   "......................................................o...x.x.x.");
		}
		g.drums[CRASH][i == CHOPS ? 0 : 58] = LEVEL_MID;
		bass(g, 2, low[k], i == CHOPS ? "0.....0...1...5." : "..........0..5..", i == CHOPS ? 2 : 3);
		if (i != CHOPS) bass(g, 2, low[k], "0...............", 9);
		slides(g, 2, {13, 14, 29, 30, 45, 46, 61, 62});
		if (i == BREAK) arp(g, 4, c, "..........7..6..", 3, 12);
		if (i == CHOPS) comp(g, 3, c, "x..x..x.........", 2, 3);
		if (i == FLIGHT) {
			tune(g, 0, two);
			slides(g, 0, {8, 22, 40, 54});
		}
	}
	order(p, {MIST, BREAK, FLIGHT, CHOPS, FLIGHT, CLEARING, BREAK, CHOPS, FLIGHT, MIST});
	sway(p, 2, 5, 5);
	pump(p, {0, 0, 4, 3, 0, 0, 0});
}

// Velvet carpet, chandeliers and one last coin: a swinging trio, brass, and a machine that pays out.
static void casino(Project& p) {
	p.bpm = 138;
	p.swing = 6;
	p.swingWide = 1;
	band(p, {10, 4, 12, 5, 9, 10}, {{9, 5}, {7, 5}, {9, 3}, {6, 5}, {6, 6}, {8, 8}, {6, 7}});
	p.synth[0] = {10, WAVE_SOFT, 1, 3, 0, 4}; // a muted trumpet
	p.synth[2].pluck = 3;                     // fingers on a double bass
	p.synth[5].pluck = 5;
	p.drum[RIDE] = {6, 5, 8, 0};
	p.drum[HAT].volume = 6;
	p.drum[KICK].volume = 5;
	p.drum[SNARE] = {4, 3, 7, 0};
	p.drum[BELL].volume = 4;
	echo(p, 2, 2, {0, 2, 1, 0, 1, 5, 2});
	static const Chords a = {{53, 57, 60, 64}, {53, 57, 59, 64}, {52, 55, 59, 62}, {55, 58, 61, 64}}; // D min9, G 13, C maj9, A 7b9
	static const Chords b = {{57, 60, 64, 67}, {57, 60, 63, 66}, {55, 60, 64, 69}, {55, 58, 61, 64}}; // F maj9, F# dim, C 6 over G, A 7b9
	static const uint8_t walk[2][16] = {{38, 41, 45, 44, 43, 47, 50, 49, 48, 43, 40, 46, 45, 43, 40, 39}, {41, 45, 48, 41, 42, 45, 48, 44, 43, 48, 52, 46, 45, 49, 52, 39}};
	static const Tune one[] = {{0, 69, 2}, {2, 72, 2}, {4, 74, 2}, {6, 77, 4}, {10, 76, 2}, {12, 74, 2}, {14, 72, 2}, {16, 71, 4}, {22, 74, 2}, {24, 77, 2}, {26, 76, 4}, {30, 69, 2},
		{32, 67, 2}, {34, 71, 2}, {36, 76, 6}, {44, 74, 2}, {46, 76, 2}, {48, 73, 4}, {54, 70, 2}, {56, 76, 2}, {58, 79, 4}, {62, 77, 2}};
	static const Tune two[] = {{0, 81, 6}, {8, 79, 2}, {10, 76, 4}, {16, 78, 6}, {24, 75, 2}, {26, 72, 4}, {32, 76, 6}, {38, 79, 2}, {40, 84, 4}, {46, 81, 2}, {48, 82, 2}, {50, 79, 2}, {52, 76, 2}, {54, 73, 4}, {60, 70, 2}, {62, 71, 2}};
	static const uint8_t solo[32] = {74, 77, 81, 84, 88, 86, 84, 81, 83, 0, 86, 89, 88, 86, 83, 80, 79, 0, 83, 86, 84, 83, 79, 76, 73, 76, 79, 82, 85, 0, 82, 79};
	enum { DOORS, TABLE, HIGH, ORGAN, JACKPOT };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == HIGH;
		const Chords& c = k ? b : a;
		for (int n = 0; n < 16; n++) {
			if (i == JACKPOT && n >= 12) break; // everybody stops for the coins
			g.synth[2].add({uint8_t(n * 4), walk[k][n], 4, uint8_t(n % 2 ? LEVEL_MID : LEVEL_LOUD)});
			if (n % 4 == 3 && i >= HIGH) g.synth[2].add({uint8_t(n * 4 + 2), walk[k][n], 2, LEVEL_SOFT}); // a skip before the bar line
		}
		beat(g, RIDE, "x...X.).x...X.).");
		beat(g, HAT, "....x.......x...");
		if (i == DOORS) { // only bass, cymbal and a wink from the machines
			comp(g, 1, c, "......o.........", 3);
			arp(g, 4, c, "............4.6.", 2, 12);
			continue;
		}
		beat(g, KICK, "o...o...o...o...");
		beat(g, SNARE, i == ORGAN ? "......).......)...).......t....." "......o...o.......o.....o.x...x." : "......).......................t...");
		if (i == JACKPOT) {
			comp(g, 1, c, "x.....x.........", 3);
			comp(g, 5, c, "X.....X...x.....", 2, 3, 12);
			for (int d : {int(RIDE), int(HAT), int(KICK)}) for (int s = 50; s < 64; s++) g.drums[d][s] = LEVEL_OFF;
			g.drums[CRASH][48] = LEVEL_MID;
			static const uint8_t coin[] = {73, 76, 79, 82, 85, 88, 91, 94};
			for (int s = 0; s < 14; s++) g.synth[4].add({uint8_t(50 + s), coin[s % 8], 1, uint8_t(s % 2 ? LEVEL_MID : LEVEL_LOUD)});
			for (int s = 50; s < 64; s += 2) g.drums[BELL][s] = LEVEL_SOFT;
			tune(g, 0, one);
			while (g.synth[0].count && g.synth[0].notes[g.synth[0].count - 1].start >= 48) g.synth[0].removeAt(g.synth[0].count - 1);
			continue;
		}
		comp(g, 1, c, i == HIGH ? "x.....x.....o..." : "x.....o.........", i == HIGH ? 2 : 4);
		if (i == TABLE) { tune(g, 0, one); slides(g, 0, {6, 26, 36, 58}); }
		if (i == HIGH) {
			tune(g, 0, two);
			slides(g, 0, {16, 40, 54});
			comp(g, 5, c, "..........X...x.", 2, 3, 12);
		}
		if (i == ORGAN) {
			for (int s = 0; s < 32; s++) if (solo[s]) g.synth[3].add({uint8_t(s * 2), solo[s], 2, uint8_t(s % 4 == 3 ? LEVEL_LOUD : LEVEL_MID)});
			slides(g, 3, {8, 24, 56});
		}
	}
	order(p, {DOORS, TABLE, HIGH, TABLE, JACKPOT, ORGAN, HIGH, TABLE, JACKPOT, DOORS});
	sway(p, 4, 3, 1, true); // the spinning speaker of the organ
}

// Smoke machine, strobe, no windows: a hammering kick, a squelching acid line and big stabs.
static void warehouse(Project& p) {
	p.bpm = 140;
	p.root = 4;
	p.scale = 2;
	p.fold = 1;
	band(p, {11, 10, 2, 13, 3, 8}, {{9, 5}, {8, 5}, {6, 5}, {6, 5}, {7, 5}, {9, 7}, {5, 5}});
	p.synth[1] = {10, WAVE_SAW, 0, 3, 5, 0};
	p.synth[3] = {13, WAVE_SAW, 0, 1, 5, 0}; // the acid line
	p.drum[KICK] = {6, 6, 8, 0};
	p.drum[OPEN_HAT].volume = 6;
	p.drum[HAT].volume = 4;
	p.drum[ZAP].volume = 5;
	echo(p, 3, 5, {0, 4, 3, 0, 1, 5, 2});
	static const Chords a = {{59, 64, 67, 71}, {59, 64, 67, 71}, {62, 67, 71, 74}, {62, 66, 69, 74}}; // E min, E min, G, D
	static const Chords b = {{60, 64, 67, 72}, {62, 66, 69, 74}, {59, 64, 67, 71}, {62, 67, 71, 74}}; // C, D, E min, G
	static const uint8_t low[2][4] = {{40, 40, 43, 38}, {36, 38, 40, 43}};
	static const uint8_t acid[2][16] = {{52, 0, 52, 64, 0, 52, 55, 0, 52, 0, 62, 52, 0, 64, 59, 55}, {52, 52, 0, 64, 52, 0, 67, 66, 0, 52, 62, 0, 64, 52, 57, 59}};
	static const Tune riff[] = {{0, 83, 2}, {3, 83, 2}, {6, 86, 2}, {8, 88, 4}, {14, 86, 2}, {16, 83, 2}, {19, 81, 2}, {22, 78, 4}, {32, 83, 2}, {35, 83, 2}, {38, 86, 2}, {40, 91, 4}, {46, 90, 2}, {48, 88, 2}, {51, 86, 2}, {54, 83, 6}, {62, 81, 2}};
	enum { DOOR, ACID, RAVE, SMOKE, PEAK };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == RAVE || i == PEAK || i == SMOKE;
		const Chords& c = k ? b : a;
		if (i != RAVE)
			for (int s = 0; s < 64; s++)
				if (const int n = acid[s / 16 == 3 || i == PEAK][s % 16]) g.synth[3].add({uint8_t(s), uint8_t(n), 1, uint8_t(i == SMOKE ? LEVEL_SOFT : n > 60 ? LEVEL_LOUD : LEVEL_MID)});
		slides(g, 3, {3, 10, 14, 19, 26, 30, 35, 42, 46, 51, 55, 59, 63});
		if (i == SMOKE) { // the beat drops out, hands go up
			comp(g, 5, c, "x...............", 16);
			arp(g, 4, c, "0.2.4.2.5.4.2.3.", 2, 12);
			for (int s = 32; s < 64; s++) {
				if (s >= 48 || s % 2 == 0) g.drums[SNARE][s] = s < 48 ? LEVEL_SOFT : s < 56 ? LEVEL_MID : LEVEL_LOUD;
				if (s >= 48 && s % 4 == 0) g.drums[ZAP][s] = LEVEL_MID;
			}
			continue;
		}
		beat(g, KICK, "X...X...X...X...");
		beat(g, HAT, "x.o.x.o.x.o.x.2ox.o.x.o.x.o.x.4o");
		if (i == DOOR) { beat(g, RIM, "...x..x....x..x."); continue; }
		beat(g, OPEN_HAT, "..x...x...x...x.");
		beat(g, CLAP, "....X.......X...");
		bass(g, 2, low[k], i == ACID ? "..0...0...0...0." : ".00.000.000.001.", 1);
		if (i == ACID) continue;
		g.drums[CRASH][0] = LEVEL_MID;
		comp(g, 1, c, "X..X..X...X..X..", 2, 3);
		beat(g, RIDE, "o...o...o...o...");
		if (i == RAVE) arp(g, 4, c, "4.6.5.7.4.6.5.7.", 1, 0);
		if (i == PEAK) { tune(g, 0, riff); slides(g, 0, {8, 22, 40, 54}); }
		for (int s = 60; s < 64; s++) g.drums[SNARE][s] = hitMake(LEVEL_MID, s == 63 ? 4 : 1);
	}
	order(p, {DOOR, ACID, RAVE, ACID, SMOKE, PEAK, RAVE, PEAK, SMOKE, PEAK, DOOR});
	sway(p, 4, 6, 5); // the acid opens and closes over two bars
	pump(p, {0, 4, 5, 6, 3, 5, 9});
}

// Late sun, warm bricks, nowhere to be: deep chords, an organ bass and a lazy shuffle.
static void rooftop(Project& p) {
	p.bpm = 122;
	p.swing = 3;
	p.root = 0;
	p.scale = 2;
	p.fold = 1;
	band(p, {7, 4, 5, 8, 14, 6}, {{9, 5}, {7, 5}, {8, 5}, {9, 5}, {5, 5}, {8, 8}, {6, 3}});
	p.synth[2] = {5, WAVE_ORGAN, 0, 2, 2, 0}; // the organ plays the bass here
	p.drum[KICK] = {4, 5, 8, 0};
	p.drum[OPEN_HAT].volume = 5;
	p.drum[HAT].volume = p.drum[SHAKER].volume = 4;
	p.drum[RIM].volume = 5;
	echo(p, 3, 5, {0, 5, 4, 0, 1, 5, 2});
	static const Chords a = {{56, 60, 63, 67}, {55, 58, 62, 65}, {58, 62, 63, 67}, {58, 60, 63, 67}}; // Ab maj7, G min7, C min9, C min7
	static const Chords b = {{56, 60, 63, 67}, {58, 62, 65, 67}, {60, 63, 67, 68}, {58, 62, 65, 67}}; // F min9, G min7, Ab maj7, Bb 6
	static const uint8_t low[2][4] = {{44, 43, 48, 48}, {41, 43, 44, 46}};
	static const Tune one[] = {{4, 75, 3}, {7, 79, 5}, {14, 77, 2}, {16, 74, 6}, {26, 72, 2}, {28, 74, 4}, {36, 75, 3}, {39, 79, 5}, {46, 82, 2}, {48, 79, 8}, {58, 77, 2}, {60, 75, 4}};
	static const Tune two[] = {{0, 84, 4}, {6, 82, 2}, {8, 79, 6}, {16, 77, 3}, {19, 79, 3}, {22, 82, 6}, {32, 84, 4}, {38, 87, 2}, {40, 86, 4}, {46, 82, 2}, {48, 86, 6}, {54, 84, 2}, {56, 82, 6}};
	enum { STAIRS, SUN, SKYLINE, HAZE };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == SKYLINE;
		const Chords& c = k ? b : a;
		comp(g, 1, c, i == HAZE ? "x......x........" : k ? "X..x..x...x..x.." : "...X..x....x....", i == HAZE ? 4 : 2);
		beat(g, SHAKER, "o.xoo.xoo.xoo.xo");
		if (i == HAZE) { // everyone looks at the sunset
			comp(g, 3, c, "x...............", 16);
			arp(g, 4, c, "0.2.3.5.4.3.2.3.", 2, 12);
			tune(g, 0, one);
			slides(g, 0, {7, 39});
			beat(g, RIM, "................................................x..x..x...x.x.x.");
			continue;
		}
		beat(g, KICK, "X...X...X...X...");
		beat(g, RIM, "...)..)....)..t.");
		if (i == STAIRS) continue;
		beat(g, OPEN_HAT, "..x...x...x...x.");
		beat(g, CLAP, "....x.......x...............x.......x..o");
		beat(g, HAT, "o..)o..)o..)o..)");
		bass(g, 2, low[k], k ? "0..0..1...0..5.." : "0.....0..1.0..5.", 2);
		comp(g, 3, c, "o...............", 16, 3);
		if (i == SUN) arp(g, 4, c, "......5......4..", 3, 12);
		if (k) {
			tune(g, 0, two);
			slides(g, 0, {8, 22, 40, 56});
			comp(g, 5, c, "o...............", 16, 2, 12);
		}
	}
	order(p, {STAIRS, SUN, SKYLINE, SUN, HAZE, SKYLINE, SUN, SKYLINE, STAIRS});
	pump(p, {0, 0, 4, 4, 7, 2, 6});
	sway(p, 3, 2, 1, true);
}

// Wet streets and orange lights from the top deck: a skipping two-step beat under a bass that bends.
static void nightbus(Project& p) {
	p.bpm = 132;
	p.swing = 5;
	p.root = 5;
	p.scale = 2;
	p.fold = 1;
	band(p, {3, 5, 12, 8, 9, 7}, {{9, 5}, {9, 5}, {8, 5}, {6, 5}, {5, 5}, {7, 3}, {6, 6}});
	p.synth[0].vibrato = 2;
	p.synth[0].pluck = 4; // chopped like a voice
	p.synth[1].pluck = 6;
	p.synth[2] = {12, WAVE_TRIANGLE, 0, 2, 0, 1};
	p.drum[KICK] = {5, 4, 8, 0};
	p.drum[SNARE] = {7, 3, 6, 0};
	p.drum[RIM].volume = 6;
	p.drum[HAT].volume = p.drum[SHAKER].volume = 5;
	p.drum[OPEN_HAT].volume = 5;
	echo(p, 3, 5, {0, 6, 4, 0, 1, 6, 4});
	static const Chords a = {{56, 60, 63, 65}, {55, 58, 60, 63}, {56, 60, 63, 67}, {55, 58, 63, 65}}; // Db maj9, C min7, F min9, Eb add9
	static const Chords b = {{56, 58, 61, 65}, {55, 58, 60, 63}, {56, 60, 61, 65}, {55, 58, 60, 63}}; // Bb min7, C min7, Db maj7, C min7
	static const uint8_t low[2][4] = {{37, 36, 41, 39}, {46, 48, 37, 36}};
	static const Tune one[] = {{0, 84, 1}, {2, 84, 1}, {5, 87, 2}, {10, 84, 1}, {13, 80, 2}, {18, 79, 1}, {21, 82, 2}, {26, 84, 1}, {29, 79, 2}, {32, 84, 1}, {34, 84, 1}, {37, 87, 2}, {42, 89, 1}, {45, 87, 2}, {50, 82, 1}, {53, 79, 2}, {58, 77, 1}, {61, 75, 2}};
	static const Tune two[] = {{0, 77, 5}, {6, 80, 3}, {10, 82, 6}, {18, 79, 3}, {22, 75, 6}, {32, 80, 5}, {38, 84, 3}, {42, 87, 6}, {50, 84, 3}, {54, 82, 2}, {56, 79, 6}};
	enum { STOP, RIDE_ON, BRIDGE, WINDOW };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == BRIDGE;
		const Chords& c = k ? b : a;
		beat(g, HAT, "x.ox..3.x.ox.o2.");
		if (i == STOP || i == WINDOW) {
			comp(g, 3, c, "x...............", 16);
			tune(g, 0, one, i == STOP ? LEVEL_SOFT : LEVEL_MID);
			beat(g, RIM, "....x..o....x...");
			if (i == STOP) continue;
			arp(g, 4, c, "4.....6.....5...", 5, 12);
			bass(g, 2, low[0], "0...............", 14);
			beat(g, SNARE, "................................................x..x..x...x.xxxx");
			continue;
		}
		beat(g, KICK, "X.........x.....X......x..x.....X.........x..o..X......x..x.....");
		beat(g, SNARE, "....X..o....X.......X..o....X..o");
		beat(g, CLAP, "....>.......>...");
		beat(g, SHAKER, "o.x)o.x)o.x)o.x)");
		beat(g, OPEN_HAT, "..............x.");
		bass(g, 2, low[k], "0..0..1....0..1.", 2);
		slides(g, 2, {6, 14, 22, 30, 38, 46, 54, 62});
		comp(g, 1, c, k ? "..x..x....x..x.." : "..x..X......x...", 1);
		comp(g, 3, c, "o...............", 16, 3);
		if (k) {
			tune(g, 5, two);
			slides(g, 5, {6, 10, 22, 38, 42, 56});
		} else tune(g, 0, one);
	}
	order(p, {STOP, RIDE_ON, BRIDGE, RIDE_ON, WINDOW, BRIDGE, RIDE_ON, BRIDGE, STOP});
	pump(p, {0, 0, 4, 4, 7, 2, 2});
	sway(p, 4, 4, 4);
}
// The filter over a whole pattern: from one height to another (0 to 40), or swinging between two.
static void rise(Pattern& p, int track, int from, int to) {
	for (int s = 0, n = p.steps(); s < n; s++) p.sweep[track][s] = uint8_t(1 + from + (to - from) * s / (n - 1));
}
static void wobble(Pattern& p, int track, int len, int low, int high, int from = 0, int to = MAX_STEPS) { // opens and closes once every `len` steps
	for (int s = from; s < p.steps() && s < to; s++) {
		const int at = s % len * 2, up = at < len ? at : len * 2 - at;
		p.sweep[track][s] = uint8_t(1 + low + (high - low) * up / len);
	}
}
// Snares closing in on the next part.
static void roll(Pattern& p, int from) {
	for (int s = from; s < p.steps(); s++) {
		const int left = p.steps() - s;
		if (left > 16 ? s % 4 == 0 : left > 8 ? s % 2 == 0 : true) p.drums[SNARE][s] = left > 16 ? LEVEL_SOFT : left > 4 ? LEVEL_MID : LEVEL_LOUD;
	}
}

// Deep house: a dub chord that opens up over four bars, again and again.
static void marble(Project& p) {
	p.bpm = 124;
	p.swing = 2;
	p.root = 7;
	p.scale = 2;
	p.fold = 1;
	p.kit = 2;
	band(p, {3, 1, 2, 8, 9, 6}, {{10, 5}, {10, 5}, {10, 5}, {6, 5}, {5, 5}, {9, 7}, {6, 3}});
	p.synth[0].pluck = 5;
	p.synth[1] = {1, WAVE_SAW, 0, 3, 5, 0};
	p.filter[2] = {6, 4, 2};
	p.filter[3] = {5, 2, 4};
	p.drum[HAT].volume = p.drum[SHAKER].volume = 5;
	p.drum[OPEN_HAT].volume = p.drum[CLAP].volume = 6;
	echo(p, 3, 6, {0, 5, 6, 0, 1, 5, 2});
	static const Chords a = {{58, 62, 63, 67}, {57, 60, 62, 65}, {58, 62, 65, 69}, {58, 62, 65, 67}}; // C min9, D min7, G min9, G min7
	static const Chords b = {{58, 62, 63, 67}, {57, 60, 65, 67}, {58, 62, 65, 67}, {58, 62, 65, 69}}; // Eb maj7, F add9, G min7, Bb maj7
	static const uint8_t low[2][4] = {{36, 38, 43, 43}, {39, 41, 43, 46}};
	static const Tune one[] = {{0, 74, 2}, {3, 77, 3}, {8, 79, 4}, {14, 77, 2}, {16, 74, 3}, {19, 72, 3}, {24, 69, 6}, {32, 74, 2}, {35, 77, 3}, {40, 82, 4}, {46, 81, 2}, {48, 79, 6}, {56, 77, 3}, {60, 74, 3}};
	static const Tune two[] = {{0, 82, 3}, {3, 79, 3}, {8, 86, 6}, {16, 84, 3}, {19, 81, 3}, {24, 84, 6}, {32, 86, 3}, {35, 82, 3}, {40, 89, 6}, {48, 86, 6}, {56, 84, 3}, {60, 81, 3}};
	enum { DOORS, GROOVE, LIFT, FLOOR };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == FLOOR;
		const Chords& c = k ? b : a;
		comp(g, 1, c, k ? "X..x..x...x..x.." : "x..x......x.....", 2);
		beat(g, SHAKER, "o.x)o.x)o.x)o.x)");
		rise(g, 2, i == LIFT ? 6 : i == DOORS ? 4 : 18, i == LIFT ? 40 : i == DOORS ? 18 : 28);
		if (i == LIFT) {
			tune(g, 0, one);
			slides(g, 0, {3, 19, 35});
			comp(g, 3, c, "x...............", 16);
			rise(g, 4, 8, 40);
			roll(g, 32);
			beat(g, KICK, "X...X...X...X...X...X...X...X...X...X...X...X...................");
			continue;
		}
		beat(g, KICK, "X...X...X...X...");
		beat(g, HAT, "o.o.o.oxo.o.o2o.");
		if (i == DOORS) { beat(g, RIM, "...x..>....x..t."); continue; }
		beat(g, OPEN_HAT, "..x...x...x...x.");
		beat(g, CLAP, "....X.......X...");
		bass(g, 2, low[k], k ? "0..0..1...0..5.." : "0..0..0...1..0..", 2);
		if (i == GROOVE) arp(g, 4, c, "......7.....5...", 3, 12);
		if (!k) continue;
		tune(g, 0, two);
		slides(g, 0, {3, 19, 35});
		comp(g, 5, c, "o...............", 16, 2, 12);
		beat(g, RIDE, "..o...o...o...o.");
	}
	order(p, {DOORS, GROOVE, GROOVE, LIFT, FLOOR, FLOOR, GROOVE, LIFT, FLOOR, FLOOR, DOORS});
	p.part[1] = 1 << 5;
	p.part[2] = p.part[5] = p.part[8] = PART_FILL;
	p.part[6] = 1 << T_DRUMS | 1 << T_BASS;
	p.part[10] = PART_FADE_OUT;
	pump(p, {0, 2, 5, 5, 8, 3, 7});
	sway(p, 4, 4, 5);
}
// Disco through a filter: one guitar loop, and a hand on the cutoff.
static void poolside(Project& p) {
	p.bpm = 122;
	p.swing = 1;
	p.root = 5;
	p.scale = 1;
	p.fold = 1;
	p.kit = 2;
	band(p, {0, 13, 2, 6, 10, 9}, {{10, 5}, {8, 5}, {10, 4}, {7, 5}, {6, 6}, {7, 7}, {8, 3}});
	p.synth[0].vibrato = 2;
	p.synth[2] = {2, WAVE_SAW, 0, 2, 5, 0};
	p.filter[1] = {7, 5, 3}; // speaks a little, like a talk box
	p.filter[3] = {4, 4, 6};
	p.drum[OPEN_HAT].volume = 6;
	p.drum[HAT].volume = 5;
	p.drum[CRASH].volume = 6;
	echo(p, 2, 4, {0, 5, 2, 0, 3, 3, 5});
	static const Chords a = {{58, 62, 65, 69}, {57, 60, 64, 67}, {57, 60, 64, 65}, {55, 60, 64, 67}}; // Bb maj7, A min7, D min9, C
	static const Chords b = {{58, 62, 65, 69}, {58, 60, 64, 67}, {57, 60, 64, 65}, {57, 60, 62, 65}}; // G min9, C9, F maj7, D min7
	static const uint8_t low[2][4] = {{46, 45, 38, 36}, {43, 36, 41, 38}};
	static const Tune one[] = {{0, 81, 3}, {3, 84, 3}, {6, 86, 6}, {14, 84, 2}, {16, 81, 4}, {20, 79, 4}, {26, 76, 4}, {32, 77, 3}, {35, 81, 3}, {38, 84, 6}, {46, 81, 2}, {48, 79, 6}, {56, 76, 3}, {60, 79, 4}};
	enum { WATER, LOOP, DIVE, SPLASH };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == SPLASH;
		const Chords& c = k ? b : a;
		comp(g, 1, c, "X.xX..xX..X...x.", 1, 3);
		if (i == WATER) rise(g, 2, 3, 20);
		if (i == LOOP) wobble(g, 2, 32, 16, 34);
		if (i == DIVE) rise(g, 2, 30, 3);
		bass(g, 2, low[k], k ? "0.01..0.1.0..1.5" : "0..1..0.1..0.1.0", 1);
		if (i == DIVE) { // under water, then up for air
			comp(g, 3, c, "x...............", 16, 3, 12);
			rise(g, 4, 2, 40);
			rise(g, 3, 20, 2);
			beat(g, CLAP, "....x.......x...");
			roll(g, 40);
			continue;
		}
		beat(g, KICK, "X...X...X...X...");
		beat(g, HAT, "x.o.x.o.x.o.x.2o");
		if (i == WATER) continue;
		beat(g, OPEN_HAT, "..x...x...x...x.");
		beat(g, CLAP, "....X.......X...");
		comp(g, 4, c, k ? "x.....x..x......" : "..........x..x..", 2, 3);
		if (!k) { arp(g, 5, c, "4...6...5...7...", 3, 12); continue; }
		g.drums[CRASH][0] = LEVEL_MID;
		tune(g, 0, one);
		slides(g, 0, {3, 6, 20, 35, 38, 60});
		comp(g, 3, c, "o...............", 16, 3, 12);
	}
	order(p, {WATER, LOOP, SPLASH, SPLASH, DIVE, SPLASH, LOOP, DIVE, SPLASH, SPLASH, LOOP});
	p.part[1] = p.part[3] = p.part[6] = PART_FILL;
	p.part[2] = 1 << 4;
	p.part[10] = PART_FADE_OUT;
	pump(p, {0, 2, 7, 5, 9, 4, 5});
}
// Two-step: the kick skips, the bass answers, the organ keeps the shop open.
static void cornershop(Project& p) {
	p.bpm = 134;
	p.swing = 5;
	p.root = 0;
	p.scale = 2;
	p.fold = 1;
	p.kit = 2;
	band(p, {3, 5, 2, 8, 9, 7}, {{10, 5}, {10, 5}, {9, 4}, {6, 5}, {4, 5}, {8, 7}, {6, 6}});
	p.synth[0].pluck = 3;
	p.synth[1].pluck = 6;
	p.synth[2] = {2, WAVE_SAW, 0, 2, 0, 0};
	p.filter[3] = {3, 6, 7};
	p.drum[SNARE] = {7, 4, 7, 0};
	p.drum[RIM].volume = 6;
	p.drum[HAT].volume = p.drum[SHAKER].volume = 5;
	echo(p, 3, 5, {0, 5, 4, 0, 1, 6, 4});
	static const Chords a = {{58, 62, 63, 67}, {58, 62, 63, 67}, {56, 60, 63, 67}, {58, 62, 65, 67}}; // C min9 twice, Ab maj7, G min7
	static const Chords b = {{56, 60, 63, 67}, {56, 60, 62, 65}, {55, 58, 62, 65}, {55, 60, 62, 65}}; // F min9, Bb 9, Eb maj9, G sus
	static const uint8_t low[2][4] = {{36, 36, 44, 43}, {41, 46, 39, 43}};
	static const Tune one[] = {{0, 79, 1}, {3, 82, 1}, {6, 84, 2}, {11, 82, 1}, {14, 79, 2}, {19, 75, 1}, {22, 77, 2}, {27, 79, 2}, {32, 79, 1}, {35, 82, 1}, {38, 87, 2}, {43, 86, 1}, {46, 84, 2}, {51, 82, 1}, {54, 79, 2}, {59, 77, 1}, {62, 74, 2}};
	static const Tune two[] = {{0, 84, 4}, {6, 87, 2}, {8, 86, 6}, {16, 82, 4}, {22, 84, 2}, {24, 86, 6}, {32, 87, 4}, {38, 86, 2}, {40, 82, 6}, {48, 79, 4}, {54, 77, 2}, {56, 74, 6}};
	enum { SHUTTER, TILL, NIGHT, RAIN };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == NIGHT;
		const Chords& c = k ? b : a;
		beat(g, HAT, "x.ox..3.x.ox..xo");
		if (i == SHUTTER || i == RAIN) {
			comp(g, 1, c, "..x..x......x...", 2);
			comp(g, 3, c, "x...............", 16);
			beat(g, RIM, "....x..o....x..x");
			rise(g, 2, i == RAIN ? 6 : 10, i == RAIN ? 40 : 24);
			if (i == SHUTTER) continue;
			tune(g, 0, one);
			arp(g, 4, c, "4.....6.....5...", 5, 12);
			roll(g, 40);
			continue;
		}
		beat(g, KICK, "X.........X.....X.....x...X..x..");
		beat(g, SNARE, "....X..)....X.......X..)....X.ot");
		beat(g, CLAP, "....x.......x...");
		beat(g, SHAKER, "o.x)o.x)o.x)o.x)");
		beat(g, OPEN_HAT, "..............x.");
		bass(g, 2, low[k], "0..0..1....0..1.", 3);
		slides(g, 2, {6, 14, 22, 30, 38, 46, 54, 62});
		wobble(g, 3, 4, 8, 30, 12, 16); // the last beat of each other bar growls
		wobble(g, 3, 2, 8, 34, 44, 48);
		wobble(g, 3, 2, 8, 34, 60, 64);
		comp(g, 1, c, k ? "..x..x....x..x.." : "..x..X......x...", 1);
		comp(g, 3, c, "o...............", 16, 3);
		if (k) {
			tune(g, 5, two);
			slides(g, 5, {8, 24, 40, 56});
			g.drums[CRASH][0] = LEVEL_SOFT;
		} else tune(g, 0, one);
	}
	order(p, {SHUTTER, TILL, TILL, NIGHT, RAIN, TILL, NIGHT, NIGHT, RAIN, TILL, SHUTTER});
	p.part[1] = 1 << 1 | PART_FILL;
	p.part[3] = p.part[7] = PART_FILL;
	p.part[5] = 1 << 2;
	p.part[10] = PART_FADE_OUT;
	pump(p, {0, 0, 4, 4, 7, 2, 3});
}
// Speed garage: four on the floor, and a bass line that can't sit still.
static void vinyl(Project& p) {
	p.bpm = 136;
	p.swing = 4;
	p.root = 9;
	p.scale = 2;
	p.fold = 1;
	p.kit = 1;
	band(p, {11, 5, 2, 8, 3, 6}, {{10, 5}, {8, 5}, {9, 5}, {6, 5}, {4, 5}, {9, 7}, {5, 3}});
	p.synth[1].pluck = 5;
	p.synth[2] = {2, WAVE_SQUARE, 0, 2, 0, 0};
	p.filter[3] = {3, 7, 5};
	p.drum[KICK] = {5, 6, 8, 0};
	p.drum[OPEN_HAT].volume = 6;
	p.drum[HAT].volume = p.drum[SHAKER].volume = 5;
	echo(p, 3, 5, {0, 5, 4, 0, 1, 5, 3});
	static const Chords a = {{60, 64, 67, 69}, {60, 64, 67, 69}, {60, 64, 65, 69}, {59, 62, 64, 67}}; // A min7 twice, F maj7, G 6
	static const Chords b = {{57, 60, 64, 65}, {59, 62, 64, 67}, {57, 60, 64, 65}, {59, 62, 67, 69}}; // D min9, E min7, F maj7, G add9
	static const Tune warp[] = {{0, 45, 3}, {4, 45, 1}, {6, 57, 2}, {9, 55, 2}, {12, 52, 2}, {14, 48, 2}, {16, 45, 3}, {20, 45, 1}, {22, 52, 2}, {25, 50, 2}, {28, 48, 2}, {30, 43, 2},
		{32, 41, 3}, {36, 41, 1}, {38, 53, 2}, {41, 52, 2}, {44, 48, 2}, {46, 45, 2}, {48, 43, 3}, {52, 43, 1}, {54, 55, 2}, {57, 50, 2}, {60, 47, 2}, {62, 43, 2}};
	static const uint8_t low[4] = {38, 40, 41, 43};
	static const Tune one[] = {{0, 81, 2}, {3, 84, 2}, {6, 88, 4}, {12, 86, 2}, {14, 84, 2}, {18, 81, 4}, {24, 79, 4}, {32, 81, 2}, {35, 84, 2}, {38, 89, 4}, {44, 88, 2}, {46, 84, 2}, {50, 86, 6}, {58, 83, 4}};
	enum { NEEDLE, WARP, CHORUS, SCRATCH };
	p.patternCount = 4;
	for (int i = 0; i < 4; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == CHORUS;
		const Chords& c = k ? b : a;
		beat(g, SHAKER, "o.xoo.xoo.xoo.xo");
		comp(g, 1, c, i == NEEDLE ? "x..x..x..x..x..." : k ? "..x..x..x..x..x." : "...x..x....x....", 1);
		if (i == SCRATCH) { // the record is held back, then let go
			comp(g, 3, c, "x...............", 16);
			rise(g, 4, 6, 40);
			tune(g, 2, warp, LEVEL_SOFT);
			slides(g, 2, {6, 14, 22, 30, 38, 46, 54, 62});
			rise(g, 3, 0, 32);
			roll(g, 32);
			continue;
		}
		beat(g, KICK, "X...X...X...X...X...X...X...X..x");
		beat(g, HAT, "..o..o..o..o.t2.");
		if (i == NEEDLE) { beat(g, RIM, "...x..o....x..x."); rise(g, 2, 6, 34); continue; }
		beat(g, SNARE, "....X..).)..X..o....X..).)..X.t2");
		beat(g, OPEN_HAT, "..x...x...x...x.");
		if (k) bass(g, 2, low, "0..0..1..0..1.0.", 2);
		else tune(g, 2, warp, LEVEL_LOUD);
		slides(g, 2, {6, 14, 22, 30, 38, 46, 54, 62});
		wobble(g, 3, k ? 8 : 4, 6, k ? 26 : 32);
		comp(g, 3, c, "o...............", 16, 3);
		if (!k) { arp(g, 4, c, "......5......7..", 2, 12); continue; }
		tune(g, 0, one);
		slides(g, 0, {6, 38});
		comp(g, 5, c, "o...............", 16, 2, 12);
		g.drums[CRASH][0] = LEVEL_SOFT;
	}
	order(p, {NEEDLE, WARP, WARP, CHORUS, SCRATCH, WARP, CHORUS, WARP, SCRATCH, CHORUS, CHORUS, NEEDLE});
	p.part[1] = 1 << 4 | 1 << 5;
	p.part[2] = p.part[6] = p.part[9] = PART_FILL;
	p.part[11] = PART_FADE_OUT;
	pump(p, {0, 2, 5, 4, 7, 0, 6});
	sway(p, 2, 3, 3, true); // an uneven turntable
}
// Liquid drum and bass: warm chords, a hook to hum, and a beat that stays out of its way.
static void satellite(Project& p) {
	p.bpm = 172;
	p.root = 0;
	p.scale = 2;
	p.fold = 1;
	band(p, {0, 4, 2, 8, 9, 6}, {{10, 5}, {9, 5}, {10, 4}, {5, 5}, {5, 5}, {9, 7}, {7, 6}});
	p.synth[0] = {0, WAVE_PULSE, 2, 4, 2, 3};
	p.synth[1].release = 5;
	p.synth[2] = {2, WAVE_TRIANGLE, 0, 3, 0, 0};
	p.synth[3].attack = 4;
	p.synth[4].release = 6;
	p.filter[1] = {8, 1, 1};
	p.filter[2] = {7, 2, 3};
	p.filter[4] = {8, 1, 0};
	p.drum[KICK] = {5, 4, 9, 0};
	p.drum[SNARE] = {6, 5, 9, 0};
	p.drum[HAT].volume = p.drum[RIDE].volume = p.drum[SHAKER].volume = 5;
	p.drum[CRASH].volume = 5;
	echo(p, 3, 5, {0, 5, 3, 0, 1, 6, 2});
	static const Chords a = {{60, 63, 67, 70}, {58, 62, 65, 67}, {58, 60, 63, 67}, {58, 62, 65, 67}}; // Ab maj9, Bb 6, C min7, G min7
	static const Chords b = {{56, 60, 63, 67}, {58, 62, 65, 67}, {60, 63, 67, 70}, {60, 62, 65, 70}}; // F min9, G min7, Ab maj9, Bb add9
	static const uint8_t low[2][4] = {{44, 46, 48, 43}, {41, 43, 44, 46}};
	static const Tune hook[] = {{0, 79, 6}, {6, 82, 2}, {8, 84, 6}, {14, 82, 2}, {16, 77, 12}, {28, 79, 2}, {30, 82, 2}, {32, 79, 6}, {38, 75, 2}, {40, 79, 6}, {46, 84, 2}, {48, 82, 8}, {58, 79, 6}};
	static const Tune answer[] = {{0, 84, 6}, {6, 87, 6}, {12, 84, 4}, {16, 82, 6}, {22, 79, 2}, {24, 82, 8}, {32, 84, 6}, {38, 87, 6}, {44, 91, 4}, {48, 89, 8}, {56, 86, 4}, {60, 82, 4}};
	enum { COUNTDOWN, ORBIT, SIGNAL, FAR_SIDE, SILENCE };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == FAR_SIDE;
		const Chords& c = k ? b : a;
		comp(g, 3, c, i == COUNTDOWN || i == SILENCE ? "x..............." : "o...............", 16);
		arp(g, 4, c, i == SIGNAL ? "............7.5." : k ? "0.......5......." : "0.2.3.5...3.2...", i == SIGNAL || k ? 3 : 2, 12);
		if (i == COUNTDOWN || i == SILENCE) {
			comp(g, 1, c, i == COUNTDOWN ? "x.....x........." : "x...............", i == COUNTDOWN ? 4 : 12);
			beat(g, SHAKER, "o...o...o...o...");
			g.drums[CRASH][0] = LEVEL_SOFT;
			rise(g, 2, i == COUNTDOWN ? 20 : 8, i == COUNTDOWN ? 32 : 40);
			if (i == COUNTDOWN) { beat(g, RIM, "......................................................o...o.xx2."); continue; }
			tune(g, 0, hook, LEVEL_SOFT); // only the hook is left, and then everything comes back
			slides(g, 0, {8, 40});
			bass(g, 2, low[0], "0...............", 14);
			for (int s = 32; s < 64; s++) if (s >= 48 ? s % 2 == 0 : s % 4 == 0) g.drums[SNARE][s] = hitMake(s < 48 ? LEVEL_SOFT : LEVEL_MID, s < 56 ? 1 : s < 60 ? 2 : 4);
			continue;
		}
		beat(g, KICK,  "X.........X.....X.........X.....X.........X.....X..x......X.....");
		beat(g, SNARE, "....X.......X......)X.......X.......X.......X..o....X..).o..X..t");
		beat(g, HAT,   "x.o.x.ooo.o.x.o.x.o.x.o.x.o.x.t.");
		beat(g, SHAKER, "..)...)...)...).");
		if (i == ORBIT) g.drums[CRASH][0] = LEVEL_MID;
		else beat(g, RIDE, "x...x...x...x...");
		bass(g, 2, low[k], "0.........0.....", 6);
		bass(g, 2, low[k], i == ORBIT ? "......0.......5." : "......0...1...5.", 2);
		slides(g, 2, {14, 30, 46, 62});
		comp(g, 1, c, "...x..x....x....", 2);
		if (i == ORBIT) continue;
		k ? tune(g, 0, answer) : tune(g, 0, hook);
		k ? slides(g, 0, {6, 24, 38, 48}) : slides(g, 0, {8, 16, 40, 48});
		if (k) comp(g, 5, c, "o...............", 16, 2, 12);
	}
	order(p, {COUNTDOWN, ORBIT, SIGNAL, SIGNAL, FAR_SIDE, SILENCE, SIGNAL, FAR_SIDE, ORBIT, SILENCE, SIGNAL, FAR_SIDE, FAR_SIDE, COUNTDOWN});
	pump(p, {0, 0, 4, 4, 6, 2, 5});
	sway(p, 4, 3, 5);
	p.part[1] = p.part[4] = p.part[8] = p.part[12] = PART_FILL;
	p.part[2] = 1 << 6;
	p.part[13] = PART_FADE_OUT;
}
// Jungle on a worn-out tape: chopped breaks, a siren, a bass you feel before you hear it.
static void tigers(Project& p) {
	p.bpm = 162;
	p.swing = 1;
	p.root = 2;
	p.scale = 2;
	p.fold = 1;
	p.kit = 3;
	band(p, {11, 10, 12, 8, 7, 3}, {{10, 5}, {9, 6}, {10, 4}, {5, 5}, {4, 5}, {7, 5}, {9, 3}});
	p.synth[1] = {10, WAVE_SAW, 0, 3, 6, 0}; // the rave stab
	p.synth[2].release = 4;
	p.filter[2] = {6, 5, 4};
	p.filter[1] = {8, 5, 0};
	p.drum[SNARE] = {7, 4, 8, 0};
	p.drum[RIDE].volume = p.drum[HAT].volume = 5;
	echo(p, 3, 6, {1, 7, 5, 0, 1, 4, 4});
	static const Chords a = {{57, 60, 64, 65}, {57, 60, 64, 65}, {57, 58, 62, 65}, {55, 60, 62, 64}}; // D min9 twice, Bb maj7, C add9
	static const Chords b = {{57, 58, 62, 65}, {58, 62, 65, 69}, {57, 60, 62, 65}, {55, 57, 60, 64}}; // Bb maj7, G min9, D min7, A min7
	static const uint8_t low[2][4] = {{38, 38, 46, 36}, {46, 43, 38, 45}};
	static const Tune siren[] = {{0, 81, 3}, {3, 86, 3}, {6, 81, 3}, {9, 86, 5}, {32, 82, 3}, {35, 86, 3}, {38, 82, 3}, {41, 86, 5}};
	static const Tune one[] = {{0, 86, 4}, {4, 89, 4}, {8, 86, 6}, {18, 84, 2}, {20, 82, 8}, {32, 81, 4}, {36, 84, 2}, {38, 86, 8}, {50, 84, 4}, {54, 79, 8}};
	enum { TAPE, PROWL, POUNCE, SHREDS, GRASS };
	p.patternCount = 5;
	for (int i = 0; i < 5; i++) {
		Pattern& g = p.patterns[i];
		g.clear(4);
		const int k = i == POUNCE;
		const Chords& c = k ? b : a;
		if (i == TAPE || i == GRASS) {
			comp(g, 3, c, "x...............", 16);
			arp(g, 5, c, "4..6....5..7....", 3, 12);
			tune(g, 0, siren, LEVEL_SOFT);
			slides(g, 0, {3, 6, 9, 35, 38, 41});
			rise(g, 1, i == GRASS ? 14 : 10, i == GRASS ? 40 : 32);
			beat(g, RIM, "x.....x...x.....");
			if (i == GRASS) { roll(g, 32); bass(g, 2, low[0], "0...............", 14); }
			continue;
		}
		if (i == SHREDS) {
			beat(g, KICK,  "X.X...X.....X...X...X.....X.X...X.X...X..X..X...X.....X.........");
			beat(g, SNARE, "....X.oX..X..oX...X...XoX....oX.....X.oX..3.X.Xo..X.XoX.Xox2X2X4");
			beat(g, HAT,   "x.x.x.x.x.x.x.x.");
			beat(g, TOM,   "..............................xx..........................x.x...");
		} else {
			beat(g, KICK,  "X.X.......XX....X.X.......X.....X.X.......XX....X..X......X.....");
			beat(g, SNARE, "....X..o.o..X..o....X..o.o....X.....X..o.o..X..o..X...o.o.X...X.");
			beat(g, RIDE,  "x.x.x.x.x.x.x.x.");
			beat(g, SHAKER, "...)...)...)...t");
		}
		g.drums[CRASH][0] = LEVEL_SOFT;
		bass(g, 2, low[k], i == SHREDS ? "0..0......1..5.." : "0.........0..5..", i == SHREDS ? 3 : 8);
		slides(g, 2, {13, 29, 45, 61});
		if (i != POUNCE) comp(g, 1, c, i == SHREDS ? "X..X..X........." : "......x..x......", 2, 3);
		comp(g, 3, c, "o...............", 16, 3);
		if (i == SHREDS) { tune(g, 0, siren); slides(g, 0, {3, 6, 9, 35, 38, 41}); wobble(g, 1, 4, 14, 36); }
		if (k) { tune(g, 4, one); slides(g, 4, {4, 8, 20, 38, 54}); arp(g, 5, c, "..0...2...1...3.", 2, 12); }
	}
	order(p, {TAPE, PROWL, PROWL, POUNCE, SHREDS, POUNCE, GRASS, SHREDS, POUNCE, PROWL, SHREDS, TAPE});
	p.part[1] = 1 << 2;
	p.part[2] = p.part[5] = p.part[9] = PART_FILL;
	p.part[11] = PART_FADE_OUT;
	pump(p, {0, 0, 4, 3, 6, 0, 3});
	sway(p, 4, 5, 5);
}

void projectDemo(Project& p, int which) {
	static void (*const make[DEMOS])(Project&) = {aquarium, garden, morning, rain, chase, plaza, dandelion, jungle, casino, warehouse, rooftop, nightbus, marble, poolside, cornershop, vinyl, satellite, tigers, waltz};
	projectNew(p, DEMO_NAME[which]);
	strcpy(p.artist, "SHAKY RATTLE TEAM");
	make[which](p);
}

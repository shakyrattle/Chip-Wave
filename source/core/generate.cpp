#include "generate.h"
#include <cstdlib>
#include <cstring>
#include <initializer_list>

const char* const MOOD_NAME[MOODS] = {"HAPPY", "SAD", "EPIC", "DREAMY", "JAZZY", "GAME"};
const char* const RHYTHM_NAME[RHYTHMS] = {"HELD", "PULSE", "BOUNCE", "UPBEAT", "3-3-2", "GALLOP", "STRUM", "OOMPAH", "ARP", "WAVE", "FALL", "SPARK"};
const char* const STYLE_NAME[STYLES] = {"POP", "HOUSE", "HIP HOP", "TRAP", "FUNK", "BREAKS", "LATIN", "ARCADE"};

namespace {
struct Random {
	uint32_t s;
	explicit Random(uint32_t seed) : s(seed * 2654435761u ^ 0x9E3779B9u) { if (!s) s = 1; for (int i = 0; i < 4; i++) next(); }
	uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
	int below(int n) { return next() % n; }
};

constexpr int CHOICES = 4;
// Scale degrees (0 = the home chord) for keys with a major and with a minor third.
constexpr uint8_t PROGRESSION[2][MOODS][CHOICES][4] = {
	{
		{{0, 4, 5, 3}, {0, 3, 4, 3}, {0, 3, 5, 4}, {0, 0, 3, 4}}, // happy
		{{5, 3, 0, 4}, {0, 2, 5, 3}, {5, 2, 3, 0}, {1, 5, 3, 4}}, // sad
		{{5, 4, 3, 4}, {3, 4, 5, 0}, {5, 3, 4, 0}, {0, 4, 1, 3}}, // epic
		{{0, 2, 3, 3}, {3, 0, 3, 4}, {0, 5, 2, 3}, {3, 2, 1, 0}}, // dreamy
		{{1, 4, 0, 5}, {0, 5, 1, 4}, {2, 5, 1, 4}, {3, 2, 1, 0}}, // jazzy
		{{3, 4, 2, 5}, {3, 4, 5, 5}, {0, 4, 3, 4}, {5, 3, 4, 0}}, // game
	},
	{
		{{0, 6, 5, 6}, {0, 2, 6, 3}, {2, 6, 0, 5}, {0, 3, 6, 2}},
		{{0, 5, 2, 6}, {0, 3, 5, 4}, {0, 4, 5, 3}, {0, 6, 5, 4}},
		{{0, 5, 6, 0}, {5, 6, 0, 0}, {0, 2, 5, 6}, {0, 6, 5, 5}},
		{{0, 2, 5, 3}, {5, 2, 0, 6}, {0, 5, 3, 3}, {5, 4, 3, 0}},
		{{1, 4, 0, 0}, {0, 3, 6, 2}, {3, 6, 2, 5}, {0, 5, 1, 4}},
		{{5, 6, 4, 0}, {5, 6, 0, 2}, {0, 6, 5, 6}, {0, 5, 6, 2}},
	},
};

int semitone(int scale, int degree) {
	for (int s = 0, n = degree % 7;; s++)
		if (SCALE[scale].notes >> s & 1 && !n--) return s + degree / 7 * 12;
}
int noteCount(int scale) { return __builtin_popcount(SCALE[scale].notes); }
}

void ChordGen::useKey(const ProjectHead& p) {
	if (!p.scale) { // free choice of root; the mood decides between major and minor
		scale = mood == 1 || mood == 2 ? 2 : 1;
		return;
	}
	root = p.root;
	// Chords need seven notes, so the smaller scales borrow from the one they are part of.
	scale = noteCount(p.scale) == 7 ? p.scale : SCALE[p.scale].notes >> 4 & 1 ? 1 : 2;
}
void ChordGen::roll(uint32_t seed) {
	const auto& set = PROGRESSION[SCALE[scale].notes >> 4 & 1 ? 0 : 1][mood];
	if (locked == 15) return;
	Random r(seed);
	const int first = r.below(CHOICES);
	uint8_t was[4];
	memcpy(was, degree, 4);
	for (int i = 0; i < CHOICES && !memcmp(was, degree, 4); i++)
		for (int c = 0; c < 4; c++)
			if (!(locked >> c & 1)) degree[c] = set[(first + i) % CHOICES][c];
	if (memcmp(was, degree, 4)) return;
	int c = r.below(4); // the locks left nothing new to pick from
	while (locked >> c & 1) c = (c + 1) % 4;
	rollOne(c, seed);
}
void ChordGen::rollOne(int c, uint32_t seed) {
	Random r(seed + c);
	const int was = degree[c], first = r.below(7);
	for (int i = 0; i < 7; i++) {
		const int d = (first + i) % 7;
		if (d == was || (c && d == degree[c - 1]) || (c < 3 && d == degree[c + 1])) continue;
		if (semitone(scale, d + 4) - semitone(scale, d) != 7) continue; // skip the tense, unstable ones
		degree[c] = d;
		return;
	}
}
int ChordGen::tones(int c, uint8_t (&out)[4]) const {
	for (int i = 0; i < 4; i++) out[i] = semitone(scale, degree[c] + i * 2);
	return voices;
}
const char* ChordGen::quality(int c) const {
	uint8_t t[4];
	tones(c, t);
	const int third = t[1] - t[0], fifth = t[2] - t[0], seventh = t[3] - t[0];
	if (voices == 1) return "ROOT";
	const bool seven = voices == 4;
	if (fifth == 7) {
		if (third == 4) return !seven ? "MAJOR" : seventh == 11 ? "MAJ 7" : "7TH";
		return !seven ? "MINOR" : seventh == 10 ? "MIN 7" : "MIN MAJ7";
	}
	if (fifth == 6) return seven ? "DIM 7" : "DIM";
	return seven ? "AUG 7" : "AUG";
}

void ChordGen::voice(int centre, uint8_t (&out)[4][4]) const {
	int before[4] = {};
	for (int c = 0; c < 4; c++) {
		uint8_t t[4];
		const int n = tones(c, t);
		int best = 1 << 30, pick[4] = {};
		for (int inversion = 0; inversion < n; inversion++)
			for (int octave = 0; octave < 10; octave++) {
				int v[4], sum = 0, cost = 0;
				bool fits = true;
				for (int i = 0; i < n; i++) { // the lowest `inversion` tones move up an octave
					const int j = (i + inversion) % n;
					v[i] = root + t[j] + octave * 12 + (j < inversion ? 12 : 0);
					sum += v[i];
					fits &= v[i] >= NOTE_MIN && v[i] <= NOTE_MAX;
				}
				if (!fits) continue;
				cost = abs(sum - centre * n) * (c && n > 1 ? 1 : 4);
				if (!c && inversion) cost += 1000; // start from the root
				for (int i = 0; c && i < n; i++) cost += abs(v[i] - before[i]) * (n > 1 ? 3 : 0);
				if (cost < best) { best = cost; memcpy(pick, v, sizeof v); }
			}
		for (int i = 0; i < 4; i++) { out[c][i] = i < n ? pick[i] : 0; before[i] = pick[i]; }
	}
}

void ChordGen::apply(Pattern& p, int synth, const ProjectHead& head) const {
	const int bar = p.bar;
	NoteList& l = p.synth[synth];
	l.count = 0;
	uint8_t chord[4][4];
	voice(PRESET[head.synth[synth].kind].low + 7, chord);

	const int beat = head.beatSteps() < 4 ? 4 : head.beatSteps();
	const int half = (bar / head.beatSteps() + 1) / 2 * head.beatSteps(); // the second chord starts on a beat
	// How long a chord starting at step s lasts; negative = a light touch on the lowest note only.
	auto hit = [&](int s, int from, int to) {
		const int inBeat = s % beat;
		switch (rhythm) {
		case 0: return s == from ? to - s : 0;
		case 1: return inBeat == 0 ? beat * 3 / 4 : 0;
		case 2: return (bar <= 16 ? 0x4449u : 0x109109u) >> s & 1 ? 2 : 0; // sparser in the long bars, where it would crowd
		case 3: return inBeat == beat / 2 ? beat / 2 : 0;
		case 4: { const int k = (s - from) % 8; return k == 0 || k == 3 ? 3 : k == 6 ? 2 : 0; }
		case 5: return inBeat == 0 ? beat / 2 : inBeat == beat / 2 || inBeat == beat / 2 + 1 ? -1 : 0;
		}
		return 0;
	};
	auto region = [&](int s, int& from, int& to) {
		const bool second = perBar == 2 && s >= half;
		from = second ? half : 0;
		to = perBar == 2 && !second ? half : bar;
		return second;
	};
	// A track holds MAX_NOTES, so busy rhythms in long patterns use smaller chords instead of running out.
	int full = 0, light = 0, size = voices;
	for (int s = 0, from, to; s < bar; s++) {
		region(s, from, to);
		const int len = hit(s, from, to);
		full += len > 0;
		light += len < 0;
	}
	while (size > 1 && full * size + light > MAX_NOTES / p.bars) size--;

	for (int b = 0; b < p.bars; b++) {
		int arp = 0, last = 0;
		Random spark(b % 2 + 11);
		for (int s = 0, from, to; s < bar; s++) {
			const int c = (b * perBar + region(s, from, to)) % 4, at = b * bar + s;
			const uint8_t level = s == from ? LEVEL_LOUD : LEVEL_MID;
			auto play = [&](int pitch, int len, int lv) {
				if (len > to - s) len = to - s;
				if (pitch > NOTE_MAX) pitch -= 12;
				l.add({uint8_t(at), uint8_t(pitch), uint8_t(len), uint8_t(lv)});
			};
			if (rhythm == 6) { // strummed: one note a step, all of them held
				if (s - from < voices) play(chord[c][s - from], to - s, level);
			} else if (rhythm == 7) { // the lowest note on the beat, the rest in between
				if (s % beat == 0) play(chord[c][0], beat / 2, level);
				else if (s % beat == beat / 2) {
					if (voices == 1) play(chord[c][0] + 12, beat / 2, LEVEL_MID);
					for (int i = 1; i < voices; i++) play(chord[c][i], beat / 2, LEVEL_MID);
				}
			} else if (rhythm < FIRST_ARP) {
				const int len = hit(s, from, to);
				if (len < 0) play(chord[c][0], -len, LEVEL_SOFT);
				else if (len) for (int i = 0; i < size; i++) play(chord[c][i], len, level);
			} else { // one note at a time, through the chord and its octave
				if (s == from) arp = 0;
				if ((s - from) % speed) continue;
				const int n = voices + 1, up = arp % n, there = arp % (2 * n - 2);
				int k = rhythm == 8 ? up : rhythm == 9 ? (there < n ? there : 2 * n - 2 - there) : n - 1 - up;
				if (rhythm == 11) k = arp ? (last + 1 + spark.below(n - 1)) % n : 0; // never the same note twice
				last = k;
				arp++;
				play(k == voices ? chord[c][0] + 12 : chord[c][k], speed, level);
			}
		}
	}
}

// ---------------------------------------------------------------- drums
namespace {
// 'X' loud, 'x' normal, 'o' soft; 'a' often, 'b' sometimes, 'c' rarely (more with ENERGY).
struct Row { uint8_t drum; const char* steps; };
const Row BEAT[STYLES][6] = {
	{{KICK, "X.....b.X.a...c."}, {SNARE, "....X..c....X..b"}, {HAT, "xcxbxcxbxcxbxcxb"}, {OPEN_HAT, "..............b."}, {CLAP, "....b.......b..."}, {}},
	{{KICK, "X...X...X...X..c"}, {CLAP, "....X.......X..."}, {OPEN_HAT, "..x...x...x...x."}, {HAT, "b.cbb.cbb.cbb.cb"}, {SHAKER, "aobabobaaobabobb"}, {RIM, "...c..b....c..b."}},
	{{KICK, "X..c...ax.a....b"}, {SNARE, "....X..b.c..X..c"}, {HAT, "x.xcx.xbx.xcx.xb"}, {OPEN_HAT, "......c.......b."}, {RIM, "...b.......b...."}, {}},
	{{KICK, "X..b..a...x..b.."}, {CLAP, "........X......."}, {SNARE, "........x.....bc"}, {HAT, "xbxax.xaxbxax.aa"}, {OPEN_HAT, "..........b....."}, {TOM, ".............c.b"}},
	{{KICK, "X.a...b...X..b.."}, {SNARE, "....X..o.o..X..o"}, {HAT, "xoxoxoxoxoxoxoxo"}, {OPEN_HAT, ".......b......a."}, {BELL, "b...b...b...b..."}, {}},
	{{KICK, "X.X....c..Xa...."}, {SNARE, "....X..a.a..X..b"}, {RIDE, "x.x.x.x.x.x.x.x."}, {HAT, "...b...b...b...b"}, {OPEN_HAT, "..........b....."}, {}},
	{{KICK, "X..aX..aX..aX..a"}, {RIM, "X..X..X...X.X..."}, {SHAKER, "xoxoxoxoxoxoxoxo"}, {TOM, "......a.......ab"}, {BELL, "b.b..b.bb.b..b.b"}, {CLAP, "....b.......b..."}},
	{{KICK, "X...X...X...X.b."}, {SNARE, "....X.......X.bb"}, {HAT, "x.xcx.xcx.xcx.xc"}, {ZAP, "......c.......a."}, {TOM, "..........b.b..."}, {BELL, "a.......c......."}},
};
}

void DrumGen::apply(Pattern& p, const ProjectHead& head) const {
	memset(p.drums, 0, sizeof p.drums);
	const int bar = p.bar, beat = head.beatSteps();
	for (int b = 0; b < p.bars; b++) {
		for (const Row& row : BEAT[style]) {
			if (!row.steps) continue;
			// Bars 1 and 3 share their dice, so the beat has a shape; 2 and 4 answer it.
			Random r(seed * 977 + (b % 2) * 31 + row.drum + 1);
			for (int s = 0; s < bar; s++) {
				int at = s % 16;
				if (beat == 6) { // 6/8, 9/8, 12/8: put the beat on every sixth step, and the "and" in the middle
					if (s % 3) { r.next(); continue; }
					at = s / 6 % 4 * 4 + s % 6 / 3 * 2;
				}
				const int dice = r.below(100), odds = energy * 10;
				int level = LEVEL_OFF;
				switch (row.steps[at]) {
				case 'X': level = LEVEL_LOUD; break;
				case 'x': level = LEVEL_MID; break;
				case 'o': level = energy >= 2 ? LEVEL_SOFT : LEVEL_OFF; break;
				case 'a': level = dice * 10 < odds * 14 ? LEVEL_MID : LEVEL_OFF; break;
				case 'b': level = dice * 10 < odds * 8 ? LEVEL_SOFT : LEVEL_OFF; break;
				case 'c': level = dice * 10 < odds * 4 ? LEVEL_SOFT : LEVEL_OFF; break;
				}
				p.drums[row.drum][b * bar + s] = level;
			}
		}
		if (beat == 6) // the lilt: eighth-note hats
			for (int s = 0; s < bar; s += 2) p.drums[HAT][b * bar + s] = s % 6 ? LEVEL_SOFT : LEVEL_MID;
	}
	if (!fill) return;
	p.drums[CRASH][0] = LEVEL_MID;
	Random r(seed + 5);
	const int end = p.steps(), len = energy > 6 && bar >= 12 ? 8 : 4, shape = r.below(3);
	for (int i = 0; i < len; i++) {
		const int s = end - len + i;
		for (int d : {SNARE, CLAP, HAT, OPEN_HAT, TOM, RIM}) p.drums[d][s] = LEVEL_OFF;
		const int d = shape == 0 ? SNARE : shape == 1 ? (i & 1 ? TOM : SNARE) : i * 2 < len ? SNARE : TOM;
		p.drums[d][s] = i >= len - 2 ? LEVEL_LOUD : i * 2 >= len ? LEVEL_MID : LEVEL_SOFT;
	}
}

// ---------------------------------------------------------------- variations
bool Variation::apply(Pattern& p, const ProjectHead& head, int track) const {
	return track ? notes(p, head, track - 1) : drums(p, head);
}
bool Variation::drums(Pattern& p, const ProjectHead& head) const {
	uint16_t found[DRUMS * MAX_STEPS];
	int n = 0;
	const int steps = p.steps(), beat = head.beatSteps();
	for (int d = 0; d < DRUMS; d++)
		for (int s = 0; s < steps; s++)
			if (p.drums[d][s] && (whole || hit[d][s])) found[n++] = uint16_t(d * MAX_STEPS + s);
	static const uint8_t share[] = {8, 18, 32};
	int left = n * share[amount] / 100, done = 0;
	if (left < 1 + amount) left = 1 + amount;
	Random r(seed);
	for (int i = 0; i < n && left; i++) {
		const int k = i + r.below(n - i), at = found[k], d = at / MAX_STEPS, s = at % MAX_STEPS;
		found[k] = found[i];
		uint8_t* row = p.drums[d];
		const int v = row[s];
		if (!v) continue;
		const bool onBeat = s % beat == 0, hat = d == HAT || d == SHAKER, back = d == SNARE || d == CLAP;
		const bool anchor = (d == KICK && s % p.bar == 0) || (back && onBeat) || d == CRASH;
		bool ok = false;
		for (int kind = r.below(5), t = 0; t < 5 && !ok; t++, kind = (kind + 1) % 5) switch (kind) {
			case 0: { // a quieter one beside it
				static const int8_t near[] = {-1, 2, 1, -2, 3};
				const int to = s + near[r.below(5)];
				if (d == CRASH || to < 0 || to >= steps || row[to]) break;
				row[to] = hitMake(d == KICK ? LEVEL_MID : LEVEL_SOFT);
				ok = true;
				break;
			}
			case 1: // a roll
				if (hitTimes(v) > 1 || !(hat || ((back || d == RIM || d == TOM) && !onBeat))) break;
				row[s] = hitMake(hitLevel(v), 2 + r.below(2), hitWhen(v));
				ok = true;
				break;
			case 2: { // a step or two away
				static const int8_t away[] = {-1, 1, -2, 2};
				const int to = s + away[r.below(4)];
				if (anchor || hat || to < 0 || to >= steps || row[to]) break;
				row[to] = uint8_t(v);
				row[s] = 0;
				ok = true;
				break;
			}
			case 3: // a gap
				if (anchor || onBeat || n < 4) break;
				row[s] = 0;
				ok = true;
				break;
			case 4: // the hat opens
				if (d != HAT || s % beat != beat / 2 || p.drums[OPEN_HAT][s]) break;
				p.drums[OPEN_HAT][s] = hitMake(hitLevel(v));
				row[s] = 0;
				ok = true;
				break;
			}
		if (ok) { left--; done++; }
	}
	return done;
}
bool Variation::notes(Pattern& p, const ProjectHead& head, int synth) const {
	NoteList& l = p.synth[synth];
	Note was[MAX_NOTES];
	uint8_t start[MAX_NOTES];
	int n = 0, groups = 0, used = 0;
	for (int i = 0; i < l.count; i++) if (whole || note[i]) was[n++] = l.notes[i];
	for (int i = 0; i < n; i++) { // notes that begin together are a chord, and stay together
		bool seen = false;
		for (int k = 0; k < groups; k++) seen |= start[k] == was[i].start;
		if (!seen) start[groups++] = was[i].start;
	}
	for (auto& t : p.synth) for (int i = 0; i < t.count; i++) used |= 1 << t.notes[i].pitch % 12;
	auto move = [&](int pitch, int by) { // along the key, or else along the notes the pattern has
		int q = pitch;
		if (head.scale) q = head.scaleMove(pitch, by);
		else if (__builtin_popcount(used) < 4) q = pitch + (by > 0 ? 7 : -5);
		else for (int dir = by < 0 ? -1 : 1, k = abs(by); k; k--) do q += dir; while (!(used >> (q + 120) % 12 & 1));
		return q < NOTE_MIN || q > NOTE_MAX ? pitch : q;
	};
	auto free = [&](int s, int len, int pitch, int but) {
		for (int i = 0; i < l.count; i++) if (i != but && l.notes[i].pitch == pitch && l.notes[i].start < s + len && l.notes[i].start + l.notes[i].len > s) return false;
		return true;
	};
	auto begins = [&](int s) { for (int i = 0; i < l.count; i++) if (l.notes[i].start == s) return true; return false; };
	auto cut = [&](int s) { for (int i = 0; i < l.count; i++) { Note& o = l.notes[i]; if (o.start < s && o.start + o.len == s + 1) o.len--; } }; // makes room for an earlier start
	static const uint8_t share[] = {15, 35, 60};
	int left = groups * share[amount] / 100, done = 0;
	if (left < 1 + amount) left = 1 + amount;
	Random r(seed);
	for (int g = 0; g < groups && left; g++) {
		const int pick = g + r.below(groups - g), s = start[pick];
		start[pick] = start[g];
		uint8_t at[8]; // the chord, as places in the list
		int k = 0;
		for (int i = 0; i < l.count && k < 8; i++)
			for (int w = 0; w < n; w++) if (l.notes[i].start == s && was[w].start == s && was[w].pitch == l.notes[i].pitch) { at[k++] = uint8_t(i); break; }
		if (!k) continue;
		const bool anchor = s % p.bar == 0 && groups > 1, one = k == 1;
		int len = MAX_STEPS;
		for (int i = 0; i < k; i++) if (l.notes[at[i]].len < len) len = l.notes[at[i]].len;
		bool ok = false;
		for (int kind = r.below(5), t = 0; t < 5 && !ok; t++, kind = (kind + 1) % 5) switch (kind) {
			case 0: { // another pitch; a chord is turned over instead
				if (anchor && one) break;
				int top = at[0], low = at[0];
				for (int i = 1; i < k; i++) { if (l.notes[at[i]].pitch > l.notes[top].pitch) top = at[i]; if (l.notes[at[i]].pitch < l.notes[low].pitch) low = at[i]; }
				const bool up = r.below(2);
				Note& x = l.notes[one ? at[0] : up ? low : top];
				const int q = one ? move(x.pitch, (up ? 1 : -1) * (1 + r.below(2))) : x.pitch + (up ? 12 : -12);
				if (q == x.pitch || q < NOTE_MIN || q > NOTE_MAX || !free(x.start, x.len, q, int(&x - l.notes))) break;
				x.pitch = uint8_t(q);
				ok = true;
				break;
			}
			case 1: { // twice as often
				if (len < 2 || l.count + k > MAX_NOTES || begins(s + (len + 1) / 2)) break;
				const int half = (len + 1) / 2;
				for (int i = 0; i < k; i++) {
					Note& x = l.notes[at[i]];
					Note y = x;
					y.start = uint8_t(s + half);
					y.len = uint8_t(x.len - half);
					y.level = x.level > LEVEL_SOFT ? x.level - 1 : x.level;
					x.len = uint8_t(half);
					if (one && r.below(2)) { const int q = move(y.pitch, r.below(2) ? 1 : -1); if (free(y.start, y.len, q, -1)) y.pitch = uint8_t(q); }
					l.notes[l.count++] = y;
				}
				ok = true;
				break;
			}
			case 2: { // a quick one that leads into it
				if (!one || !s || l.count >= MAX_NOTES || begins(s - 1)) break;
				const Note x = l.notes[at[0]];
				const int q = move(x.pitch, r.below(2) ? 1 : -1);
				cut(s - 1);
				if (!free(s - 1, 1, q, -1)) break;
				l.notes[l.count++] = {uint8_t(s - 1), uint8_t(q), 1, uint8_t(x.level > LEVEL_SOFT ? x.level - 1 : x.level), false};
				ok = true;
				break;
			}
			case 3: { // it comes early, or late
				if (anchor) break;
				const bool early = r.below(2);
				if (early ? !s || begins(s - 1) : len < 2 || begins(s + 1)) break;
				bool room = true;
				if (early) { cut(s - 1); for (int i = 0; i < k; i++) room &= free(s - 1, 1, l.notes[at[i]].pitch, at[i]); }
				if (!room) break;
				for (int i = 0; i < k; i++) { Note& x = l.notes[at[i]]; x.start = uint8_t(x.start + (early ? -1 : 1)); x.len = uint8_t(x.len + (early ? 1 : -1)); }
				ok = true;
				break;
			}
			case 4: { // a breath
				if (anchor || groups < 4 || s % head.beatSteps() == 0) break;
				for (int i = k; i--;) l.removeAt(at[i]);
				ok = true;
				break;
			}
			}
		if (ok) { left--; done++; }
	}
	return done;
}

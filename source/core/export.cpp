#include "export.h"
#include <cstring>
#include <new>

// ---------------------------------------------------------------- MIDI
namespace {
constexpr int PPQ = 480, TICKS_PER_UNIT = PPQ / 4 / 20; // a step is a 16th note, or 20 swing units

struct Sink {
	uint8_t* out;
	size_t n = 0;
	void byte(int v) { if (out) out[n] = uint8_t(v); n++; }
	void bytes(const void* p, size_t len) { for (size_t i = 0; i < len; i++) byte(static_cast<const uint8_t*>(p)[i]); }
	void big(uint32_t v, int size) { while (size--) byte(v >> (8 * size)); }
};
struct TrackWriter {
	Sink& s;
	size_t lengthAt, start;
	uint32_t now = 0, last = 0; // ticks
	explicit TrackWriter(Sink& sink) : s(sink) {
		s.bytes("MTrk", 4);
		lengthAt = s.n;
		s.big(0, 4);
		start = s.n;
	}
	void delta() {
		uint32_t d = now - last;
		last = now;
		for (int shift = 21; shift; shift -= 7)
			if (d >> shift) s.byte((d >> shift & 127) | 128);
		s.byte(d & 127);
	}
	void meta(int type, const void* data, int size) {
		delta();
		s.byte(0xFF);
		s.byte(type);
		s.byte(size); // always short here
		s.bytes(data, size);
	}
	void text(int type, const char* t) { meta(type, t, strlen(t)); }
	void message(int status, int a, int b = -1) {
		delta();
		s.byte(status);
		s.byte(a);
		if (b >= 0) s.byte(b);
	}
	void finish() {
		meta(0x2F, "", 0);
		const size_t len = s.n - start;
		if (s.out) for (int i = 0; i < 4; i++) s.out[lengthAt + i] = uint8_t(len >> (24 - 8 * i));
	}
};

constexpr uint8_t PROGRAM[PRESETS] = {80, 90, 38, 45, 4, 16, 48, 73, 89, 9, 61, 81, 39, 27, 46, 122}; // General MIDI, from 0
constexpr uint8_t DRUM_KEY[DRUMS] = {36, 38, 39, 42, 46, 45, 56, 49, 37, 70, 51, 80};
constexpr uint8_t VELOCITY[4] = {0, 55, 88, 118};

void mixer(TrackWriter& t, int channel, const Channel& c) {
	t.message(0xB0 | channel, 7, c.volume * 127 / PARAM_MAX);
	t.message(0xB0 | channel, 10, c.pan <= PAN_CENTRE ? c.pan * 64 / PAN_CENTRE : 64 + (c.pan - PAN_CENTRE) * 63 / PAN_CENTRE);
}
}

// One step of the drums with its rolls, and the early hits of the step after it. Every note ends within the step.
static void drumStep(TrackWriter& t, const Project& p, int slot, int step, uint32_t from) {
	struct Event { uint32_t at; uint8_t on, key, velocity; } ev[DRUMS * (ROLL_MAX + 1) * 2];
	int n = 0;
	const Pattern& pat = p.patterns[p.slot(slot)];
	const uint32_t len = p.stepUnits(step % pat.bar) * TICKS_PER_UNIT, shift = len / NUDGE;
	const bool turn = step + 1 >= pat.steps();
	const int nextSlot = slot + turn, nextStep = turn ? 0 : step + 1;
	const bool here = p.heard(slot, T_DRUMS), next = nextSlot < p.slots() && p.heard(nextSlot, T_DRUMS);
	for (int d = 0; d < DRUMS; d++) {
		if (p.drum[d].mute) continue;
		auto add = [&](int v, uint32_t at, uint32_t end) {
			const int loud = VELOCITY[hitLevel(v)] * p.drum[d].volume / 8;
			ev[n++] = {from + at, 1, DRUM_KEY[d], uint8_t(loud < 1 ? 1 : loud > 127 ? 127 : loud)};
			ev[n++] = {from + end, 0, DRUM_KEY[d], 0};
		};
		const int v = here ? p.drumAt(slot, d, step) : 0, w = next ? p.drumAt(nextSlot, d, nextStep) : 0;
		const bool soon = w && hitWhen(w) == EARLY;
		if (v) {
			const int times = hitTimes(v), when = hitWhen(v);
			auto start = [&](int k) { return len * k / times + (when == LATE ? shift : 0) - (when == EARLY && k ? shift : 0); };
			for (int k = when == EARLY && (slot || step) ? 1 : 0; k < times; k++) {
				const uint32_t last = soon ? len - shift : len;
				uint32_t end = k + 1 < times ? start(k + 1) : last;
				if (end > last && start(k) < last) end = last;
				if (end <= start(k)) end = len;
				add(v, start(k), end);
			}
		}
		if (soon) add(w, len - shift, len);
	}
	for (int i = 1; i < n; i++) // in order, and a note ends before the next one starts
		for (int k = i; k && (ev[k].at < ev[k - 1].at || (ev[k].at == ev[k - 1].at && ev[k].on < ev[k - 1].on)); k--) { const Event e = ev[k]; ev[k] = ev[k - 1]; ev[k - 1] = e; }
	for (int i = 0; i < n; i++) { t.now = ev[i].at; t.message(ev[i].on ? 0x99 : 0x89, ev[i].key, ev[i].velocity); }
}

size_t midiEncode(const Project& p, uint8_t* out) {
	Sink s{out};
	s.bytes("MThd", 4);
	s.big(6, 4);
	s.big(1, 2); // tracks that play together
	s.big(1 + p.tracks(), 2);
	s.big(PPQ, 2);
	{
		TrackWriter t(s);
		t.text(3, p.name);
		if (p.artist[0]) t.text(2, p.artist);
		const uint32_t us = 60000000 / p.bpm;
		const uint8_t tempo[3] = {uint8_t(us >> 16), uint8_t(us >> 8), uint8_t(us)};
		t.meta(0x51, tempo, 3);
		const Meter& m = METER[p.meter];
		const uint8_t meter[4] = {m.beats, uint8_t(m.unit == 8 ? 3 : 2), 24, 8};
		t.meta(0x58, meter, 4);
		if (p.scale == 1 || p.scale == 2) {
			static const int8_t sharps[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5}; // of each major key
			const uint8_t key[2] = {uint8_t(sharps[(p.root + (p.scale == 2 ? 3 : 0)) % 12]), uint8_t(p.scale == 2)};
			t.meta(0x59, key, 2);
		}
		t.finish();
	}
	for (int track = 0; track < p.tracks(); track++) {
		TrackWriter t(s);
		const bool drums = track == T_DRUMS, on = p.audible(track);
		const int synth = track - 1, channel = drums ? 9 : synth;
		t.text(3, drums ? "DRUMS" : PRESET[p.synth[synth].kind].name);
		if (!drums) t.message(0xC0 | channel, PROGRAM[p.synth[synth].kind]);
		mixer(t, channel, p.mix[track]);
		uint32_t at = 0;
		int louder = 127, cutoff = 127; // what a player starts with
		for (int slot = 0; slot < p.slots(); slot++) {
			const Pattern& pat = p.patterns[p.slot(slot)];
			const bool here = p.heard(slot, track);
			for (int step = 0; step <= pat.steps(); step++) { // one extra, to end the notes that last until the bar line
				t.now = at;
				if (!drums && on && here) {
					const NoteList& l = pat.synth[synth];
					for (int i = 0; i < l.count; i++) if (l.notes[i].start + l.notes[i].len == step) t.message(0x80 | channel, l.notes[i].pitch, 0);
				}
				if (step == pat.steps()) break;
				const int bits = p.partOf(slot), steps = pat.steps(); // fades and the filter, as controllers 11 and 74
				int loud = 127;
				if (bits & PART_FADE_IN) loud = loud * (step + 1) / steps;
				if (bits & PART_FADE_OUT) loud = loud * (steps - 1 - step) / steps;
				if (loud != louder) t.message(0xB0 | channel, 11, louder = loud);
				const int cut = pat.sweep[track][step] ? (pat.sweep[track][step] - 1) * 127 / SWEEP_MAX : p.filter[track].cutoff * 127 / PARAM_MAX;
				if (cut != cutoff) t.message(0xB0 | channel, 74, cutoff = cut);
				if (drums) {
					if (on) drumStep(t, p, slot, step, at);
				} else if (on && here) {
					const NoteList& l = pat.synth[synth];
					for (int i = 0; i < l.count; i++) if (l.notes[i].start == step) t.message(0x90 | channel, l.notes[i].pitch, VELOCITY[l.notes[i].level]);
				}
				at += p.stepUnits(step % pat.bar) * TICKS_PER_UNIT;
			}
		}
		t.now = at;
		t.finish();
	}
	return s.n;
}

// ---------------------------------------------------------------- WAV
static int tailBlocks(const Project& p) { // room for the last notes and their echoes to ring out
	float seconds = 1.5f;
	bool echo = false;
	for (int t = 0; t < p.tracks(); t++) echo |= p.mix[t].echo && p.audible(t);
	if (echo) {
		const float once = 15.0f / p.bpm * p.echoTime;
		float loud = 1;
		for (int i = 0; i < 40 && loud > 0.004f && seconds < 12; i++, seconds += once) loud *= i % 2 ? p.echoFade * 0.085f : 0.35f + p.echoFade * 0.055f;
		seconds += once;
	}
	return int(seconds * SAMPLE_RATE / BLOCK);
}

uint32_t WavExport::expectedBlocks(const Project& p) {
	return uint64_t(p.songBars()) * p.barSteps() * SAMPLE_RATE * 15 / p.bpm / BLOCK + tailBlocks(p);
}
bool WavExport::begin(const Project& p) {
	end();
	engine = new (std::nothrow) Engine;
	if (!engine) return false;
	engine->setHead(p);
	for (int i = 0; i < p.patternCount; i++) engine->setPattern(i, p.patterns[i]);
	engine->command({Command::PlaySong, 0, 0});
	expected = expectedBlocks(p);
	done = 0;
	tail = tailBlocks(p);
	return true;
}
void WavExport::end() {
	delete engine;
	engine = nullptr;
}
bool WavExport::render(int16_t* stereo) {
	if (!engine || tail <= 0) return false;
	engine->render(stereo, info);
	done++;
	if (info.state != Play::Playing) tail--;
	return true;
}
void WavExport::header(uint32_t blocks, uint8_t (&o)[HEADER]) {
	const uint32_t size = blocks * BLOCK_BYTES;
	auto put = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; i++) o[at + i] = uint8_t(v >> (8 * i)); };
	memcpy(o, "RIFF", 4);
	put(4, size + HEADER - 8, 4);
	memcpy(o + 8, "WAVEfmt ", 8);
	put(16, 16, 4);
	put(20, 1, 2);
	put(22, 2, 2);
	put(24, SAMPLE_RATE, 4);
	put(28, SAMPLE_RATE * 4, 4);
	put(32, 4, 2);
	put(34, 16, 2);
	memcpy(o + 36, "data", 4);
	put(40, size, 4);
}

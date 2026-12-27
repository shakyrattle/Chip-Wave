#include "engine.h"
#include <cmath>
#include <cstring>

static constexpr float SR = float(SAMPLE_RATE);
static constexpr float SILENT = 0.0004f;
static constexpr uint32_t STEP_CLOCK = SAMPLE_RATE * 60u; // a straight step; divides by 20 for swing
static constexpr float LEVEL_GAIN[] = {0, 0.42f, 0.7f, 1.0f};

static uint32_t hz(float f) { return uint32_t(f * (4294967296.0f / SR)); }
// Per-sample multiplier that falls to -60 dB in `ms`.
static float decay(float ms) { return expf(-6.9078f / (ms * 0.001f * SR)); }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }

static void lfsrClock(uint16_t& r) {
	unsigned bit = (r ^ (r >> 1)) & 1;
	r = uint16_t((r >> 1) | (bit << 14));
}
// 16-level triangle, like the classic handheld wave channels.
static float chipTriangle(uint32_t phase) {
	int s = phase >> 27;
	return (s < 16 ? s : 31 - s) * (2.0f / 15.0f) - 1.0f;
}

// Every drum is a falling tone plus filtered noise. Pairs are the range of the TONE knob;
// a length of 0 means "follow the DECAY knob".
struct DrumRecipe {
	float gain, pan;
	float from[2], to[2], fallMs;
	float body, bodyMs;
	float noiseHz[2], noise, noiseMs;
	bool metallic, thin;
	float decayMs[2];
};
static constexpr DrumRecipe RECIPE[DRUMS] = {
	/* KICK  */ {0.95f, 0.00f, {170, 430}, {38, 64}, 110, 1.0f, 0, {7000, 7000}, 0.35f, 9, false, false, {60, 750}},
	/* SNARE */ {0.62f, 0.06f, {260, 400}, {140, 210}, 90, 0.75f, 75, {4500, 10500}, 0.75f, 0, false, false, {40, 550}},
	/* CLAP  */ {0.62f, -.15f, {0, 0}, {0, 0}, 50, 0, 1, {5000, 11000}, 1.0f, 0, false, true, {60, 600}},
	/* HAT   */ {1.05f, 0.30f, {0, 0}, {0, 0}, 50, 0, 1, {11000, 11000}, 1.4f, 0, true, false, {30, 220}},
	/* OPEN  */ {0.85f, 0.30f, {0, 0}, {0, 0}, 50, 0, 1, {11000, 11000}, 1.4f, 0, true, false, {350, 2400}},
	/* TOM   */ {0.75f, -.30f, {190, 420}, {70, 170}, 180, 1.0f, 0, {5000, 5000}, 0.15f, 12, false, false, {80, 700}},
	/* BELL  */ {0.50f, 0.25f, {420, 760}, {420, 760}, 50, 0.8f, 0, {0, 0}, 0, 1, false, false, {60, 700}},
	/* CRASH */ {0.42f, -.20f, {0, 0}, {0, 0}, 50, 0, 1, {8000, 11000}, 1.2f, 0, false, true, {350, 2600}},
	/* RIM   */ {0.70f, 0.20f, {1500, 2600}, {900, 1500}, 14, 1.0f, 0, {9000, 9000}, 0.7f, 7, false, false, {25, 180}},
	/* SHAKER*/ {0.50f, -.35f, {0, 0}, {0, 0}, 50, 0, 1, {9000, 11000}, 1.0f, 0, false, true, {70, 420}},
	/* RIDE  */ {0.50f, -.25f, {2300, 3600}, {2300, 3600}, 50, 0.22f, 260, {11000, 11000}, 1.0f, 0, true, false, {500, 3200}},
	/* ZAP   */ {0.60f, 0.10f, {2200, 6000}, {70, 180}, 150, 1.0f, 0, {0, 0}, 0, 1, false, false, {80, 900}},
};

Engine::Engine() {
	projectNew(proj, "");
	for (int i = 0; i < 32; i++) {
		table[WAVE_SQUARE][i] = i < 16 ? 0.8f : -0.8f;
		table[WAVE_PULSE][i] = i < 8 ? 1.2f : -0.4f; // 25% duty, centred on zero
		table[WAVE_TRIANGLE][i] = ((i < 16 ? i : 31 - i) * (2.0f / 15.0f) - 1.0f) * 1.25f;
		table[WAVE_SAW][i] = (i / 2) * (2.0f / 15.0f) - 1.0f;
		table[WAVE_SOFT][i] = roundf(sinf((i + 0.5f) * 0.19634954f) * 7.5f) * (1.25f / 7.5f); // 4-bit sine
		table[WAVE_THIN][i] = i < 4 ? 1.4f : -0.2f; // 12.5% duty
		float a = (i + 0.5f) * 0.19634954f; // organ: three drawbars, still 4 bits deep
		table[WAVE_ORGAN][i] = roundf((sinf(a) + 0.6f * sinf(2 * a) + 0.4f * sinf(4 * a)) * 4.5f) * (1.1f / 7.5f);
		table[WAVE_NOISE][i] = 0;
	}
	for (int n = 0; n < 128; n++) noteInc[n] = hz(440.0f * powf(2.0f, (n - 69) / 12.0f));
	for (auto& d : drums) d.lfsr = 0x7FFF;
	for (auto& v : voices) v.lfsr = 0x7FFF;
}

void Engine::releaseAll() {
	for (auto& v : voices) v.gate = 0;
}
void Engine::start(bool song, int at) {
	releaseAll();
	memset(lastPitch, 0, sizeof lastPitch);
	memset(chord, 0, sizeof chord);
	songMode = song;
	if (song) {
		slot = at < proj.slots() ? at : 0;
		pattern = proj.slot(slot);
	} else {
		pattern = queued = at < proj.patternCount ? at : 0;
	}
	step = upcoming = lead = leadLeft = 0;
	clock = stepLen = STEP_CLOCK; // fire step 1 on the very first sample
	state = Play::Playing;
}

void Engine::command(const Command& c) {
	switch (c.type) {
	case Command::PlayPattern: start(false, c.a); break;
	case Command::CountIn:
		start(false, c.a);
		leadLeft = uint8_t(proj.barSteps());
		break;
	case Command::SetLoop: loopSong = c.a; break;
	case Command::PlaySong: loopSong = c.b; start(true, c.a); break;
	case Command::TogglePause:
		if (state == Play::Playing) { state = Play::Paused; releaseAll(); }
		else if (state == Play::Paused) state = Play::Playing;
		break;
	case Command::Stop:
		state = Play::Stopped;
		step = upcoming = slot = lead = leadLeft = 0;
		pattern = queued;
		releaseAll();
		break;
	case Command::SetPattern:
		if (c.a >= MAX_PATTERNS) break;
		queued = c.a;
		if (state == Play::Stopped) pattern = queued;
		else if (state == Play::Paused && !songMode) { pattern = queued; step = upcoming = 0; clock = stepLen = STEP_CLOCK; }
		break;
	case Command::SetMetronome: metronome = c.a; break;
	case Command::HitDrum:
		if (c.a < DRUMS && c.b <= LEVEL_LOUD) hitDrum(c.a, c.b);
		break;
	case Command::HitNote:
		if (c.a < SYNTHS && c.b < 128 && c.c <= LEVEL_LOUD) { newChord(c.a); hitNote(c.a, c.b, c.c, SAMPLE_RATE / 5); }
		break;
	case Command::HoldNote:
		if (c.a >= SYNTHS || c.b >= 128 || c.c > (4 | LEVEL_LOUD)) break;
		newChord(c.a);
		hitNote(c.a, c.b, c.c & 3, SAMPLE_RATE * 60, true, c.c & 4); // a minute at most
		break;
	case Command::LetGo:
		if (c.a >= SYNTHS || c.b >= 128) break;
		for (auto& v : voices)
			if (v.active && v.live && v.track == c.a && v.pitch == c.b) { v.gate = 0; v.live = false; }
		break;
	case Command::Blip:
		clk = {0, noteInc[c.a & 127], 0.13f, decay(70)};
		break;
	}
}

void Engine::hitDrum(int d, int level) {
	const DrumSound& s = proj.drum[d];
	const DrumRecipe& r = RECIPE[d];
	drumHits[d]++;
	trackHits[T_DRUMS]++;
	float t = s.tone / float(PARAM_MAX), vol = s.volume / float(PARAM_MAX);
	float len = r.decayMs[0] * powf(r.decayMs[1] / r.decayMs[0], s.decay / float(PARAM_MAX));
	DrumVoice& v = drums[d];
	v.active = true;
	v.age = 0;
	v.amp = LEVEL_GAIN[level] * vol * vol * r.gain * 1.4f;
	v.phase = v.phase2 = 0x40000000u; // near the triangle's zero crossing
	v.freq = mixf(r.from[0], r.from[1], t);
	v.freqEnd = mixf(r.to[0], r.to[1], t);
	v.freqMul = decay(r.fallMs);
	v.body = r.body;
	v.bodyMul = decay(r.bodyMs ? r.bodyMs : len);
	v.noise = r.noise;
	v.noiseMul = decay(r.noiseMs ? r.noiseMs : len);
	v.noiseInc = hz(mixf(r.noiseHz[0], r.noiseHz[1], t));
	v.hp = v.hp2 = 0;
	if (r.metallic) { // six unrelated squares, as in classic drum machines: a shimmer with no clear pitch
		static const float ring[6] = {410.6f, 608.8f, 739.2f, 1045.4f, 1080.0f, 1600.0f};
		for (int i = 0; i < 6; i++) v.metalInc[i] = hz(ring[i] * mixf(0.75f, 1.55f, t));
	}
	if (d == HAT) drums[OPEN_HAT].noiseMul = decay(20); // closing the hat chokes the open one
}

void Engine::hitNote(int synth, int pitch, int level, int gate, bool live, bool slide) {
	static const uint16_t attackMs[] = {2, 6, 12, 20, 35, 55, 80, 120, 180, 260, 400};
	static const uint16_t releaseMs[] = {25, 50, 90, 140, 210, 300, 430, 620, 900, 1300, 2000};
	static const uint16_t pluckMs[] = {0, 6000, 3600, 2400, 1600, 1100, 750, 500, 330, 210, 130};
	trackHits[1 + synth]++;
	// Pick a free voice, else the same note, else the oldest released one, else the oldest.
	SynthVoice* best = nullptr;
	uint32_t bestScore = 0;
	for (auto& v : voices) {
		uint32_t age = births - v.born;
		uint32_t score = !v.active ? 0x80000000u : v.track == synth && v.pitch == pitch ? 0x60000000u
			: (v.gate <= 0 ? 0x40000000u : 0) + (age < 0x10000000u ? age : 0x10000000u) + 1;
		if (!best || score > bestScore) { best = &v; bestScore = score; }
	}
	// A slide starts from the nearest note of the chord before, and takes over its voice if that has let go.
	uint32_t from = slide && lastPitch[synth] ? noteInc[lastPitch[synth]] : 0;
	if (slide) {
		SynthVoice* near = nullptr;
		for (auto& v : voices)
			if (v.active && v.track == synth && v.chord == lastChord[synth] && (!near || abs(v.pitch - pitch) < abs(near->pitch - pitch))) near = &v;
		if (near) {
			from = near->base;
			if (near->gate <= SAMPLE_RATE / 50) best = near;
		}
	}
	SynthVoice& v = *best;
	const SynthSound& s = proj.synth[synth];
	if (!v.active) { v.phase = 0; v.env = 0; }
	v.active = v.attacking = true; // a reused voice attacks from its current level: no click
	v.track = synth;
	v.born = ++births;
	v.pitch = lastPitch[synth] = uint8_t(pitch);
	v.chord = chord[synth];
	v.glideLeft = 0;
	v.inc = v.base = noteInc[pitch];
	if (from && from != v.base) {
		const int time = SAMPLE_RATE * 10 / proj.bpm; // two thirds of a step
		v.glide = int32_t((int64_t(v.base) - int64_t(from)) / time);
		v.glideLeft = time;
		v.inc = v.base = from;
	}
	v.age = 0;
	v.amp = LEVEL_GAIN[level];
	v.attackAdd = 1000.0f / (attackMs[s.attack] * SR);
	v.pluckMul = s.pluck ? decay(pluckMs[s.pluck]) : 1;
	v.releaseMul = decay(releaseMs[s.release]);
	v.gate = gate;
	v.live = live;
}

float Engine::drum(int d) {
	DrumVoice& v = drums[d];
	const DrumRecipe& r = RECIPE[d];
	float out = 0;
	if (v.body > SILENT) {
		v.freq = v.freqEnd + (v.freq - v.freqEnd) * v.freqMul;
		uint32_t inc = hz(v.freq);
		v.phase += inc;
		if (d == BELL) { // two clashing squares
			v.phase2 += inc + inc / 2 - inc / 64;
			out = ((v.phase >> 31 ? 0.5f : -0.5f) + (v.phase2 >> 31 ? 0.5f : -0.5f)) * v.body;
		} else out = chipTriangle(v.phase) * v.body;
		v.body *= v.bodyMul;
	}
	if (v.noise > SILENT) {
		uint32_t old = v.noisePhase;
		v.noisePhase += v.noiseInc;
		if (v.noisePhase < old) lfsrClock(v.lfsr);
		float n = (v.lfsr & 1) ? 1.0f : -1.0f;
		if (r.metallic) {
			int high = 0;
			for (int i = 0; i < 6; i++) high += (v.metal[i] += v.metalInc[i]) >> 31;
			n = n * 0.45f + (high - 3) * 0.4f;
			float once = n - v.hp, twice = once - v.hp2; // two high-passes leave only the sizzle
			v.hp = n;
			v.hp2 = once;
			n = twice * 0.16f;
		}
		if (r.thin) { v.hp += (n - v.hp) * 0.55f; n = n - v.hp; }
		float env = v.noise;
		if (d == CLAP && v.age < SAMPLE_RATE / 33) { // three quick hands before the tail
			int k = v.age % (SAMPLE_RATE / 100);
			env *= 1.0f - k * (0.85f / (SAMPLE_RATE / 100));
		} else if (d == SHAKER && v.age < SAMPLE_RATE / 45) env *= v.age * (45.0f / SAMPLE_RATE); // beads need a moment to move
		else v.noise *= v.noiseMul;
		out += n * env;
	}
	v.age++;
	if (v.body <= SILENT && v.noise <= SILENT) v.active = false;
	return out * v.amp;
}

float Engine::tone(SynthVoice& v) {
	if (v.glideLeft) {
		v.base += uint32_t(v.glide);
		if (!--v.glideLeft) v.base = noteInc[v.pitch];
		v.inc = v.base;
	}
	if (v.gate > 0) {
		v.gate--;
		if (v.attacking) {
			v.env += v.attackAdd;
			if (v.env >= 1) { v.env = 1; v.attacking = false; }
		} else v.env *= v.pluckMul;
	} else {
		v.attacking = false;
		v.env *= v.releaseMul;
	}
	if (!v.attacking && v.env < SILENT) { v.active = false; v.env = 0; return 0; }

	uint32_t next = v.phase + v.inc;
	unsigned from = v.phase >> 27, crossed = ((next >> 27) - from) & 31;
	int wave = proj.synth[v.track].wave;
	float out;
	if (wave == WAVE_NOISE) {
		while (crossed--) lfsrClock(v.lfsr);
		out = (v.lfsr & 1) ? 0.6f : -0.6f;
	} else {
		// Average the 32-step wave over the span this sample covers. It keeps the chunky
		// steps but tames the aliasing that high notes would get at 22 kHz.
		const float* w = table[wave];
		if (!crossed) out = w[from];
		else {
			const uint32_t STEP = 1u << 27;
			uint32_t head = STEP - (v.phase & (STEP - 1)), tail = next & (STEP - 1);
			float sum = w[from] * head + w[(from + crossed) & 31] * tail;
			for (unsigned i = 1; i < crossed; i++) sum += w[(from + i) & 31] * float(STEP);
			out = sum / float(v.inc);
		}
	}
	v.phase = next;
	return out * v.env * v.amp;
}

void Engine::nextStep() {
	if (leadLeft) {
		const int len = proj.barSteps();
		if (leadLeft > len) leadLeft = uint8_t(len); // the meter was changed meanwhile
		const int at = len - leadLeft;
		lead = leadLeft--;
		stepLen = STEP_CLOCK / 20 * proj.stepUnits(at);
		if (at % proj.beatSteps() == 0) clk = {0, hz(at ? 1100 : 1650), 0.26f, 0.9955f};
		return;
	}
	lead = 0;
	if (pattern >= proj.patternCount) pattern = 0; // it may have just been deleted
	if (!songMode && queued != pattern && queued < proj.patternCount && upcoming % proj.barSteps() == 0) {
		pattern = queued;
		upcoming = 0;
	}
	if (upcoming >= proj.patterns[pattern].steps()) {
		upcoming = 0;
		if (songMode) {
			if (++slot >= proj.slots()) {
				slot = 0;
				if (!loopSong) { // let the last notes ring out
					state = Play::Stopped;
					finished++;
					step = 0;
					return;
				}
			}
			pattern = proj.slot(slot);
		}
	}
	const Pattern& p = proj.patterns[pattern];
	step = upcoming++;
	const int bar = p.bar;
	stepLen = STEP_CLOCK / 20 * proj.stepUnits(step % bar);
	auto gate = [&](int len) { // follows the swing, and leaves a small gap so repeated notes speak
		int units = 0;
		for (int i = 0; i < len; i++) units += proj.stepUnits((step + i) % bar);
		return (units - 2) * (SAMPLE_RATE * 3) / (proj.bpm * 4);
	};
	if (proj.audible(T_DRUMS))
		for (int d = 0; d < DRUMS; d++)
			if (p.drums[d][step] && !proj.drum[d].mute) hitDrum(d, p.drums[d][step]);
	for (int t = 0; t < proj.synths; t++) {
		if (!proj.audible(1 + t)) continue;
		const NoteList& l = p.synth[t];
		bool first = true;
		for (int i = 0; i < l.count; i++) {
			const Note& n = l.notes[i];
			if (n.start != step) continue;
			if (first) newChord(t);
			first = false;
			hitNote(t, n.pitch, n.level, gate(n.len), false, n.slide);
		}
	}
	if (metronome && step % bar % proj.beatSteps() == 0) clk = {0, hz(step % bar ? 1100 : 1650), 0.22f, 0.9955f};
}

void Engine::render(int16_t* out, BlockInfo& info) {
	float wantL[TRACKS], wantR[TRACKS], peak[TRACKS] = {};
	for (int t = 0; t < TRACKS; t++) {
		const Channel& c = proj.mix[t];
		float v = proj.audible(t) ? c.volume / float(PARAM_MAX) : 0;
		v *= v * (t ? PRESET[proj.synth[t - 1].kind].gain : 1.0f) * 1.15f;
		wantL[t] = v * (c.pan <= PAN_CENTRE ? 1 : (PARAM_MAX - c.pan) / 5.0f);
		wantR[t] = v * (c.pan >= PAN_CENTRE ? 1 : c.pan / 5.0f);
	}
	for (auto& v : voices) { // vibrato fades in once a note has settled
		if (!v.active) continue;
		v.age++;
		int depth = proj.synth[v.track].vibrato;
		float in = (v.age - 10) / 25.0f;
		if (!depth || in <= 0) { v.inc = v.base; continue; }
		v.inc = v.base + int32_t(v.base * 0.0035f * depth * (in < 1 ? in : 1) * sinf(v.age * 0.4f)); // about 5.5 Hz
	}
	const float echoWant = float(SAMPLE_RATE) * 15 / proj.bpm * proj.echoTime, echoKeep = proj.echoFade * 0.085f;
	bool sending = false;
	for (int t = 0; t < TRACKS; t++) sending |= proj.mix[t].echo || echoSend[t] > SILENT;
	if (echoIdle >= ECHO_LEN) echoAt = echoWant;
	for (int i = 0; i < BLOCK; i++) {
		// Exact integer clock: a step lasts SR*60/(bpm*4) samples and the remainder is
		// carried over, so timing never drifts and tempo changes keep their phase.
		// Swing lengthens one step and shortens its partner by the same whole number of units.
		if (state == Play::Playing) {
			if (clock >= stepLen) {
				clock -= stepLen;
				nextStep();
			}
			clock += proj.bpm * 4u;
		}

		float sumL[TRACKS] = {}, sumR[TRACKS] = {};
		for (int d = 0; d < DRUMS; d++) {
			if (!drums[d].active) continue;
			float x = drum(d), pan = RECIPE[d].pan;
			sumL[T_DRUMS] += x * (pan > 0 ? 1 - pan : 1);
			sumR[T_DRUMS] += x * (pan < 0 ? 1 + pan : 1);
		}
		for (auto& v : voices)
			if (v.active) sumL[1 + v.track] += tone(v);
		for (int t = 1; t < TRACKS; t++) sumR[t] = sumL[t];

		float l = 0, r = 0, toEcho = 0;
		for (int t = 0; t < TRACKS; t++) {
			gainL[t] += (wantL[t] - gainL[t]) * 0.01f; // no zipper noise from the sliders
			gainR[t] += (wantR[t] - gainR[t]) * 0.01f;
			float a = sumL[t] * gainL[t], b = sumR[t] * gainR[t];
			float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
			if (m > peak[t]) peak[t] = m;
			l += a;
			r += b;
			if (sending) {
				echoSend[t] += (proj.mix[t].echo * 0.07f - echoSend[t]) * 0.01f;
				toEcho += (a + b) * echoSend[t];
			}
		}
		if (sending || echoIdle < ECHO_LEN) {
			// Echoes bounce between the sides, a little duller each time. A new tempo bends them, like tape.
			echoAt += (echoWant - echoAt) * 0.0006f;
			float back = float(echoHead) - echoAt;
			if (back < 0) back += ECHO_LEN;
			if (back >= ECHO_LEN) back = 0; // just below zero rounds up to the very end
			const int at = int(back), next = at + 1 < ECHO_LEN ? at + 1 : 0;
			const float part = back - at;
			const float el = echoL[at] + (echoL[next] - echoL[at]) * part, er = echoR[at] + (echoR[next] - echoR[at]) * part;
			// Tiny leftovers become true zeros: the console's processor is slow with numbers that small.
			auto settle = [](float x) { return fabsf(x) < 0.00002f ? 0.0f : x; };
			softL = settle(softL + (toEcho * 0.5f + er * echoKeep - softL) * 0.55f);
			softR = settle(softR + (el * (0.35f + echoKeep * 0.65f) - softR) * 0.55f);
			echoL[echoHead] = softL;
			echoR[echoHead] = softR;
			if (++echoHead == ECHO_LEN) echoHead = 0;
			echoIdle = softL != 0 || softR != 0 ? 0 : echoIdle + (echoIdle < ECHO_LEN);
			l += el * 0.9f + er * 0.35f;
			r += er * 0.9f + el * 0.35f;
		}
		if (clk.env > 0) {
			clk.phase += clk.inc;
			float c = (clk.phase >> 31) ? clk.env : -clk.env;
			clk.env = clk.env < SILENT ? 0 : clk.env * clk.mul;
			l += c;
			r += c;
		}
		// Gentle cubic limiter: transparent when quiet, never wraps when loud.
		auto limit = [](float x) {
			x = x > 1.5f ? 1.5f : x < -1.5f ? -1.5f : x;
			return x - x * x * x * (4.0f / 27.0f);
		};
		int16_t li = int16_t(limit(l) * 32000), ri = int16_t(limit(r) * 32000);
		out[i * 2] = li;
		out[i * 2 + 1] = ri;
		info.scope[i] = int16_t((li + ri) / 2);
	}
	info.state = state;
	info.song = songMode;
	info.step = step;
	info.phase = uint8_t(clock < stepLen ? uint64_t(clock) * 256 / stepLen : 255);
	info.lead = lead;
	info.pattern = pattern;
	info.queued = queued;
	info.slot = slot;
	info.finished = finished;
	for (int d = 0; d < DRUMS; d++) info.drumHits[d] = drumHits[d];
	for (int t = 0; t < TRACKS; t++) {
		info.trackHits[t] = trackHits[t];
		info.level[t] = uint8_t(peak[t] >= 1 ? 255 : peak[t] * 255);
	}
}

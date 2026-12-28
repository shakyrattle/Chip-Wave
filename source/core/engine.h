// Chiptune synth + sequencer. Owned and driven by the audio thread only;
// the UI talks to it through platform/audio.h. No 3DS dependencies.
#pragma once
#include "project.h"

constexpr int SAMPLE_RATE = 22050;
constexpr int BLOCK = 256;  // samples per stream buffer, about 11.6 ms
constexpr int ECHO_LEN = SAMPLE_RATE * 15 / BPM_MIN * ECHO_STEPS + 8; // the longest echo at the slowest tempo
constexpr int VOICES = 16;  // synth notes that can sound at once, across all tracks

enum class Play : uint8_t { Stopped, Playing, Paused };

struct Command {
	enum Type : uint8_t {
		PlayPattern, // a = pattern
		PlaySong,    // a = first slot, b = loop at the end
		SetLoop,     // a = loop at the end; can change while a song plays
		TogglePause,
		Stop,
		SetPattern,  // a = pattern; takes over on the next bar line
		SetMetronome,
		HitDrum,     // a = drum, b = level
		HitNote,     // a = synth, b = pitch, c = level
		CountIn,     // a = pattern; one bar of clicks, then it plays
		HoldNote,    // a = synth, b = pitch, c = level; sounds until LetGo. c + 4: slides in from the last one
		LetGo,       // a = synth, b = pitch
		Blip,        // a = pitch; menu sound
		Sweep,       // a = track, b = cutoff * 25, c = 1; takes over from the knob and the pattern until c = 0
	} type;
	uint8_t a = 0, b = 0, c = 0;
};

// What one rendered block sounded like. The UI shows the block being heard right now.
struct BlockInfo {
	Play state = Play::Stopped;
	bool song = false;
	uint8_t step = 0, phase = 0;  // phase: how far into the step, in 256ths
	uint8_t lead = 0;             // steps of the count-in still to come, this one included
	uint8_t pattern = 0, queued = 0;
	uint8_t slot = 0;             // position in the song
	uint8_t finished = 0;         // increments when a non-looping song ends
	uint8_t drumHits[DRUMS] = {}; // increment on every trigger
	uint8_t trackHits[TRACKS] = {};
	uint8_t level[TRACKS] = {};   // peak, 0..255
	uint16_t played = BLOCK;      // samples of it heard so far; filled in when polled
	int16_t scope[BLOCK] = {};    // mono mix
};

class Engine {
public:
	Engine();
	void setHead(const ProjectHead& h) { static_cast<ProjectHead&>(proj) = h; }
	void setPattern(int i, const Pattern& p) { proj.patterns[i] = p; }
	void command(const Command& c);
	void render(int16_t* stereo, BlockInfo& info); // renders BLOCK frames

private:
	struct DrumVoice {
		bool active;
		uint32_t phase, phase2, noisePhase, noiseInc;
		uint16_t lfsr;
		float freq, freqEnd, freqMul;
		float body, bodyMul, noise, noiseMul;
		uint32_t metal[6], metalInc[6]; // the clashing oscillators behind hats and cymbals
		float hp, hp2, amp;
		int age; // samples since the hit, for the clap's flutter
	};
	struct SynthVoice {
		bool active, attacking, live; // live: held by a finger
		uint8_t track, pitch;
		float mod;             // how far the vibrato and the wobble bend it
		uint16_t lfsr;
		uint32_t phase, inc, base, born; // inc = base, bent by mod
		uint32_t chord;        // notes that started together share this
		int32_t glide;         // added to base for each of the next glideLeft samples
		int glideLeft;
		float env, attackAdd, pluckMul, releaseMul, amp;
		int gate, age;
	};

	struct Due { uint32_t at; uint8_t drum, level, again, ahead; }; // a hit later in this step; ahead: it belongs to the next one

	void hitDrum(int d, int level, bool again = false);
	void planDrums();
	void playDue();
	void hitNote(int synth, int pitch, int level, int gate, bool live = false, bool slide = false);
	void newChord(int synth) { lastChord[synth] = chord[synth]; chord[synth] = ++chords; }
	void nextStep();
	float drum(int d);
	float tone(SynthVoice& v);
	void start(bool song, int at);
	void moveFilters(); // and everything else that moves with the song, towards where it should be right now
	float fadeNow() const;
	void releaseAll();

	Project proj;
	Play state = Play::Stopped;
	bool songMode = false, loopSong = true, metronome = false;
	uint8_t pattern = 0, queued = 0, slot = 0, finished = 0;
	uint8_t step = 0, upcoming = 0, lead = 0, leadLeft = 0;
	uint32_t clock = 0, stepLen = 1; // integer step clock, see render()
	uint32_t births = 0, chords = 0, chord[SYNTHS] = {}, lastChord[SYNTHS] = {};
	uint8_t lastPitch[SYNTHS] = {}; // 0 = nothing to slide from
	Due due[DRUMS * (ROLL_MAX + 1)];
	int dues = 0;
	uint32_t nextDue = ~0u, ahead = 0; // ahead: drums whose early hit has already sounded
	uint8_t drumHits[DRUMS] = {}, trackHits[TRACKS] = {};

	DrumVoice drums[DRUMS] = {};
	SynthVoice voices[VOICES] = {};
	struct { uint32_t phase, inc; float env, mul; } clk = {};
	float echoL[ECHO_LEN] = {}, echoR[ECHO_LEN] = {}, echoSend[TRACKS] = {}, echoAt = 0, softL = 0, softR = 0;
	int echoHead = 0, echoIdle = ECHO_LEN; // idle: samples since anything went in
	struct TrackFilter { // a state-variable low-pass; the drums use both sides
		float at = PARAM_MAX, live = -1, bite = 0; // cutoff now, held by the player (-1: not), the last note's kick
		float setAt = -1, setReso = -1, wet = 0, a1 = 0, a2 = 0, a3 = 0, level = 1, s1[2] = {}, s2[2] = {};
		float run(float x, int side) {
			const float v3 = x - s2[side], v1 = a1 * s1[side] + a2 * v3, v2 = s2[side] + a2 * s1[side] + a3 * v3;
			s1[side] = 2 * v1 - s1[side];
			s2[side] = 2 * v2 - s2[side];
			return x + (v2 * level - x) * wet;
		}
	} filters[TRACKS];
	float duck[TRACKS], pumpAge = 1e9f, pumpHit = 0; // samples since the last kick, and how hard it was
	float turn = 0;           // steps since the start: what the wobbles follow
	uint32_t origin = 0;      // of the pattern being played
	float fade = 1, crushed[2] = {}, dulled[2] = {};
	int crushLeft = 0;
	float gainL[TRACKS] = {}, gainR[TRACKS] = {};
	float table[WAVE_COUNT][32];
	uint32_t noteInc[128];
};

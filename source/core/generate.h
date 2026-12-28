// Chord progression and drum beat generators. Everything follows from the options
// and the seed, so changing one option never reshuffles the rest.
#pragma once
#include "project.h"

constexpr int MOODS = 6, RHYTHMS = 12, FIRST_ARP = 8, STYLES = 8;
extern const char* const MOOD_NAME[MOODS];
extern const char* const RHYTHM_NAME[RHYTHMS];
extern const char* const STYLE_NAME[STYLES];

struct ChordGen {
	uint8_t mood = 0, rhythm = 0;
	uint8_t voices = 3;  // 1 = root only (bass lines), 3 = triads, 4 = sevenths
	uint8_t perBar = 1;  // chords per bar, 1 or 2
	uint8_t speed = 2;   // steps per note, for the rhythms from FIRST_ARP on
	uint8_t locked = 0;  // bit per chord: roll() leaves it alone
	uint8_t root = 0, scale = 1; // always one of the seven-note scales
	uint8_t degree[4] = {0, 4, 5, 3};

	void useKey(const ProjectHead& p); // the project's key, or a fitting one when it has none
	void roll(uint32_t seed);          // another progression in the same mood
	void rollOne(int chord, uint32_t seed); // another chord in one place
	int tones(int chord, uint8_t (&semitones)[4]) const; // above the key's root; returns how many
	const char* quality(int chord) const; // "MINOR", "MAJ 7", ...
	void voice(int centre, uint8_t (&out)[4][4]) const;  // pitches, each chord led smoothly from the last
	// Replaces one synth track, filling the pattern's length; a short one gets only the first chords.
	void apply(Pattern& p, int synth, const ProjectHead& head) const;
};

struct DrumGen {
	uint8_t style = 0, energy = 5; // 0..10
	bool fill = true;              // crash on the first beat and a fill at the end
	uint32_t seed = 1;
	void apply(Pattern& p, const ProjectHead& head) const; // replaces the drums, keeps the length
};

// A little change to what is there already. The start of each bar and the backbeat stay, so it remains the same idea.
struct Variation {
	uint8_t amount = 0;   // 0..2: a little, some, a lot
	uint32_t seed = 1;
	bool whole = true;    // the track in all of the pattern, or only what is marked:
	bool hit[DRUMS][MAX_STEPS] = {}, note[MAX_NOTES] = {};
	bool apply(Pattern& p, const ProjectHead& head, int track) const; // false = nothing could be changed
private:
	bool drums(Pattern& p, const ProjectHead& head) const;
	bool notes(Pattern& p, const ProjectHead& head, int synth) const;
};

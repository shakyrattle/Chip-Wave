// Song data model and the .cwp project file format. No 3DS dependencies.
// A Project is about 420 KB: never put one on the stack (the console's main stack is 32 KB).
#pragma once
#include <cstddef>
#include <cstdint>

constexpr int MAX_BAR = 24;       // steps per bar in the longest time signature (a step is a 16th note)
constexpr int MAX_BARS = 4;       // per pattern
constexpr int MAX_STEPS = MAX_BAR * MAX_BARS;
constexpr int MAX_PATTERNS = 99;
constexpr int MAX_NOTES = 96;     // per synth track per pattern
constexpr int MAX_SLOTS = 128;    // patterns in the song arrangement
constexpr int DRUMS = 12, SYNTHS = 8, TRACKS = 1 + SYNTHS; // most a project can have
constexpr int BPM_MIN = 60, BPM_MAX = 180, BPM_DEFAULT = 120;
constexpr int NOTE_MIN = 36, NOTE_MAX = 95; // C2..B6
constexpr int PARAM_MAX = 10, PAN_CENTRE = 5;
constexpr int ECHO_STEPS = 4;
constexpr int SWEEP_MAX = 40; // a drawn sweep is four times finer than the CUTOFF knob
constexpr int NAME_LEN = 20, LABEL_LEN = 11; // not NAME_MAX: the C library has a macro of that name

enum TrackId : uint8_t { T_DRUMS, T_LEAD, T_CHORDS, T_BASS }; // the tracks a new project starts with
enum DrumId : uint8_t { KICK, SNARE, CLAP, HAT, OPEN_HAT, TOM, BELL, CRASH, RIM, SHAKER, RIDE, ZAP }; // order is part of the file format
enum Wave : uint8_t { WAVE_SQUARE, WAVE_TRIANGLE, WAVE_SAW, WAVE_NOISE, WAVE_PULSE, WAVE_SOFT, WAVE_THIN, WAVE_ORGAN, WAVE_COUNT };
enum Level : uint8_t { LEVEL_OFF, LEVEL_SOFT, LEVEL_MID, LEVEL_LOUD };

// A drum step: bits 0-1 Level, 2-3 extra hits (a roll within the step), 4-5 When. 0 = silent.
enum When : uint8_t { ON_TIME, EARLY, LATE };
constexpr int NUDGE = 5, ROLL_MAX = 4; // early and late are a fifth of a step
constexpr int hitLevel(int v) { return v & 3; }
constexpr int hitTimes(int v) { return (v >> 2 & 3) + 1; }
constexpr int hitWhen(int v) { return v >> 4 & 3; }
constexpr uint8_t hitMake(int level, int times = 1, int when = ON_TIME) { return uint8_t(level ? level | (times - 1) << 2 | when << 4 : 0); }

struct Note {
	uint8_t start, pitch, len;
	uint8_t level : 2;
	uint8_t slide : 1 = 0; // glides in from the note before it
	bool covers(int step, int p) const { return pitch == p && step >= start && step < start + len; }
};

struct NoteList {
	uint8_t count;
	Note notes[MAX_NOTES];
	// Two notes of one pitch never overlap: the newcomer trims or replaces what it lands on.
	bool add(Note n);
	void removeAt(int i);
	int at(int step, int pitch) const; // index or -1
};

struct Pattern {
	uint8_t bars;
	uint8_t bar; // steps per bar: the same in every pattern of a project
	uint8_t drums[DRUMS][MAX_STEPS]; // hitMake()
	NoteList synth[SYNTHS];
	uint8_t sweep[TRACKS][MAX_STEPS]; // the filter drawn over time: 0 = not here, else 1 + cutoff * 4
	bool swept(int track) const;
	int steps() const { return bars * bar; }
	bool empty() const;
	void clear(int newBars = 1); // keeps the steps per bar
	void copyBar(int from, int to);
	void setBars(int n);    // longer repeats what is there, shorter cuts the end
	void removeBar(int i); // later bars move up
	void removeLastBar() { removeBar(bars - 1); }
	void rebar(const Pattern& src, int newBar); // src in another meter; steps past the new bar line are cut
};

struct DrumSound { uint8_t tone, decay, volume, mute; };
struct SynthSound { uint8_t kind, wave, attack, release, pluck, vibrato; }; // pluck 0 = held, 10 = short
struct Filter { uint8_t cutoff, reso, bite; }; // low-pass; cutoff 10 = open, bite: how far each note opens it
constexpr Filter FILTER_OPEN = {PARAM_MAX, 0, 0};
struct Motion { uint8_t pump, wobble, rate, pitch; }; // pump: how far each kick ducks the track; wobble: of the filter, or of the pitch
constexpr int RATES = 6;
constexpr Motion MOTION_NONE = {0, 0, 2, 0};
extern const char* const RATE_NAME[RATES]; // how long one wobble takes
struct Channel { uint8_t volume, pan, mute, solo, echo; }; // echo: how much is sent to it

extern const DrumSound DRUM_DEFAULT[DRUMS];
struct Preset { const char* name; float gain; uint8_t low; SynthSound sound; }; // low: where its piano roll opens
constexpr int PRESETS = 16;
extern const Preset PRESET[PRESETS];

constexpr int KITS = 5; // the same twelve drums in another character
extern const char* const KIT_NAME[KITS];

// What the song does with a part, besides playing its pattern. The low bits mute tracks.
enum PartBit : uint16_t { PART_TRACKS = (1 << TRACKS) - 1, PART_FADE_IN = 1 << 9, PART_FADE_OUT = 1 << 10, PART_FILL = 1 << 11, PART_ALL = (1 << 12) - 1 };

struct Meter { uint8_t beats, unit; };
constexpr int METERS = 9;
extern const Meter METER[METERS];

constexpr int SCALES = 12; // 0 = none
struct Scale { const char* name; uint16_t notes; }; // bit n = n semitones above the root
extern const Scale SCALE[SCALES];

// Everything except the patterns, so the audio thread can be updated cheaply.
struct ProjectHead {
	char name[NAME_LEN + 1];
	char artist[NAME_LEN + 1]; // may be empty
	uint8_t bpm;
	uint8_t meter;     // index into METER
	uint8_t swing;     // 0..10: the off-beats come up to half a step late
	uint8_t swingWide; // 0 = swing 16ths, 1 = swing 8ths
	uint8_t echoTime;  // steps between echoes, 1..ECHO_STEPS
	uint8_t echoFade;  // 0 = one or two echoes, 10 = they go on and on
	uint8_t root, scale, fold; // key; fold = the piano roll shows only its notes
	uint8_t synths;    // how many of the synth tracks exist
	uint8_t patternCount;
	uint8_t songLen; // 0 = not arranged yet: play every pattern in order
	uint8_t song[MAX_SLOTS];
	uint16_t part[MAX_SLOTS]; // PartBits, while songLen > 0
	uint8_t kit;
	DrumSound drum[DRUMS];
	SynthSound synth[SYNTHS];
	Channel mix[TRACKS];
	Filter filter[TRACKS];
	Motion move[TRACKS];
	char label[SYNTHS][LABEL_LEN + 1]; // the name of a sound of your own, "" for the presets

	int slots() const { return songLen ? songLen : patternCount; }
	int slot(int i) const { return songLen ? song[i] : i; }
	bool audible(int track) const;
	int partOf(int i) const { return songLen && i >= 0 && i < songLen ? part[i] : 0; }
	bool heard(int slot, int track) const { return audible(track) && !(partOf(slot) >> track & 1); } // in the song
	void insertPart(int at, int pattern); // the song must be arranged and not full
	void removePart(int at);
	void movePart(int from, int to);
	int tracks() const { return 1 + synths; }
	int barSteps() const { return METER[meter].beats * 16 / METER[meter].unit; }
	int beatSteps() const; // where the metronome clicks
	int rateSteps(int rate) const { return rate < 4 ? 1 << rate : barSteps() * (rate - 3); }
	int stepUnits(int stepInBar) const; // swung length of a step: 20 = straight
	bool inScale(int pitch) const { return !scale || SCALE[scale].notes >> ((pitch + 12 - root) % 12) & 1; }
	int scaleMove(int pitch, int by) const; // `by` scale notes up or down, within the playable range
};

struct Project : ProjectHead {
	Pattern patterns[MAX_PATTERNS];
	int songBars() const;
	int barsBefore(int slot) const;
	int drumAt(int slot, int drum, int step) const; // as in the song, with the fills
	void arrange();               // turns the automatic order into an editable one
	void deletePattern(int i);    // also fixes up the song
	void addSynth(int preset);
	void removeSynth(int i);
	bool canShift(int synth, int dir) const; // would all its notes stay in range an octave up or down?
	bool shiftOctave(int synth, int dir); // the track's notes in every pattern; false (and no change) if not
	// Everything but the drums, `by` semitones from `base` (MAX_PATTERNS patterns) and the key root it had.
	// A track that would leave the range moves by an octave as well. Returns a bit per synth that did.
	uint32_t transpose(const Pattern* base, int baseRoot, int by);
};

enum class FileResult { Ok, NotAProject, NewerVersion, Corrupt, IoError, NoCard };

constexpr size_t MAX_FILE_SIZE = 16 + 512 + MAX_PATTERNS * (1 + DRUMS * MAX_STEPS + SYNTHS * (1 + MAX_NOTES * 4) + TRACKS * (1 + MAX_STEPS)) + MAX_SLOTS * 2 + SYNTHS * LABEL_LEN + TRACKS * sizeof(Motion) + 32;
size_t projectEncode(const Project& p, uint8_t* out); // out must hold MAX_FILE_SIZE; returns the length
// On anything but Ok, `out` holds rubbish: decode into a spare project first.
FileResult projectDecode(const uint8_t* data, size_t size, Project& out);

void projectNew(Project& p, const char* name);
constexpr int DEMOS = 19;
extern const char* const DEMO_NAME[DEMOS];
void projectDemo(Project& p, int which);

const char* noteLetter(int note); // "C", "C#", ...
int noteOctave(int note);
inline bool isBlackKey(int note) { return (0x54A >> (note % 12)) & 1; }

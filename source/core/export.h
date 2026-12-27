// Turning a project into files other programs understand.
#pragma once
#include "engine.h"

// The whole song as a standard MIDI file. With `out` null it only counts; returns the size.
size_t midiEncode(const Project& p, uint8_t* out);

// Renders the song exactly as the player sounds it, a block at a time, so the UI keeps moving.
class WavExport {
public:
	static constexpr size_t HEADER = 44, BLOCK_BYTES = BLOCK * 2 * sizeof(int16_t);
	bool begin(const Project& p); // false: not enough memory
	void end();
	bool active() const { return engine; }
	bool render(int16_t* stereo); // one BLOCK; false (and nothing written) once the last echo has faded
	float progress() const { return expected && done < expected ? float(done) / expected : 1; }
	uint32_t blocks() const { return done; }
	static uint32_t expectedBlocks(const Project& p);
	static void header(uint32_t blocks, uint8_t (&out)[HEADER]);
	~WavExport() { end(); }

private:
	Engine* engine = nullptr;
	BlockInfo info;
	uint32_t done = 0, expected = 0;
	int tail = 0;
};

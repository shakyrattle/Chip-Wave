// What a new version is described by, and checking what is downloaded. No 3DS dependencies.
//
// New versions are the releases of the app's GitHub repository. Each carries chipwave.3dsx,
// chipwave.cia and update.txt (written by tools/make_release.py): a header line, then
// "name = value" lines: version, up to four notes, and for each file its size and CRC-32 in hex.
#pragma once
#include <cstddef>
#include <cstdint>

namespace update {
constexpr const char* RELEASES = "https://github.com/shakyrattle/Chip-Wave/releases";
constexpr const char* HEADER = "CHIP WAVE UPDATE 1";
constexpr uint32_t MAX_SIZE = 32u << 20;
constexpr int NOTES = 4, NOTE_LEN = 44, VERSION_LEN = 11, TEXT_MAX = 1024;

enum Kind { App3dsx, AppCia, KINDS };

struct Offer {
	char version[VERSION_LEN + 1];
	char notes[NOTES][NOTE_LEN + 1]; // what's new, in the pixel font's characters
	int noteCount;
	uint32_t size[KINDS], crc[KINDS]; // size 0: this release has none of that kind
};

bool parse(const char* text, Offer& out); // false: not an update description
bool validVersion(const char* v);         // two or three numbers, as in "0.10" or "0.10.1"
int compare(const char* a, const char* b); // below 0 when `a` is older; an unreadable one is oldest
void latestUrl(char (&out)[160]);          // where the newest release describes itself
void fileUrl(const Offer& o, Kind k, char (&out)[160]); // by version, so a release made meanwhile can't mix them up

uint32_t crc32(uint32_t crc, const void* data, size_t size); // start from 0

enum class Verdict { Ok, Damaged, WriteFailed };

// Follows a file as it arrives and hands it on. The last piece of a damaged file is never written.
class Sink {
public:
	typedef bool (*Write)(const void* data, size_t size, void* context);
	Sink(const Offer& o, Kind k, Write w, void* c, volatile uint32_t* d) : size(o.size[k]), crc(o.crc[k]), done(d), write(w), context(c) { *done = 0; }
	bool take(const void* data, size_t n);
	bool complete() const { return result == Verdict::Ok && *done == size; }
	Verdict result = Verdict::Ok;

private:
	uint32_t size, crc, sum = 0;
	volatile uint32_t* done;
	Write write;
	void* context;
};
}

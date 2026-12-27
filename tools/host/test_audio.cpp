// Runs platform/audio.cpp unmodified against a simulated DSP that plays in real time.
#include "../../source/platform/audio.h"
#include "fake3ds/3ds.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>
using namespace std::chrono;

static bool firmware = true;
static std::mutex mx; static std::deque<ndspWaveBuf*> q; static std::vector<s16> played;
static const void* flushed; static u32 flushedBytes;
static std::atomic<int> underruns{0}, unflushed{0}; static std::atomic<bool> on{false};
static std::atomic<u32> samplePos{0}; u32 ndspChnGetSamplePos(int) { return samplePos; }
static void (*cb)(void*); static std::thread dsp;
Result ndspInit() {
	if (!firmware) return -1;
	on = true;
	dsp = std::thread([] { // one 160-sample DSP frame every 4.9 ms, resampled to 22050 Hz
		double pos = 0; bool begun = false; auto t = steady_clock::now();
		while (on) {
			t += microseconds(4889); std::this_thread::sleep_until(t);
			std::lock_guard g(mx); pos += 160 * 22050 / 32728.5;
			while (!q.empty() && pos >= q[0]->nsamples) { pos -= q[0]->nsamples; q[0]->status = NDSP_WBUF_DONE; q.pop_front(); if (!q.empty()) q[0]->status = NDSP_WBUF_PLAYING; }
			if (q.empty()) { pos = 0; if (begun) underruns++; } else begun = true;
			samplePos = u32(pos); if (cb) cb(nullptr);
		}
	});
	return 0;
}
void ndspExit() { on = false; dsp.join(); }
void ndspSetCallback(void (*f)(void*), void*) { std::lock_guard g(mx); cb = f; }
void ndspChnWaveBufClear(int) { std::lock_guard g(mx); q.clear(); }
void DSP_FlushDataCache(const void* p, u32 n) { flushed = p; flushedBytes = n; }
void ndspChnWaveBufAdd(int, ndspWaveBuf* b) {
	if (flushed != b->data_pcm16 || flushedBytes != b->nsamples * 4) unflushed++;
	std::lock_guard g(mx); played.insert(played.end(), b->data_pcm16, b->data_pcm16 + b->nsamples * 2);
	q.push_back(b); b->status = q.size() == 1 ? NDSP_WBUF_PLAYING : NDSP_WBUF_QUEUED;
}
static int bad = 0;
#define CHECK(c) do { bool k = (c); printf("%s  audio: %s\n", k ? "ok  " : "FAIL", #c); bad += !k; } while (0)

int main() {
	BlockInfo b; static Project p; projectDemo(p, 0);
	firmware = false; CHECK(!audio::init()); CHECK(!audio::ok());
	audio::publishAll(p); audio::send({Command::PlaySong}); audio::poll(b); audio::shutdown(); // all harmless
	firmware = true; CHECK(audio::init()); CHECK(audio::ok());
	audio::publishAll(p); audio::send({Command::PlayPattern, 1});
	bool within = true, moving = false; int changes = 0, last = 0; auto start = steady_clock::now();
	for (int f = 0; steady_clock::now() - start < seconds(6); f++) {
		p.patterns[1].drums[HAT][f % 64] ^= 1; audio::publishPattern(1, p.patterns[1]); // constant edits
		if (f % 10 == 0) audio::publishAll(p); // and whole-project copies
		std::this_thread::sleep_for(milliseconds(f % 60 == 59 ? 250 : 16)); // with regular UI stalls
		if (f % 40 == 0) audio::quick(f % 80); // JAM opens and closes
		audio::poll(b); within &= b.played <= BLOCK; moving |= b.played > 0 && b.played < BLOCK; if (b.step != last) { changes++; last = b.step; }
	}
	CHECK(b.state == Play::Playing); CHECK(changes > 25); CHECK(within && moving);
	CHECK(underruns == 0); CHECK(unflushed == 0);
	int peak = 0; for (s16 v : played) peak = abs(v) > peak ? abs(v) : peak; CHECK(peak > 8000);
	audio::shutdown(); CHECK(!audio::ok());
	for (int i = 0; i < 20; i++) { audio::init(); std::this_thread::sleep_for(milliseconds(15)); audio::shutdown(); }
	CHECK(q.empty());
	return bad;
}

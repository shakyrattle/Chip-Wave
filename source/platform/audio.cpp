// NDSP streaming, after devkitPro's audio/streaming example, but on its own thread:
// the DSP frame callback wakes it, it refills finished buffers and sleeps again.
// It outranks the UI thread, so slow frames and SD card writes can't starve playback.
#include "audio.h"
#include <3ds.h>
#include <cstring>

namespace audio {
static constexpr int BUFFERS = 4; // 4 x 11.6 ms queued
static constexpr int QUEUE = 32;
static constexpr size_t BYTES = BLOCK * 2 * sizeof(s16);

static bool running = false;
static volatile bool quit = false, live = false;
static Thread thread = nullptr;
static LightEvent wake;
static s16* samples = nullptr;
static ndspWaveBuf wave[BUFFERS];
static Engine* engine = nullptr;

// Everything below is shared and only touched while holding `lock`, for short copies.
static LightLock lock;
static Project* inbox = nullptr; // on the heap: it is large
static bool headDirty = false, patternDirty[MAX_PATTERNS];
static Command queue[QUEUE];
static int queued = 0;
static BlockInfo info[BUFFERS];
static BlockInfo last;

static void onDspFrame(void*) { LightEvent_Signal(&wake); }

static void fill(int i) {
	static BlockInfo block;
	Command todo[QUEUE];
	int count;

	LightLock_Lock(&lock);
	if (headDirty) engine->setHead(*inbox);
	headDirty = false;
	for (int k = 0; k < MAX_PATTERNS; k++)
		if (patternDirty[k]) { engine->setPattern(k, inbox->patterns[k]); patternDirty[k] = false; }
	count = queued;
	memcpy(todo, queue, count * sizeof(Command));
	queued = 0;
	LightLock_Unlock(&lock);

	for (int k = 0; k < count; k++) engine->command(todo[k]);
	engine->render(wave[i].data_pcm16, block);
	DSP_FlushDataCache(wave[i].data_pcm16, BYTES);

	LightLock_Lock(&lock);
	info[i] = block;
	LightLock_Unlock(&lock);
	ndspChnWaveBufAdd(0, &wave[i]);
}

static void audioThread(void*) {
	int next = 0;
	while (!quit) {
		while (!quit && (wave[next].status == NDSP_WBUF_FREE || wave[next].status == NDSP_WBUF_DONE)) {
			int waiting = 0;
			for (auto& w : wave) waiting += w.status == NDSP_WBUF_QUEUED || w.status == NDSP_WBUF_PLAYING;
			if (waiting >= BUFFERS - live) break; // one fewer while playing live: a pad is heard 12 ms sooner
			fill(next);
			next = (next + 1) % BUFFERS;
		}
		LightEvent_Wait(&wake);
	}
}

bool init() {
	LightLock_Init(&lock);
	LightEvent_Init(&wake, RESET_ONESHOT);
	if (R_FAILED(ndspInit())) return false; // usually: dspfirm.cdc has not been dumped
	samples = static_cast<s16*>(linearAlloc(BYTES * BUFFERS));
	engine = new Engine;
	inbox = new Project;
	if (!samples) { shutdown(); return false; }
	memset(samples, 0, BYTES * BUFFERS);
	DSP_FlushDataCache(samples, BYTES * BUFFERS);

	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspChnReset(0);
	ndspChnSetInterp(0, NDSP_INTERP_POLYPHASE);
	ndspChnSetRate(0, SAMPLE_RATE);
	ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
	float mix[12] = {1, 1};
	ndspChnSetMix(0, mix);

	memset(wave, 0, sizeof wave);
	for (int i = 0; i < BUFFERS; i++) {
		wave[i].data_pcm16 = samples + i * BLOCK * 2;
		wave[i].nsamples = BLOCK;
	}
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	prio = prio - 2 < 0x18 ? 0x18 : prio - 2;
	quit = false;
	thread = threadCreate(audioThread, nullptr, 16 * 1024, prio, -2, false);
	if (!thread) { shutdown(); return false; }
	ndspSetCallback(onDspFrame, nullptr);
	running = true;
	return true;
}

void shutdown() {
	if (thread) {
		quit = true;
		LightEvent_Signal(&wake);
		threadJoin(thread, U64_MAX);
		threadFree(thread);
		thread = nullptr;
	}
	if (engine) { // set only after ndspInit succeeded
		ndspSetCallback(nullptr, nullptr);
		ndspChnWaveBufClear(0);
		ndspExit();
		delete engine;
		delete inbox;
		engine = nullptr;
		inbox = nullptr;
	}
	if (samples) linearFree(samples);
	samples = nullptr;
	running = false;
}

bool ok() { return running; }

void publishHead(const ProjectHead& h) {
	if (!running) return;
	LightLock_Lock(&lock);
	static_cast<ProjectHead&>(*inbox) = h;
	headDirty = true;
	LightLock_Unlock(&lock);
}
void publishPattern(int i, const Pattern& p) {
	if (!running) return;
	LightLock_Lock(&lock);
	inbox->patterns[i] = p;
	patternDirty[i] = true;
	LightLock_Unlock(&lock);
}
void publishAll(const Project& p) {
	if (!running) return;
	LightLock_Lock(&lock);
	*inbox = p;
	headDirty = true;
	for (bool& d : patternDirty) d = true;
	LightLock_Unlock(&lock);
}

void quick(bool on) { live = on; }

void send(Command c) {
	if (!running) return;
	LightLock_Lock(&lock);
	if (queued < QUEUE) queue[queued++] = c;
	LightLock_Unlock(&lock);
}

void poll(BlockInfo& out) {
	if (!running) return;
	LightLock_Lock(&lock);
	for (int i = 0; i < BUFFERS; i++)
		if (wave[i].status == NDSP_WBUF_PLAYING) {
			last = info[i];
			const u32 at = ndspChnGetSamplePos(0);
			last.played = uint16_t(at < BLOCK ? at : BLOCK);
			break;
		}
	out = last;
	LightLock_Unlock(&lock);
}
}

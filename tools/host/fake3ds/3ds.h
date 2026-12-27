// Just enough of libctru to run platform/audio.cpp on a desktop, with a simulated DSP.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <thread>
typedef int16_t s16; typedef int32_t s32; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8; typedef s32 Result; typedef u32 Handle;
#define R_FAILED(r) ((r) < 0)
#define CUR_THREAD_HANDLE 0
#define U64_MAX UINT64_MAX
struct LightLock { std::mutex m; };
inline void LightLock_Init(LightLock*) {}
inline void LightLock_Lock(LightLock* l) { l->m.lock(); }
inline void LightLock_Unlock(LightLock* l) { l->m.unlock(); }
enum { RESET_ONESHOT };
struct LightEvent { std::mutex m; std::condition_variable c; bool on = false; };
inline void LightEvent_Init(LightEvent*, int) {}
inline void LightEvent_Signal(LightEvent* e) { { std::lock_guard g(e->m); e->on = true; } e->c.notify_one(); }
inline void LightEvent_Wait(LightEvent* e) { std::unique_lock g(e->m); e->c.wait(g, [&] { return e->on; }); e->on = false; }
typedef std::thread* Thread;
inline Thread threadCreate(void (*f)(void*), void* a, size_t, int, int, bool) { return new std::thread(f, a); }
inline void threadJoin(Thread t, uint64_t) { t->join(); }
inline void threadFree(Thread t) { delete t; }
inline Result svcGetThreadPriority(s32* o, Handle) { *o = 0x30; return 0; }
inline void* linearAlloc(size_t n) { return malloc(n); }
inline void linearFree(void* p) { free(p); }
enum { NDSP_WBUF_FREE, NDSP_WBUF_QUEUED, NDSP_WBUF_PLAYING, NDSP_WBUF_DONE };
enum { NDSP_OUTPUT_STEREO = 1, NDSP_INTERP_POLYPHASE = 0, NDSP_FORMAT_STEREO_PCM16 = 6 };
struct ndspWaveBuf { s16* data_pcm16; u32 nsamples; volatile u8 status; };
Result ndspInit(); void ndspExit();
void ndspSetCallback(void (*)(void*), void*);
void ndspChnWaveBufAdd(int, ndspWaveBuf*); void ndspChnWaveBufClear(int);
u32 ndspChnGetSamplePos(int);
void DSP_FlushDataCache(const void*, u32);
inline void ndspSetOutputMode(int) {} inline void ndspChnReset(int) {} inline void ndspChnSetInterp(int, int) {}
inline void ndspChnSetRate(int, float) {} inline void ndspChnSetFormat(int, u16) {} inline void ndspChnSetMix(int, float*) {}

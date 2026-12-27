// Just enough of libctru for platform/updater.cpp to run on a computer. The test owns the variables.
#pragma once
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef s32 Result; typedef u32 Handle; typedef std::mutex LightLock; typedef std::thread* Thread;
#define R_FAILED(r) ((r) < 0)
#define R_SUCCEEDED(r) ((r) >= 0)
#define U64_MAX UINT64_MAX
#define CUR_THREAD_HANDLE 0
#define MEDIATYPE_SD 1
#define FS_WRITE_FLUSH 1
#define IPC_MakeHeader(a, b, c) ((a) << 16 | (b) << 6 | (c))
#define IPC_Desc_StaticBuffer(n, i) ((n) << 14 | (i) << 10 | 2)
namespace fake { inline bool homebrew = true, wifi = true, home = true, sleep = true, finished = false, cancelled = false, self = false; inline int refuse = 0, sockets = 0, am = 0; inline std::string cia; }
inline void LightLock_Init(LightLock*) {} inline void LightLock_Lock(LightLock* l) { l->lock(); } inline void LightLock_Unlock(LightLock* l) { l->unlock(); }
inline bool envIsHomebrew() { return fake::homebrew; }
inline Result acInit() { return 0; } inline void acExit() {} inline Result ACU_GetWifiStatus(u32* w) { *w = fake::wifi; return 0; }
inline Result socInit(u32*, u32) { fake::sockets++; return 0; } inline Result socExit() { fake::sockets--; return 0; }
inline Result sslcInit(u32) { return 0; } inline void sslcExit() {}
inline Result amInit() { if (fake::refuse == 1) return -1; fake::am++; return 0; } inline void amExit() { fake::am--; }
inline Result AM_StartCiaInstall(int, Handle*) { fake::cia.clear(); fake::finished = fake::cancelled = false; return fake::refuse == 2 ? -1 : 0; }
inline Result FSFILE_Write(Handle, u32* w, u64 at, const void* d, u32 n, u32) { if (fake::refuse == 3) return -1; if (at != fake::cia.size()) return -1; fake::cia.append(static_cast<const char*>(d), n); *w = n; return 0; }
inline Result AM_FinishCiaInstall(Handle) { if (fake::refuse == 4) return -1; fake::finished = true; return 0; } inline Result AM_CancelCIAInstall(Handle) { fake::cancelled = true; return 0; }
inline void aptSetHomeAllowed(bool b) { fake::home = b; } inline void aptSetSleepAllowed(bool b) { fake::sleep = b; } inline void aptSetChainloaderToSelf() { fake::self = true; }
inline Result svcGetThreadPriority(s32* p, Handle) { *p = 0x30; return 0; }
inline Thread threadCreate(void (*f)(void*), void* a, size_t, int, int, bool) { return new std::thread(f, a); } inline void threadJoin(Thread t, u64) { t->join(); } inline void threadFree(Thread t) { delete t; }
inline Result svcConnectToPort(Handle*, const char*) { return -1; } inline Result svcSendSyncRequest(Handle) { return 0; } inline Result svcCloseHandle(Handle) { return 0; }
inline u32* getThreadCommandBuffer() { static u32 b[64]; return b; }

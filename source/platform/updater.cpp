#include "updater.h"
#include "../ui/version.h"
#include "https.h"
#include "storage.h"
#include <3ds.h>
#include <curl/curl.h>
#include <cstdio>
#include <cstring>
#include <malloc.h>

namespace updater {
using namespace update;
static constexpr size_t STACK = 128 * 1024; // HTTPS needs a lot
static constexpr size_t SOCKETS = 0x100000;
static constexpr const char* USUAL_PATH = "sdmc:/3ds/chipwave.3dsx";

static LightLock lock;
static Status now; // under `lock`
static char path[256] = "";
static bool title = false, installing = false;
static Thread thread = nullptr;
static volatile bool stop = false;
static volatile uint32_t done = 0;

static Kind kind() { return title ? AppCia : App3dsx; }
static void set(State s, const char* problem = "", bool offline = false) {
	LightLock_Lock(&lock);
	now.state = s;
	now.problem = problem;
	now.offline = offline;
	LightLock_Unlock(&lock);
}

static bool keepText(const void* data, size_t n, void* context) {
	char* text = static_cast<char*>(context); // TEXT_MAX bytes
	const size_t had = strlen(text);
	if (had + n >= size_t(TEXT_MAX)) return false;
	memcpy(text + had, data, n);
	text[had + n] = 0;
	return true;
}
static void lookNow() {
	static char text[TEXT_MAX];
	text[0] = 0;
	char url[160];
	latestUrl(url);
	long status;
	Offer o;
	const bool got = https::get(url, keepText, text, status, stop);
	if (!got && status != 404) { set(State::Failed, "GITHUB DIDN'T ANSWER. CHECK WI-FI AND THE CLOCK."); return; }
	if (!got || !parse(text, o)) { set(State::Failed, "NO UPDATE INFO FOUND. TRY AGAIN LATER!"); return; }
	LightLock_Lock(&lock);
	now.offer = o;
	now.size = o.size[kind()];
	now.state = compare(o.version, CHIPWAVE_VERSION) > 0 && now.size ? State::Found : State::UpToDate;
	LightLock_Unlock(&lock);
}

static bool takePiece(const void* data, size_t n, void* sink) { return static_cast<Sink*>(sink)->take(data, n); }
static const char* download(const Offer& o, Sink::Write write, void* context) { // null when all is well
	char url[160];
	fileUrl(o, kind(), url);
	Sink sink(o, kind(), write, context, &done);
	long status;
	const bool ok = https::get(url, takePiece, &sink, status, stop);
	if (stop) return "STOPPED.";
	if (sink.result == Verdict::WriteFailed) return "THE SD CARD COULDN'T BE WRITTEN. IS IT FULL?";
	if (sink.result == Verdict::Damaged || (ok && !sink.complete())) return "THE DOWNLOAD GOT DAMAGED ON THE WAY.";
	return ok ? nullptr : "THE CONNECTION WAS LOST.";
}

static bool writeFile(const void* data, size_t n, void* f) { return fwrite(data, 1, n, static_cast<FILE*>(f)) == n; }
static const char* installFile(const Offer& o) {
	char fresh[sizeof path + 8];
	snprintf(fresh, sizeof fresh, "%s.new", path);
	FILE* f = fopen(fresh, "wb");
	if (!f) return "THE SD CARD COULDN'T BE WRITTEN. IS IT FULL?";
	setvbuf(f, nullptr, _IOFBF, 32 * 1024);
	const char* problem = download(o, writeFile, f);
	if (fclose(f) && !problem) problem = "THE SD CARD COULDN'T BE WRITTEN. IS IT FULL?";
	if (!problem && !storage::replaceFile(fresh, path)) problem = "THE OLD VERSION COULDN'T BE REPLACED.";
	if (problem) remove(fresh);
	return problem;
}

struct Cia { Handle handle; u64 at; };
static bool writeCia(const void* data, size_t n, void* context) {
	Cia* c = static_cast<Cia*>(context);
	u32 written = 0;
	const Result r = FSFILE_Write(c->handle, &written, c->at, data, n, FS_WRITE_FLUSH);
	c->at += written;
	return R_SUCCEEDED(r) && written == n;
}
static const char* installTitle(const Offer& o) {
	static constexpr const char* REFUSED = "THE 3DS DIDN'T WANT TO INSTALL IT.";
	if (R_FAILED(amInit())) return REFUSED;
	Cia c = {};
	const char* problem = REFUSED;
	if (R_SUCCEEDED(AM_StartCiaInstall(MEDIATYPE_SD, &c.handle))) {
		problem = download(o, writeCia, &c);
		if (problem) AM_CancelCIAInstall(c.handle);
		else if (R_FAILED(AM_FinishCiaInstall(c.handle))) problem = REFUSED;
	}
	amExit();
	return problem;
}

static bool online() {
	u32 wifi = 0;
	if (R_FAILED(acInit())) return true; // can't tell: try anyway
	const bool ok = R_SUCCEEDED(ACU_GetWifiStatus(&wifi)) && wifi;
	acExit();
	return ok;
}
static void run(void*) {
	u32* buffer = online() ? static_cast<u32*>(memalign(0x1000, SOCKETS)) : nullptr;
	if (!buffer || R_FAILED(socInit(buffer, SOCKETS))) set(State::Failed, "NO WI-FI RIGHT NOW. CHECK THE CONNECTION.", true);
	else {
		const bool random = R_SUCCEEDED(sslcInit(0)); // where the encryption gets its random numbers
		curl_global_init(CURL_GLOBAL_DEFAULT);
		if (!installing) lookNow();
		else {
			LightLock_Lock(&lock);
			const Offer o = now.offer;
			LightLock_Unlock(&lock);
			const char* problem = title ? installTitle(o) : installFile(o);
			problem ? set(State::Failed, problem) : set(State::Done);
		}
		curl_global_cleanup();
		if (random) sslcExit();
		socExit();
	}
	free(buffer);
	if (installing) {
		aptSetHomeAllowed(true);
		aptSetSleepAllowed(true);
	}
}

static void finish() {
	if (!thread) return;
	threadJoin(thread, U64_MAX);
	threadFree(thread);
	thread = nullptr;
}
static void start(bool install) {
	finish();
	stop = false;
	done = 0;
	installing = install;
	set(install ? State::Getting : State::Looking);
	if (install) { // closing the lid or leaving would cut the download
		aptSetHomeAllowed(false);
		aptSetSleepAllowed(false);
	}
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(run, nullptr, STACK, prio + 1 > 0x3F ? 0x3F : prio + 1, -2, false);
	if (thread) return;
	aptSetHomeAllowed(true);
	aptSetSleepAllowed(true);
	set(State::Failed, "NOT ENOUGH MEMORY.");
}

void init(int argc, char* const* argv) {
	LightLock_Init(&lock);
	title = !envIsHomebrew();
	const char* from = argc > 0 && argv && argv[0] ? argv[0] : "";
	// Sent with 3dslink, or started some other way: the usual place.
	snprintf(path, sizeof path, "%s", !strncmp(from, "sdmc:/", 6) && strlen(from) < sizeof path ? from : USUAL_PATH);
}
void look() {
	cancel();
	start(false);
}
void install() {
	if (status().state == State::Found) start(true);
}
void cancel() { stop = true; }
Status status() {
	LightLock_Lock(&lock);
	Status s = now;
	LightLock_Unlock(&lock);
	if (stop && s.state != State::Done) s.state = State::Idle;
	s.progress = s.size ? float(done) / s.size : 0;
	return s;
}
void shutdown() {
	cancel();
	finish();
}

void prepareRestart() {
	if (title) { aptSetChainloaderToSelf(); return; }
	// Tell the loader which .3dsx to start next, as the Homebrew Launcher does.
	Handle loader;
	if (R_FAILED(svcConnectToPort(&loader, "hb:ldr"))) return;
	const char* file = path + 5; // without "sdmc:"
	u32* cmd = getThreadCommandBuffer();
	cmd[0] = IPC_MakeHeader(2, 0, 2);
	cmd[1] = IPC_Desc_StaticBuffer(strlen(file) + 1, 0);
	cmd[2] = u32(uintptr_t(file));
	svcSendSyncRequest(loader);
	static u32 args[0x400 / 4]; // how many, then the texts
	args[0] = 1;
	strcpy(reinterpret_cast<char*>(args + 1), path);
	cmd = getThreadCommandBuffer();
	cmd[0] = IPC_MakeHeader(3, 0, 2);
	cmd[1] = IPC_Desc_StaticBuffer(sizeof args, 1);
	cmd[2] = u32(uintptr_t(args));
	svcSendSyncRequest(loader);
	svcCloseHandle(loader);
}
}

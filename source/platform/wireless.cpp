// UDS, the system's local-play service, after devkitPro's network/uds example.
#include "wireless.h"
#include <3ds.h>
#include <cstdlib>
#include <cstring>

namespace wireless {
static constexpr u32 COMM_ID = 0x43575645; // "CWVE"
static constexpr char PASS[] = "Chip Wave song transfer 1";
static constexpr u8 CHANNEL = 1;
static constexpr int QUEUE = 16;

struct Packet { int size; u8 data[Transfer::PACKET]; };
struct Queue {
	Packet* slots = nullptr;
	int head = 0, count = 0;
	bool push(const void* d, int size) {
		if (!slots || count == QUEUE || size > Transfer::PACKET) return false;
		Packet& p = slots[(head + count++) % QUEUE];
		p.size = size;
		memcpy(p.data, d, size);
		return true;
	}
	Packet* front() { return count ? &slots[head] : nullptr; }
	void pop() { head = (head + 1) % QUEUE; count--; }
};
struct Beacon { char magic[4]; Host host; }; // travels in the network's announcement
static_assert(sizeof(Beacon) <= 0xC8);

static LightLock lock;
static bool lockReady = false;
static Thread thread = nullptr;
static volatile bool quit = false;
// Shared, under `lock`:
static State current = State::Off;
static Queue rx, tx;
static Host hosts[HOSTS];
static int hostCount = 0, wanted = -1;
// Set before the thread starts:
static bool hosting = false;
static Beacon beacon;

static void set(State s) { LightLock_Lock(&lock); current = s; LightLock_Unlock(&lock); }

static bool searchAndJoin(udsBindContext& bind) {
	u32* buf = static_cast<u32*>(malloc(0x4000));
	udsNetworkScanInfo* nets = nullptr;
	size_t count = 0;
	bool joined = false;
	set(buf ? State::Searching : State::Unavailable);
	while (buf && !quit && !joined) {
		udsNetworkScanInfo* fresh = nullptr;
		size_t n = 0;
		memset(buf, 0, 0x4000);
		if (R_SUCCEEDED(udsScanBeacons(buf, 0x4000, &fresh, &n, COMM_ID, 0, nullptr, false))) {
			LightLock_Lock(&lock);
			if (wanted < 0) { // once someone is chosen the list must stay as it was
				free(nets);
				nets = fresh;
				fresh = nullptr;
				count = 0;
				hostCount = 0;
				for (size_t i = 0; i < n && hostCount < HOSTS; i++) {
					Beacon b;
					size_t size = 0;
					if (nets[i].network.total_nodes > 1) continue; // busy with someone else
					if (R_FAILED(udsGetNetworkStructApplicationData(&nets[i].network, &b, sizeof b, &size)) || size != sizeof b || memcmp(b.magic, beacon.magic, 4)) continue;
					b.host.name[NAME_LEN] = b.host.song[NAME_LEN] = 0;
					hosts[hostCount++] = b.host;
					if (count != i) nets[count] = nets[i];
					count++;
				}
			}
			LightLock_Unlock(&lock);
			free(fresh);
		}
		LightLock_Lock(&lock);
		const int pick = wanted;
		LightLock_Unlock(&lock);
		if (pick >= 0 && size_t(pick) < count) {
			set(State::Joining);
			for (int i = 0; i < 6 && !quit && !joined; i++) {
				joined = R_SUCCEEDED(udsConnectNetwork(&nets[pick].network, PASS, sizeof PASS, &bind, UDS_BROADCAST_NETWORKNODEID, UDSCONTYPE_Client, CHANNEL, UDS_DEFAULT_RECVBUFSIZE));
				if (!joined) svcSleepThread(200000000LL);
			}
			if (!joined) { set(State::Lost); break; }
		}
		if (!joined) svcSleepThread(100000000LL);
	}
	free(nets);
	free(buf);
	return joined;
}

static bool openNetwork(udsBindContext& bind) {
	static udsNetworkStruct net;
	udsGenerateDefaultNetworkStruct(&net, COMM_ID, 0, 2);
	if (R_FAILED(udsCreateNetwork(&net, PASS, sizeof PASS, &bind, CHANNEL, UDS_DEFAULT_RECVBUFSIZE))) return false;
	if (R_FAILED(udsSetApplicationData(&beacon, sizeof beacon))) {
		udsDestroyNetwork();
		udsUnbind(&bind);
		return false;
	}
	return true;
}

static void talk(udsBindContext& bind) {
	static Packet packet;
	bool met = false;
	set(hosting ? State::Waiting : State::Connected);
	while (!quit) {
		udsConnectionStatus st;
		if (R_SUCCEEDED(udsGetConnectionStatus(&st))) {
			const bool both = st.total_nodes > 1;
			if (both && !met) { met = true; set(State::Connected); }
			if (met && !both) { set(State::Lost); return; }
		}
		for (int i = 0; i < 8; i++) {
			size_t size = 0;
			u16 from = 0;
			if (R_FAILED(udsPullPacket(&bind, packet.data, sizeof packet.data, &size, &from)) || !size) break;
			LightLock_Lock(&lock);
			rx.push(packet.data, size); // a full queue loses it, like the air might
			LightLock_Unlock(&lock);
		}
		for (int i = 0; i < 4 && met; i++) {
			LightLock_Lock(&lock);
			const Packet* p = tx.front();
			if (p) packet = *p;
			LightLock_Unlock(&lock);
			if (!p) break;
			const Result r = udsSendTo(hosting ? UDS_BROADCAST_NETWORKNODEID : UDS_HOST_NETWORKNODEID, CHANNEL, UDS_SENDFLAG_Default, packet.data, packet.size);
			if (r == Result(0xC86113F0)) break; // busy: try the same one again
			LightLock_Lock(&lock);
			tx.pop();
			LightLock_Unlock(&lock);
		}
		svcSleepThread(4000000LL);
	}
}

static void run(void*) {
	if (R_FAILED(udsInit(0x3000, nullptr))) { set(State::Unavailable); return; }
	udsBindContext bind;
	const bool ok = hosting ? openNetwork(bind) : searchAndJoin(bind);
	if (ok) {
		talk(bind);
		hosting ? udsDestroyNetwork() : udsDisconnectNetwork();
		udsUnbind(&bind);
	} else if (hosting) set(State::Unavailable);
	udsExit();
}

static void finish() { // waits for the thread of an earlier visit
	if (!thread) return;
	quit = true;
	threadJoin(thread, U64_MAX);
	threadFree(thread);
	thread = nullptr;
}
static void start(bool asHost) {
	if (!lockReady) { LightLock_Init(&lock); lockReady = true; }
	finish();
	if (!rx.slots) rx.slots = static_cast<Packet*>(malloc(QUEUE * sizeof(Packet)));
	if (!tx.slots) tx.slots = static_cast<Packet*>(malloc(QUEUE * sizeof(Packet)));
	rx.head = rx.count = tx.head = tx.count = hostCount = 0;
	wanted = -1;
	hosting = asHost;
	memcpy(beacon.magic, "CWB1", 4);
	quit = false;
	current = State::Starting;
	// Leaving for the HOME Menu or closing the lid would cut the line half-way.
	aptSetHomeAllowed(false);
	aptSetSleepAllowed(false);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(run, nullptr, 16 * 1024, prio + 1 > 0x3F ? 0x3F : prio + 1, -2, false);
	if (!thread) {
		current = State::Unavailable;
		aptSetHomeAllowed(true);
		aptSetSleepAllowed(true);
	}
}

void host(const Host& me) { finish(); beacon.host = me; start(true); }
void search() { start(false); }
int found(Host (&out)[HOSTS]) {
	LightLock_Lock(&lock);
	const int n = hostCount;
	memcpy(out, hosts, sizeof hosts);
	LightLock_Unlock(&lock);
	return n;
}
void join(int i) {
	LightLock_Lock(&lock);
	if (i < hostCount && wanted < 0) { wanted = i; current = State::Joining; }
	LightLock_Unlock(&lock);
}
State state() {
	if (!lockReady) return State::Off;
	LightLock_Lock(&lock);
	const State s = current;
	LightLock_Unlock(&lock);
	return s;
}
struct UdsPipe final : Pipe {
	bool send(const void* d, int size) override {
		LightLock_Lock(&lock);
		const bool ok = tx.push(d, size);
		LightLock_Unlock(&lock);
		return ok;
	}
	int receive(void* d, int max) override {
		LightLock_Lock(&lock);
		int n = 0;
		if (Packet* p = rx.front()) {
			n = p->size <= max ? p->size : 0;
			memcpy(d, p->data, n);
			rx.pop();
		}
		LightLock_Unlock(&lock);
		return n;
	}
};
Pipe& pipe() { static UdsPipe p; return p; }
void close() { // the thread tidies up by itself; start() or shutdown() collects it
	if (!thread) return;
	quit = true;
	set(State::Off);
	aptSetHomeAllowed(true);
	aptSetSleepAllowed(true);
}
void shutdown() {
	close();
	finish();
}
}

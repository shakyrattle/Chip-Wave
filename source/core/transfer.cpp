#include "transfer.h"
#include <cstdlib>
#include <cstring>

static constexpr int GIVE_UP = 60 * 7, REPEAT = 15; // frames
static constexpr uint8_t MAGIC[4] = {'C', 'W', 'T', 1}; // the last one is the protocol version

static void setName(char (&to)[NAME_LEN + 1], const uint8_t* from) { // from the air: trust nothing
	int n = 0;
	for (; n < NAME_LEN && from[n]; n++) to[n] = from[n] >= 32 && from[n] <= 95 ? char(from[n]) : '?';
	to[n] = 0;
}

void Transfer::reset() {
	free(bytes);
	bytes = nullptr;
	total = 0;
	count = sinceHeard = 0;
	sinceSaid = REPEAT;
	launched = false;
	other[0] = title[0] = author[0] = 0;
	memset(arrived, 0, sizeof arrived);
	memset(asked, 0, sizeof asked);
	now = Stage::Idle;
}
bool Transfer::offer(const Project& p, const char* me) {
	reset();
	bytes = static_cast<uint8_t*>(malloc(MAX_FILE_SIZE));
	if (!bytes) return false;
	total = projectEncode(p, bytes);
	sender = true;
	strncpy(mine, me, NAME_LEN);
	strcpy(title, p.name);
	strcpy(author, p.artist);
	now = Stage::Meeting;
	return true;
}
void Transfer::ask(const char* me) {
	reset();
	sender = false;
	strncpy(mine, me, NAME_LEN);
	now = Stage::Meeting;
}
void Transfer::launch() {
	if (!sender || now != Stage::Ready) return;
	launched = true;
	sinceSaid = REPEAT;
	now = Stage::Moving;
}
float Transfer::progress() const { return now == Stage::Done ? 1 : total ? float(count) / pieces() : 0; }

void Transfer::put(Pipe& pipe, Type type, const void* body, int size) {
	uint8_t b[128];
	memcpy(b, MAGIC, 4);
	b[4] = type;
	memcpy(b + 5, body, size);
	pipe.send(b, 5 + size);
	sinceSaid = 0;
}
void Transfer::sendOffer(Pipe& pipe) {
	uint8_t b[5 + 3 * NAME_LEN] = {};
	for (int i = 0; i < 4; i++) b[i] = uint8_t(total >> (8 * i));
	b[4] = launched;
	memcpy(b + 5, title, strlen(title));
	memcpy(b + 5 + NAME_LEN, author, strlen(author));
	memcpy(b + 5 + 2 * NAME_LEN, mine, strlen(mine));
	put(pipe, Offer, b, sizeof b);
}
void Transfer::sendWant(Pipe& pipe) {
	uint8_t b[4 + 2 * WINDOW] = {};
	int n = 0;
	for (int i = 0; i < pieces() && n < WINDOW; i++)
		if (!has(i)) { b[4 + n * 2] = uint8_t(i); b[5 + n * 2] = uint8_t(i >> 8); n++; }
	b[0] = uint8_t(n);
	b[2] = uint8_t(count);
	b[3] = uint8_t(count >> 8); // lets the sender show the same progress
	put(pipe, Want, b, sizeof b);
}

void Transfer::handle(Pipe& pipe, Type type, const uint8_t* b, int size) {
	if (sender) {
		if (type == Hello && size == NAME_LEN) {
			setName(other, b);
			if (now == Stage::Meeting) now = Stage::Ready;
			sendOffer(pipe);
		} else if (type == Want && size == 4 + 2 * WINDOW && now == Stage::Moving) {
			memset(asked, 0, sizeof asked); // only the latest request counts
			for (int i = 0; i < b[0] && i < WINDOW; i++) {
				const int k = b[4 + i * 2] | b[5 + i * 2] << 8;
				if (k < pieces()) asked[k / 8] |= 1 << (k % 8);
			}
			const int c = b[2] | b[3] << 8;
			if (c > count && c <= pieces()) count = c;
		} else if (type == Got && now == Stage::Moving) now = Stage::Done;
		return;
	}
	if (type == Offer && size == 5 + 3 * NAME_LEN && (now == Stage::Meeting || now == Stage::Ready)) {
		if (now == Stage::Meeting) {
			const size_t n = b[0] | b[1] << 8 | b[2] << 16 | size_t(b[3]) << 24;
			if (n < 16 || n > MAX_FILE_SIZE || !(bytes = static_cast<uint8_t*>(malloc(n)))) { now = Stage::Failed; return; }
			total = n;
			setName(title, b + 5);
			setName(author, b + 5 + NAME_LEN);
			setName(other, b + 5 + 2 * NAME_LEN);
			now = Stage::Ready;
		}
		if (b[4]) { now = Stage::Moving; sendWant(pipe); }
	} else if (type == Piece && size > 2 && now == Stage::Moving) {
		const int k = b[0] | b[1] << 8;
		if (k >= pieces()) return;
		const int len = k == pieces() - 1 ? int(total - size_t(k) * PIECE) : PIECE;
		if (size - 2 != len || has(k)) return;
		memcpy(bytes + size_t(k) * PIECE, b + 2, len);
		arrived[k / 8] |= 1 << (k % 8);
		count++;
		if (count == pieces()) { now = Stage::Done; put(pipe, Got, "", 0); }
		else if (count % WINDOW == 0) sendWant(pipe);
	}
}

void Transfer::tick(Pipe& pipe) {
	if (now == Stage::Idle || now == Stage::Failed) return;
	static uint8_t in[PACKET + 8];
	for (int i = 0; i < 16; i++) {
		const int n = pipe.receive(in, sizeof in);
		if (n <= 0) break;
		if (n < 5 || n > PACKET || memcmp(in, MAGIC, 4)) continue;
		sinceHeard = 0;
		handle(pipe, Type(in[4]), in + 5, n - 5);
	}
	sinceSaid++;
	if (now == Stage::Ready || now == Stage::Moving) {
		if (++sinceHeard > GIVE_UP) { now = Stage::Failed; return; }
	}
	if (sender) {
		if (now != Stage::Moving) return;
		if (!count && sinceSaid > REPEAT) sendOffer(pipe); // the "off it goes" may have been lost
		static uint8_t out[PACKET];
		memcpy(out, MAGIC, 4);
		out[4] = Piece;
		for (int k = 0, sent = 0; k < pieces() && sent < 3; k++) {
			if (!(asked[k / 8] >> (k % 8) & 1)) continue;
			out[5] = uint8_t(k);
			out[6] = uint8_t(k >> 8);
			const int len = k == pieces() - 1 ? int(total - size_t(k) * PIECE) : PIECE;
			memcpy(out + 7, bytes + size_t(k) * PIECE, len);
			if (!pipe.send(out, 7 + len)) break;
			asked[k / 8] &= ~(1 << (k % 8));
			sent++;
		}
	} else if (sinceSaid > REPEAT) {
		if (now == Stage::Done) put(pipe, Got, "", 0); // until the sender has surely heard it
		else if (now == Stage::Moving) sendWant(pipe);
		else {
			uint8_t name[NAME_LEN] = {};
			memcpy(name, mine, strlen(mine));
			put(pipe, Hello, name, NAME_LEN);
		}
	}
}

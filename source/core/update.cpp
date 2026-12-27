#include "update.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace update {
uint32_t crc32(uint32_t crc, const void* data, size_t size) {
	static uint32_t table[256];
	if (!table[255])
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t v = i;
			for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
			table[i] = v;
		}
	const uint8_t* p = static_cast<const uint8_t*>(data);
	crc = ~crc;
	while (size--) crc = table[(crc ^ *p++) & 255] ^ (crc >> 8);
	return ~crc;
}

static bool read(const char* v, int (&n)[3]) {
	n[0] = n[1] = n[2] = 0;
	for (int i = 0; i < 3; i++) {
		int digits = 0;
		for (; *v >= '0' && *v <= '9'; v++) {
			if (++digits > 3) return false;
			n[i] = n[i] * 10 + *v - '0';
		}
		if (!digits) return false;
		if (!*v) return i > 0;
		if (*v++ != '.') return false;
	}
	return false;
}
bool validVersion(const char* v) { int n[3]; return read(v, n); }
int compare(const char* a, const char* b) {
	int x[3], y[3];
	if (!read(a, x)) x[0] = x[1] = x[2] = 0;
	if (!read(b, y)) y[0] = y[1] = y[2] = 0;
	for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
	return 0;
}

bool parse(const char* text, Offer& o) {
	memset(&o, 0, sizeof o);
	const size_t head = strlen(HEADER);
	if (strncmp(text, HEADER, head) || (text[head] != '\n' && text[head] != '\r')) return false;
	for (const char* p = strchr(text, '\n'); p && *++p; p = strchr(p, '\n')) {
		char line[128];
		const size_t n = strcspn(p, "\r\n");
		if (n >= sizeof line) continue;
		memcpy(line, p, n);
		line[n] = 0;
		char* value = strstr(line, " = ");
		if (!value) continue; // later versions may say more
		*value = 0;
		value += 3;
		if (!strcmp(line, "version")) {
			if (!validVersion(value) || strlen(value) > size_t(VERSION_LEN)) return false; // it becomes part of an address
			strcpy(o.version, value);
		} else if (!strcmp(line, "note") && o.noteCount < NOTES) {
			char* to = o.notes[o.noteCount++];
			for (int i = 0; value[i] && i < NOTE_LEN; i++) {
				const char c = value[i] >= 'a' && value[i] <= 'z' ? char(value[i] - 32) : value[i];
				to[i] = c >= 32 && c <= 95 ? c : '?';
			}
		} else if (!strcmp(line, "3dsx") || !strcmp(line, "cia")) {
			const Kind k = line[0] == '3' ? App3dsx : AppCia;
			char* end;
			const unsigned long size = strtoul(value, &end, 10);
			if (end == value || *end != ' ' || size > MAX_SIZE) continue;
			o.size[k] = uint32_t(size);
			o.crc[k] = uint32_t(strtoul(end + 1, nullptr, 16));
		}
	}
	return o.version[0];
}

void latestUrl(char (&out)[160]) { snprintf(out, sizeof out, "%s/latest/download/update.txt", RELEASES); }
void fileUrl(const Offer& o, Kind k, char (&out)[160]) { snprintf(out, sizeof out, "%s/download/v%s/chipwave.%s", RELEASES, o.version, k == AppCia ? "cia" : "3dsx"); }

bool Sink::take(const void* data, size_t n) {
	if (result != Verdict::Ok) return false;
	if (n > size - *done) { result = Verdict::Damaged; return false; } // more than promised
	sum = crc32(sum, data, n);
	if (*done + n == size && sum != crc) result = Verdict::Damaged;
	else if (n && !write(data, n, context)) result = Verdict::WriteFailed;
	if (result != Verdict::Ok) return false;
	*done = *done + uint32_t(n);
	return true;
}
}

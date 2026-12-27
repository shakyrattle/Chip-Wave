// Runs platform/https.cpp unmodified against the real GitHub: needs the internet, so it is
// not part of run.sh. Usage: test_https (built by `make check-https`)
#include "../../source/core/update.h"
#include "../../source/platform/https.h"
#include <cstdio>
#include <cstring>
#include <string>
static bool keep(const void* d, size_t n, void* s) { static_cast<std::string*>(s)->append((const char*)d, n); return true; }
static bool toSink(const void* d, size_t n, void* s) { return static_cast<update::Sink*>(s)->take(d, n); }
static int bad = 0;
#define CHECK(c, ...) do { bool k = (c); printf("%s  ", k ? "ok  " : "FAIL"); printf(__VA_ARGS__); puts(""); bad += !k; } while (0)
int main() {
	volatile bool stop = false; long status; std::string file, again; char url[160]; update::Offer o = {}; strcpy(o.version, "0.9");
	update::fileUrl(o, update::AppCia, url);
	CHECK(https::get(url, keep, &file, status, stop) && status == 200 && file.size() > 100000, "a release's CIA arrives: %zu KB, status %ld", file.size() / 1024, status);
	o.size[update::AppCia] = file.size(); o.crc[update::AppCia] = update::crc32(0, file.data(), file.size()); volatile uint32_t done;
	{ update::Sink s(o, update::AppCia, keep, &again, &done); CHECK(https::get(url, toSink, &s, status, stop) && s.complete() && again == file, "and passes the size and checksum test"); }
	{ again.clear(); o.crc[update::AppCia] ^= 1; update::Sink s(o, update::AppCia, keep, &again, &done); CHECK(!https::get(url, toSink, &s, status, stop) && s.result == update::Verdict::Damaged && again.size() < file.size(), "a wrong checksum is caught before the last piece is written"); }
	update::latestUrl(url); file.clear(); const bool got = https::get(url, keep, &file, status, stop); update::Offer latest;
	CHECK(got ? update::parse(file.c_str(), latest) : status == 404, got ? "the newest release describes itself: %s" : "the newest release has no update.txt yet (404)%s", got ? latest.version : "");
	CHECK(!https::get("https://github.com/shakyrattle/Chip-Wave/releases/download/v0.0/nothing.cia", keep, &again, status, stop) && status == 404, "a missing file is a 404, not a file");
	CHECK(!https::get("http://github.com/", keep, &again, status, stop), "plain HTTP is refused");
	CHECK(!https::get("https://self-signed.badssl.com/", keep, &again, status, stop) && !status, "a server that can't prove who it is, is refused");
	stop = true; update::fileUrl(o, update::AppCia, url); CHECK(!https::get(url, keep, &again, status, stop), "stopping works");
	return bad;
}

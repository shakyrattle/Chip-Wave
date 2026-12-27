// Runs platform/updater.cpp with a fake console and a fake GitHub: every way an update can go wrong
// must leave the old app exactly as it was. Usage: test_updater, in an empty folder
#include "fakenet/3ds.h"
#include "../../source/platform/https.h"
#include "../../source/platform/updater.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
static std::string description, file, lastUrl; static size_t cutAt = ~size_t(0); static long answer = 200; static bool slow = false;
namespace https { bool get(const char* url, Write w, void* c, long& status, const volatile bool& stop) {
	lastUrl = url; status = answer; if (answer != 200) return false;
	const bool about = strstr(url, "update.txt"); const std::string& s = about ? description : file; const size_t end = about ? s.size() : std::min(cutAt, s.size());
	for (size_t i = 0; i < end; i += 777) { if (slow) std::this_thread::sleep_for(std::chrono::milliseconds(2)); if (stop || !w(s.data() + i, std::min<size_t>(777, end - i), c)) return false; }
	return end == s.size(); } }
static int bad = 0;
#define CHECK(c, what) do { bool k = (c); printf("%s  %s\n", k ? "ok  " : "FAIL", what); bad += !k; } while (0)
using updater::State;
static State settle() { State s; while ((s = updater::status().state) == State::Looking || s == State::Getting) std::this_thread::sleep_for(std::chrono::milliseconds(1)); return s; }
static std::string read(const char* p) { std::string s; if (FILE* f = fopen(p, "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); } return s; }
static void write(const char* p, const std::string& s) { FILE* f = fopen(p, "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static bool gone(const char* p) { struct stat s; return stat(p, &s) != 0; }
static void describe(const char* version) { char b[300]; const unsigned crc = update::crc32(0, file.data(), file.size()); snprintf(b, sizeof b, "CHIP WAVE UPDATE 1\nversion = %s\n3dsx = %zu %08x\ncia = %zu %08x\n", version, file.size(), crc, file.size(), crc); description = b; }
#define APP "sdmc:/3ds/app.3dsx"
int main(int argc, char**) {
	mkdir("sdmc:", 0777); mkdir("sdmc:/3ds", 0777); file.resize(300000); srand(3); for (char& c : file) c = char(rand());
	fake::homebrew = argc < 2; char path[] = APP; char* args[] = {path}; updater::init(1, args); describe("99.0");
	auto tidy = [] { return fake::home && fake::sleep && !fake::sockets && !fake::am && gone(APP ".new") && gone(APP ".old"); };
	auto end = [&] { updater::shutdown(); return tidy(); };
	auto kept = [&] { return fake::homebrew ? read(APP) == "old app" : !fake::finished; };
	write(APP, "old app"); updater::install(); CHECK(updater::status().state == State::Idle, "nothing installs before something is found");
	fake::wifi = false; updater::look(); CHECK(settle() == State::Failed && updater::status().offline, "no Wi-Fi is noticed"); fake::wifi = true;
	answer = 404; updater::look(); CHECK(settle() == State::Failed, "a release without a description"); answer = 0; updater::look(); CHECK(settle() == State::Failed, "no answer"); answer = 200;
	describe("0.9"); updater::look(); CHECK(settle() == State::UpToDate, "an older release is not offered"); describe("99.0");
	description = std::string(5000, 'x'); updater::look(); CHECK(settle() == State::Failed, "an endless description is cut short"); describe("99.0");
	auto attempt = [&] { updater::look(); if (settle() != State::Found) return State::Idle; updater::install(); return settle(); };
	cutAt = 200000; CHECK(attempt() == State::Failed && kept() && end(), "a lost connection keeps the old app"); cutAt = ~size_t(0);
	file[299999] ^= 1; CHECK(attempt() == State::Failed && kept() && end(), "a damaged file keeps the old app"); file[299999] ^= 1;
	slow = true; updater::look(); settle(); updater::install(); std::this_thread::sleep_for(std::chrono::milliseconds(60)); CHECK(!fake::home && !fake::sleep && updater::status().progress > 0, "HOME and sleep wait while it works"); updater::cancel(); CHECK(updater::status().state == State::Idle && end() && kept(), "cancelling keeps the old app"); slow = false;
	if (fake::homebrew) {
		mkdir(APP ".new", 0777); CHECK(attempt() == State::Failed && kept(), "an unwritable card keeps the old app"); rmdir(APP ".new");
		CHECK(attempt() == State::Done && read(APP) == file && end(), "a good update replaces the .3dsx"); CHECK(lastUrl.ends_with("/v99.0/chipwave.3dsx"), lastUrl.c_str()); CHECK(updater::status().state == State::Done, "and stays done");
		remove(APP); CHECK(attempt() == State::Done && read(APP) == file, "it also works if the old file is gone");
	} else {
		for (fake::refuse = 1; fake::refuse < 5; fake::refuse++) CHECK(attempt() == State::Failed && kept() && end(), "a refused install is reported");
		fake::refuse = 0; CHECK(attempt() == State::Done && fake::finished && !fake::cancelled && fake::cia == file && end(), "a good update is installed as a CIA"); CHECK(lastUrl.ends_with("/v99.0/chipwave.cia"), lastUrl.c_str()); CHECK(read(APP) == "old app", "and touches no .3dsx"); updater::prepareRestart(); CHECK(fake::self, "it asks to be started again");
	}
	updater::shutdown(); return bad;
}

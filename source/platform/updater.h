// The app replacing itself with a newer release: the .3dsx file it was started from,
// or the installed HOME Menu title. Works on its own thread; everything here returns at once
// unless it says otherwise.
#pragma once
#include "../core/update.h"

namespace updater {
enum class State { Idle, Looking, UpToDate, Found, Getting, Done, Failed };
struct Status {
	State state = State::Idle;
	update::Offer offer = {};
	uint32_t size = 0;    // of the file for this kind of install
	float progress = 0;   // 0..1 while Getting
	const char* problem = "";
	bool offline = false; // Failed because there is no Wi-Fi
};

void init(int argc, char* const* argv); // main's, to know which file is running
void look();
void install();        // the offer that was Found
void cancel();
Status status();
void shutdown();       // stops and waits, up to a few seconds; also before using local wireless
void prepareRestart(); // when Done, as the very last thing: the app starts again after closing
}

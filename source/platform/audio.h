// Thread-safe bridge between the UI and the audio thread.
#pragma once
#include "../core/engine.h"

namespace audio {
bool init();        // false when the DSP can't be started; the app still runs
void shutdown();
bool ok();
// Hand the audio thread its own copy of what changed.
void publishHead(const ProjectHead& h);
void publishPattern(int i, const Pattern& p);
void publishAll(const Project& p);
void send(Command c);
void poll(BlockInfo& out);      // describes the audio being heard right now
void quick(bool on);            // less sound queued ahead, for playing live
}

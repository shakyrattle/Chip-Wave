// Local wireless between two consoles, no router needed. The slow calls run on
// their own thread; everything here returns at once.
#pragma once
#include "../core/transfer.h"

namespace wireless {
constexpr int HOSTS = 4;
struct Host { char name[NAME_LEN + 1], song[NAME_LEN + 1]; }; // what the other console offers

enum class State { Off, Starting, Waiting, Searching, Joining, Connected, Lost, Unavailable };

void host(const Host& me); // be found by others
void search();             // look for hosts
int found(Host (&out)[HOSTS]);
void join(int i);          // index from the latest found()
State state();
Pipe& pipe();              // to the other console, once connected
void close();
void shutdown();           // close and wait, before the app quits
}

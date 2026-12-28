// Project files on the SD card: sdmc:/3ds/ChipWave/<NAME>.cwp
#pragma once
#include "../core/project.h"
#include <cstdio>

namespace storage {
constexpr int LIST_MAX = 200;
struct Entry { char name[NAME_LEN + 1], from[NAME_LEN + 1]; }; // from: who sent it, "" if nobody did
bool ready(); // creates the folder; re-checked on every call, so a late card is picked up
bool exists(const char* name);
void fileName(const char* name, char (&file)[NAME_LEN + 1]); // the file a project of this name is kept in
FileResult save(const Project& p);
FileResult saveAs(const Project& p, const char* file, bool remember); // keeps the file's name, whatever the project's is
FileResult renameProject(const char* file, const Project& p); // p carries the new name; the old file goes once the new one is there
bool setReceived(const char* file, const char* from); // remembers who sent it; "" forgets
FileResult load(const char* file, Project& out, bool remember = true); // `file` as list() gives it
FileResult erase(const char* file); // permanent; `file` as list() gives it
int list(Entry* out, int max); // sorted by name
bool lastName(char (&out)[NAME_LEN + 1]); // most recently saved or opened project
FILE* exportOpen(const char* name, const char* ext); // in the exports folder; replaces an earlier export
bool exportClose(FILE* f, const char* name, const char* ext, bool keep); // false if it could not be kept
// Unsaved work, kept beside the projects: one file, written a piece at a time so the app never stutters.
enum class Backup { Busy, Done, Failed };
bool backupStart(const Project& p, const char* savedAs); // takes its own copy. The earlier backup stays until this one is complete
Backup backupPump(size_t bytes);
bool backupBusy();
void backupDrop(); // saved, or given up on purpose
FileResult backupLoad(Project& out, char (&savedAs)[NAME_LEN + 1]); // savedAs: the project's own file, if it still exists
bool replaceFile(const char* fresh, const char* path); // the old file comes back if the swap fails
bool readSounds(char* text, int size); // the sounds you saved
bool writeSounds(const char* text);
bool readSettings(char* text, int size);
bool writeSettings(const char* text);
}

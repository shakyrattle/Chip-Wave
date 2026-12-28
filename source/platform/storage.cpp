#include "storage.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#ifndef CHIPWAVE_ROOT
#define CHIPWAVE_ROOT "sdmc:/3ds"
#endif

namespace storage {
static const char* const PARENT = CHIPWAVE_ROOT;
static const char* const DIR_PATH = CHIPWAVE_ROOT "/ChipWave";
static const char* const LAST_PATH = CHIPWAVE_ROOT "/ChipWave/last.txt";
static const char* const RECEIVED_PATH = CHIPWAVE_ROOT "/ChipWave/received.txt"; // lines of: file, tab, sender
static const char* const SOUNDS_PATH = CHIPWAVE_ROOT "/ChipWave/sounds.txt";
static const char* const SETTINGS_PATH = CHIPWAVE_ROOT "/ChipWave/settings.txt";

// FAT-safe file name; the exact project name is stored inside the file.
static void safeName(const char* name, char (&safe)[NAME_LEN + 1]) {
	int n = 0;
	for (const char* c = name; *c && n < NAME_LEN; c++) {
		bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == ' ' || *c == '-' || *c == '_';
		safe[n++] = ok ? *c : '_';
	}
	safe[n] = 0;
}
void fileName(const char* name, char (&file)[NAME_LEN + 1]) { safeName(name, file); }
static void pathFor(const char* name, const char* ext, char* out, size_t size) {
	char safe[NAME_LEN + 1];
	safeName(name, safe);
	snprintf(out, size, "%s/%.20s.%s", DIR_PATH, safe, ext);
}
static bool isFile(const char* path) {
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool ready() {
	mkdir(PARENT, 0777); // both may already exist
	mkdir(DIR_PATH, 0777);
	struct stat st;
	return stat(DIR_PATH, &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const char* name) {
	char path[96];
	pathFor(name, "cwp", path, sizeof path);
	return isFile(path);
}

static bool sender(const char* file, char (&from)[NAME_LEN + 1]);
static void rememberLast(const char* name) {
	if (FILE* f = fopen(LAST_PATH, "wb")) { // best effort
		fputs(name, f);
		fclose(f);
	}
}

FileResult save(const Project& p) {
	char safe[NAME_LEN + 1];
	safeName(p.name, safe);
	return saveAs(p, safe, true);
}
FileResult saveAs(const Project& p, const char* file, bool remember) {
	if (!ready()) return FileResult::NoCard;
	if (strchr(file, '/')) return FileResult::IoError;
	char path[96], temp[96], backup[96];
	snprintf(path, sizeof path, "%s/%.20s.cwp", DIR_PATH, file);
	snprintf(temp, sizeof temp, "%s/%.20s.tmp", DIR_PATH, file);
	snprintf(backup, sizeof backup, "%s/%.20s.bak", DIR_PATH, file);
	uint8_t* data = static_cast<uint8_t*>(malloc(MAX_FILE_SIZE));
	if (!data) return FileResult::IoError;
	size_t size = projectEncode(p, data);

	// Write a complete new file first, so pulling the card never costs the old one.
	FILE* f = fopen(temp, "wb");
	bool ok = f && fwrite(data, 1, size, f) == size;
	if (f) ok = fclose(f) == 0 && ok;
	free(data);
	if (!ok) { remove(temp); return FileResult::IoError; }
	if (isFile(path)) {
		remove(backup);
		if (rename(path, backup) != 0) { remove(temp); return FileResult::IoError; }
	}
	if (rename(temp, path) != 0) {
		rename(backup, path);
		remove(temp);
		return FileResult::IoError;
	}
	remove(backup);
	if (remember) rememberLast(file);
	return FileResult::Ok;
}

static FileResult read(const char* path, Project& out) {
	FILE* f = fopen(path, "rb");
	if (!f) return FileResult::IoError;
	uint8_t* data = static_cast<uint8_t*>(malloc(MAX_FILE_SIZE + 1)); // one extra byte exposes files that are too long
	size_t n = data ? fread(data, 1, MAX_FILE_SIZE + 1, f) : 0;
	bool bad = !data || ferror(f);
	fclose(f);
	FileResult r = bad ? FileResult::IoError : projectDecode(data, n, out);
	free(data);
	return r;
}

FileResult load(const char* file, Project& out, bool remember) {
	if (!ready()) return FileResult::NoCard;
	if (strchr(file, '/')) return FileResult::IoError; // stay inside our folder
	char path[96];
	snprintf(path, sizeof path, "%s/%.20s.cwp", DIR_PATH, file);
	FileResult r = read(path, out);
	if (r == FileResult::Ok && remember) rememberLast(file);
	return r;
}

FileResult erase(const char* file) {
	if (!ready()) return FileResult::NoCard;
	if (strchr(file, '/')) return FileResult::IoError;
	char path[96];
	snprintf(path, sizeof path, "%s/%.20s.cwp", DIR_PATH, file);
	if (!isFile(path) || remove(path) != 0) return FileResult::IoError;
	setReceived(file, "");
	return FileResult::Ok;
}
FileResult renameProject(const char* file, const Project& p) {
	char fresh[NAME_LEN + 1], last[NAME_LEN + 1], from[NAME_LEN + 1] = "";
	safeName(p.name, fresh);
	const bool wasLast = lastName(last) && !strcmp(last, file);
	const FileResult r = saveAs(p, fresh, wasLast);
	if (r != FileResult::Ok || !strcmp(fresh, file)) return r;
	if (sender(file, from)) setReceived(fresh, from);
	erase(file); // if this fails there are two, and nothing is lost
	return r;
}

// ---- who sent what
static char received[LIST_MAX * 2 * (NAME_LEN + 1) + 1];
static bool readText(const char* path, char* out, int size);
static const char* receivedLine(const char* file) { // in `received`, which must be fresh
	const size_t n = strlen(file);
	for (const char* p = received; *p;) {
		if (!strncmp(p, file, n) && p[n] == '\t') return p;
		p += strcspn(p, "\n");
		if (*p) p++;
	}
	return nullptr;
}
static void senderOf(const char* file, char (&from)[NAME_LEN + 1]) {
	from[0] = 0;
	const char* p = receivedLine(file);
	if (!p) return;
	p += strlen(file) + 1;
	snprintf(from, sizeof from, "%.*s", int(strcspn(p, "\r\n")), p);
}
static bool sender(const char* file, char (&from)[NAME_LEN + 1]) {
	if (!readText(RECEIVED_PATH, received, sizeof received)) received[0] = 0;
	senderOf(file, from);
	return from[0];
}
bool setReceived(const char* file, const char* from) {
	if (!ready()) return false;
	if (!readText(RECEIVED_PATH, received, sizeof received)) received[0] = 0;
	char* line = const_cast<char*>(receivedLine(file));
	if (!line && !from[0]) return true;
	if (line) { // out it goes
		const char* rest = line + strcspn(line, "\n");
		if (*rest) rest++;
		memmove(line, rest, strlen(rest) + 1);
	}
	size_t n = strlen(received);
	if (n && received[n - 1] != '\n' && n + 1 < sizeof received) { received[n++] = '\n'; received[n] = 0; }
	if (from[0]) {
		if (n + strlen(file) + strlen(from) + 3 > sizeof received) return false;
		snprintf(received + n, sizeof received - n, "%.20s\t%.20s\n", file, from);
	}
	char temp[96];
	snprintf(temp, sizeof temp, "%s/received.tmp", DIR_PATH);
	FILE* f = fopen(temp, "wb");
	bool ok = f && fputs(received, f) >= 0;
	if (f) ok = fclose(f) == 0 && ok;
	if (ok && replaceFile(temp, RECEIVED_PATH)) return true;
	remove(temp);
	return false;
}

int list(Entry* out, int max) {
	if (!readText(RECEIVED_PATH, received, sizeof received)) received[0] = 0;
	DIR* d = opendir(DIR_PATH);
	if (!d) return 0;
	int n = 0;
	while (dirent* e = readdir(d)) {
		size_t len = strlen(e->d_name);
		if (n >= max || len < 5 || len - 4 > size_t(NAME_LEN) || strcasecmp(e->d_name + len - 4, ".cwp") || e->d_name[0] == '.') continue;
		memcpy(out[n].name, e->d_name, len - 4);
		out[n].name[len - 4] = 0;
		senderOf(out[n].name, out[n].from);
		n++;
	}
	closedir(d);
	qsort(out, n, sizeof *out, [](const void* a, const void* b) { return strcasecmp(((const Entry*)a)->name, ((const Entry*)b)->name); });
	return n;
}

static void exportPath(const char* name, const char* ext, char* out, size_t size) {
	char safe[NAME_LEN + 1];
	safeName(name, safe);
	snprintf(out, size, "%s/exports/%.20s.%s", DIR_PATH, safe, ext);
}
FILE* exportOpen(const char* name, const char* ext) {
	if (!ready()) return nullptr;
	char path[96];
	snprintf(path, sizeof path, "%s/exports", DIR_PATH);
	mkdir(path, 0777);
	exportPath(name, ext, path, sizeof path);
	return fopen(path, "wb");
}
bool exportClose(FILE* f, const char* name, const char* ext, bool keep) {
	keep = fclose(f) == 0 && keep;
	if (keep) return true;
	char path[96];
	exportPath(name, ext, path, sizeof path);
	remove(path);
	return false;
}

bool replaceFile(const char* fresh, const char* path) {
	char old[300];
	snprintf(old, sizeof old, "%s.old", path);
	const bool had = isFile(path);
	remove(old);
	if (had && rename(path, old) != 0) return false;
	if (rename(fresh, path) != 0) {
		if (had) rename(old, path);
		return false;
	}
	remove(old);
	return true;
}

// "CWBK", the name of the project's own file, then the same bytes as a .cwp
static const char* const BACKUP_PATH = CHIPWAVE_ROOT "/ChipWave/backup.dat";
static const char* const BACKUP_TEMP = CHIPWAVE_ROOT "/ChipWave/backup.tmp";
static const char* const BACKUP_OLD = CHIPWAVE_ROOT "/ChipWave/backup.dat.old"; // replaceFile makes it for a moment
static constexpr size_t BACKUP_HEAD = 4 + NAME_LEN + 1;
static uint8_t* backupData = nullptr;
static size_t backupSize = 0, backupAt = 0;
static FILE* backupFile = nullptr;

static void backupEnd() {
	if (backupFile) fclose(backupFile);
	free(backupData);
	backupFile = nullptr;
	backupData = nullptr;
}
bool backupBusy() { return backupFile; }
bool backupStart(const Project& p, const char* savedAs) {
	backupEnd();
	if (!ready() || !(backupData = static_cast<uint8_t*>(malloc(BACKUP_HEAD + MAX_FILE_SIZE)))) return false;
	memset(backupData, 0, BACKUP_HEAD);
	memcpy(backupData, "CWBK", 4);
	snprintf(reinterpret_cast<char*>(backupData + 4), NAME_LEN + 1, "%s", savedAs);
	backupSize = BACKUP_HEAD + projectEncode(p, backupData + BACKUP_HEAD);
	backupAt = 0;
	backupFile = fopen(BACKUP_TEMP, "wb");
	if (!backupFile) backupEnd();
	return backupFile;
}
Backup backupPump(size_t bytes) {
	if (!backupFile) return Backup::Failed;
	if (bytes > backupSize - backupAt) bytes = backupSize - backupAt;
	bool ok = fwrite(backupData + backupAt, 1, bytes, backupFile) == bytes;
	backupAt += bytes;
	if (ok && backupAt < backupSize) return Backup::Busy;
	ok = fclose(backupFile) == 0 && ok;
	backupFile = nullptr;
	backupEnd();
	if (ok && replaceFile(BACKUP_TEMP, BACKUP_PATH)) return Backup::Done;
	remove(BACKUP_TEMP);
	return Backup::Failed;
}
void backupDrop() {
	backupEnd();
	remove(BACKUP_TEMP);
	remove(BACKUP_PATH);
	remove(BACKUP_OLD);
}
FileResult backupLoad(Project& out, char (&savedAs)[NAME_LEN + 1]) {
	savedAs[0] = 0;
	if (!ready()) return FileResult::NoCard;
	FILE* f = fopen(BACKUP_PATH, "rb");
	if (!f) f = fopen(BACKUP_OLD, "rb"); // the power went between the two renames
	if (!f) return FileResult::IoError;
	uint8_t* data = static_cast<uint8_t*>(malloc(BACKUP_HEAD + MAX_FILE_SIZE + 1));
	const size_t n = data ? fread(data, 1, BACKUP_HEAD + MAX_FILE_SIZE + 1, f) : 0;
	fclose(f);
	const FileResult r = n > BACKUP_HEAD && !memcmp(data, "CWBK", 4) ? projectDecode(data + BACKUP_HEAD, n - BACKUP_HEAD, out) : FileResult::Corrupt;
	if (r == FileResult::Ok) {
		snprintf(savedAs, sizeof savedAs, "%.*s", NAME_LEN, reinterpret_cast<const char*>(data + 4));
		if (strchr(savedAs, '/') || !exists(savedAs)) savedAs[0] = 0;
	}
	free(data);
	return r;
}

static bool readText(const char* path, char* out, int size) {
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	size_t n = fread(out, 1, size - 1, f);
	fclose(f);
	out[n] = 0;
	return n > 0;
}
bool lastName(char (&out)[NAME_LEN + 1]) {
	return ready() && readText(LAST_PATH, out, sizeof out) && !strchr(out, '/') && exists(out);
}
bool readSettings(char* text, int size) { return ready() && readText(SETTINGS_PATH, text, size); }
bool writeSettings(const char* text) {
	if (!ready()) return false;
	FILE* f = fopen(SETTINGS_PATH, "wb");
	if (!f) return false;
	bool ok = fputs(text, f) >= 0;
	return fclose(f) == 0 && ok;
}
bool readSounds(char* text, int size) { return ready() && readText(SOUNDS_PATH, text, size); }
bool writeSounds(const char* text) {
	if (!ready()) return false;
	char temp[96];
	snprintf(temp, sizeof temp, "%s/sounds.tmp", DIR_PATH);
	FILE* f = fopen(temp, "wb");
	bool ok = f && fputs(text, f) >= 0;
	if (f) ok = fclose(f) == 0 && ok;
	if (ok && replaceFile(temp, SOUNDS_PATH)) return true;
	remove(temp);
	return false;
}
}

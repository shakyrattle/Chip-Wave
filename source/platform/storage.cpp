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

static void rememberLast(const char* name) {
	if (FILE* f = fopen(LAST_PATH, "wb")) { // best effort
		fputs(name, f);
		fclose(f);
	}
}

FileResult save(const Project& p) {
	if (!ready()) return FileResult::NoCard;
	char path[96], temp[96], backup[96];
	pathFor(p.name, "cwp", path, sizeof path);
	pathFor(p.name, "tmp", temp, sizeof temp);
	pathFor(p.name, "bak", backup, sizeof backup);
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
	char safe[NAME_LEN + 1];
	safeName(p.name, safe);
	rememberLast(safe);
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
	return isFile(path) && remove(path) == 0 ? FileResult::Ok : FileResult::IoError;
}

int list(Entry* out, int max) {
	DIR* d = opendir(DIR_PATH);
	if (!d) return 0;
	int n = 0;
	while (dirent* e = readdir(d)) {
		size_t len = strlen(e->d_name);
		if (n >= max || len < 5 || len - 4 > size_t(NAME_LEN) || strcasecmp(e->d_name + len - 4, ".cwp") || e->d_name[0] == '.') continue;
		memcpy(out[n].name, e->d_name, len - 4);
		out[n++].name[len - 4] = 0;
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
}

#define _GNU_SOURCE // for strcasestr
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/file.h>
#include "defines.h"
#include "utils.h"

///////////////////////////////////////

int prefixMatch(char* pre, char* str) {
	return (strncasecmp(pre,str,strlen(pre))==0);
}
int suffixMatch(char* suf, char* str) {
	int len = strlen(suf);
	int offset = strlen(str)-len;
	return (offset>=0 && strncasecmp(suf, str+offset, len)==0);
}
int exactMatch(char* str1, char* str2) {
	if (!str1 || !str2) return 0; // NULL isn't safe here
	int len1 = strlen(str1);
	if (len1!=strlen(str2)) return 0;
	return (strncmp(str1,str2,len1)==0);
}
int containsString(char* haystack, char* needle) {
	return strcasestr(haystack, needle) != NULL;
}
int hide(char* file_name) {
	return file_name[0]=='.' || suffixMatch(".disabled", file_name) || exactMatch("map.txt", file_name);
}

void getDisplayName(const char* in_name, char* out_name) {
	char* tmp;
	// in_name is a full path (up to MAX_PATH); out_name is 256 at every caller. Both used to be strcpy'd whole into
	// 256-byte buffers, so a deep path with long names overran the stack (upstream has the same code)
	char work_name[MAX_PATH];
	snprintf(work_name, sizeof(work_name), "%s", in_name);
	
	if (suffixMatch("/" PLATFORM, work_name)) { // hide platform from Tools path...
		tmp = strrchr(work_name, '/');
		tmp[0] = '\0';
	}
	
	// extract just the filename if necessary
	tmp = strrchr(work_name, '/');
	snprintf(out_name, 256, "%s", tmp ? tmp+1 : work_name);
	
	// remove extension(s), eg. .p8.png
	while ((tmp = strrchr(out_name, '.'))!=NULL) {
		int len = strlen(tmp);
		// a real extension has no space: "Super Mario Bros. 3" and "Mr. Do!" kept their ". 3" / ". Do!" as an
		// extension and showed as "Super Mario Bros" and "Mr" (2026-10-15)
		if (len>2 && len<=5 && !strchr(tmp, ' ')) tmp[0] = '\0'; // 1-4 letter extension plus dot (was 1-3, extended for .doom files)
		else break;
	}
	
	// remove trailing parens (round and square)
	strcpy(work_name, out_name);
	while ((tmp=strrchr(out_name, '('))!=NULL || (tmp=strrchr(out_name, '['))!=NULL) {
		if (tmp==out_name) break;
		tmp[0] = '\0';
		tmp = out_name;
	}
	
	// make sure we haven't nuked the entire name
	if (out_name[0]=='\0') strcpy(out_name, work_name);
	
	// remove trailing whitespace
	tmp = out_name + strlen(out_name) - 1;
    while(tmp>out_name && isspace((unsigned char)*tmp)) tmp--;
    tmp[1] = '\0';
}
void getEmuName(const char* in_name, char* out_name) { // NOTE: out_name needs MAX_PATH length!
	char* tmp;
	snprintf(out_name, MAX_PATH, "%s", in_name); // (bounded: callers passed char[256] for MAX_PATH paths)
	tmp = out_name;
	
	// printf("--------\n  in_name: %s\n",in_name); fflush(stdout);
	
	// extract just the Roms folder name if necessary
	if (prefixMatch(ROMS_PATH, tmp) && tmp[strlen(ROMS_PATH)]=='/') { // (ROMS_PATH itself stepped past the terminator)
		tmp += strlen(ROMS_PATH) + 1;
		char* tmp2 = strchr(tmp, '/');
		if (tmp2) tmp2[0] = '\0';
		// printf("    tmp1: %s\n", tmp);
		memmove(out_name, tmp, strlen(tmp)+1); // (overlapping, so not strcpy)
		tmp = out_name;
	}

	// finally extract pak name from parenths if present
	tmp = strrchr(tmp, '(');
	if (tmp) {
		tmp += 1;
		// printf("    tmp2: %s\n", tmp);
		memmove(out_name, tmp, strlen(tmp)+1);
		tmp = strchr(out_name,')');
		if (tmp) tmp[0] = '\0'; // ("Game Boy (GB" has no closing paren)
	}
	
	// printf(" out_name: %s\n", out_name); fflush(stdout);
}
void getEmuPath(char* emu_name, char* pak_path) { // NOTE: pak_path needs MAX_PATH length!
	// Shipped paks win: copying a whole community Emus folder (NextUI's extras carry SUPA, GG, PCE...)
	// must add systems, not silently swap our tuned cores and governor brackets for untuned ones.
	// Upstream MinUI lets the card override; a different core for a shipped system goes under its own tag.
	snprintf(pak_path, MAX_PATH, "%s/Emus/%s.pak/launch.sh", PAKS_PATH, emu_name);
	if (exists(pak_path)) return;
	snprintf(pak_path, MAX_PATH, "%s/Emus/%s/%s.pak/launch.sh", SDCARD_PATH, PLATFORM, emu_name);
	if (exists(pak_path)) return;
#ifdef PLATFORM_ALIAS
	// Community paks are published under the platform folder name the wider scene uses, which is
	// not always ours (h700 == "rg35xxplus" to NextUI/MinUI pak authors). Honour that name too so
	// third-party paks install drop-in — the compat rail for "lean core, opt-in features from the
	// community that exists today" (Dan 2026-08-10). Our own name wins when both exist.
	snprintf(pak_path, MAX_PATH, "%s/Emus/%s/%s.pak/launch.sh", SDCARD_PATH, PLATFORM_ALIAS, emu_name);
	if (exists(pak_path)) return;
#endif
	snprintf(pak_path, MAX_PATH, "%s/Emus/%s.pak/launch.sh", PAKS_PATH, emu_name);
}

void normalizeNewline(char* line) {
	int len = strlen(line);
	if (len>1 && line[len-1]=='\n' && line[len-2]=='\r') { // windows!
		line[len-2] = '\n';
		line[len-1] = '\0';
	}
}
void trimTrailingNewlines(char* line) {
	int len = strlen(line);
	while (len>0 && line[len-1]=='\n') {
		line[len-1] = '\0'; // trim newline
		len -= 1;
	}
}
void trimSortingMeta(char** str) { // eg. `001) `
	// TODO: this code is suss
	char* safe = *str;
	while(isdigit(**str)) *str += 1; // ignore leading numbers

	if (*str[0]==')') { // then match a closing parenthesis
		*str += 1;
	}
	else { //  or bail, restoring the string to its original value
		*str = safe;
		return;
	}
	
	while(isblank(**str)) *str += 1; // ignore leading space
}

///////////////////////////////////////

int exists(char* path) {
	return access(path, F_OK)==0;
}
// Card-root opt-in/opt-out flags: accept the bare name OR a "<name>.txt" form, so the file works
// whether the user's OS added an extension or not. Pass the bare base (upstream's convention,
// e.g. "enable-simple-mode"); this also matches "<base>.txt".
int flagExists(char* base) {
	if (exists(base)) return 1;
	char with_txt[512];
	snprintf(with_txt, sizeof(with_txt), "%s.txt", base);
	return exists(with_txt);
}
void touch(char* path) {
	close(open(path, O_RDWR|O_CREAT, 0777));
}
void putFile(char* path, char* contents) {
	FILE* file = fopen(path, "w");
	if (file) {
		fputs(contents, file);
		fclose(file);
	}
}
void getFile(char* path, char* buffer, size_t buffer_size) {
	FILE *file = fopen(path, "r");
	if (file) {
		fseek(file, 0L, SEEK_END);
		size_t size = ftell(file);
		if (size>buffer_size-1) size = buffer_size - 1;
		rewind(file);
		fread(buffer, sizeof(char), size, file);
		fclose(file);
		buffer[size] = '\0';
	}
}
char* allocFile(char* path) { // caller must free!
	char* contents = NULL;
	FILE *file = fopen(path, "r");
	if (file) {
		fseek(file, 0L, SEEK_END);
		size_t size = ftell(file);
		contents = calloc(size+1, sizeof(char));
		fseek(file, 0L, SEEK_SET);
		fread(contents, sizeof(char), size, file);
		fclose(file);
		contents[size] = '\0';
	}
	return contents;
}
// One reader for the boot guards that wait out early boot (tg5040 undervolt arming, h700 battery check): three
// hand-rolled copies had drifted in how they treated a failed read (code review 2026-10-06). 0 when unreadable, which
// every caller treats as "too early", the safe side.
double uptime_seconds(void) {
	double up = 0;
	FILE* f = fopen("/proc/uptime", "r");
	if (f) { if (fscanf(f, "%lf", &up) != 1) up = 0; fclose(f); }
	return up;
}

int getInt(char* path) {
	int i = 0;
	FILE *file = fopen(path, "r");
	if (file!=NULL) {
		fscanf(file, "%i", &i);
		fclose(file);
	}
	return i;
}
void putInt(char* path, int value) {
	char buffer[8];
	sprintf(buffer, "%d", value);
	putFile(path, buffer);
}

uint64_t getMicroseconds(void) {
    uint64_t ret;
    struct timeval tv;

    gettimeofday(&tv, NULL);

    ret = (uint64_t)tv.tv_sec * 1000000;
    ret += (uint64_t)tv.tv_usec;

    return ret;
}

///////////////////////////////////////
// Named lists store one SD-relative content path per line.
int isRG28XX(void) {
	const char* device = getenv("DEVICE");
	return device && !strcmp(device, "rg28xx-h");
}

int isMusicTrack(const char* path) {
	const char* ext = strrchr(path, '.');
	return ext && (!strcasecmp(ext, ".mp3") || !strcasecmp(ext, ".flac") || !strcasecmp(ext, ".m4a"));
}

int isMusicAlbumPath(const char* path) {
	if (strncasecmp(path, MUSIC_PATH "/", sizeof(MUSIC_PATH))) return 0;
	const char* name = path + sizeof(MUSIC_PATH);
	return name[0] && name[0] != '.' && !strchr(name, '/');
}

int hasMusicTracks(const char* path) {
	DIR* dir = opendir(path);
	if (!dir) return 0;
	size_t prefix = strlen(path) + 1;
	struct dirent* entry;
	int found = 0;
	while ((entry = readdir(dir))) {
		if (hide(entry->d_name) || !isMusicTrack(entry->d_name) ||
			prefix + strlen(entry->d_name) >= MAX_PATH) continue;
		struct stat st;
		if (fstatat(dirfd(dir), entry->d_name, &st, 0) == 0 && S_ISREG(st.st_mode)) {
			found = 1;
			break;
		}
	}
	closedir(dir);
	return found;
}

const char* resolveLegacyMusicTrack(const char* path, char* moved) {
	if (strncmp(path, LEGACY_MUSIC_PATH "/", sizeof(LEGACY_MUSIC_PATH)) || !isMusicTrack(path)) return NULL;
	struct stat st;
	if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) return path;
	// Keep the stored list key when the user moves the album into the ROM library.
	if (snprintf(moved, MAX_PATH, "%s%s", MUSIC_PATH, path + strlen(LEGACY_MUSIC_PATH)) >= MAX_PATH)
		return NULL;
	return stat(moved, &st) == 0 && S_ISREG(st.st_mode) ? moved : NULL;
}

int Lists_names(ListName names[LIST_LIMIT]) {
	strcpy(names[0], "Favorites");
	int count = 1;
	FILE* file = fopen(LIST_CONFIG_PATH, "r");
	if (!file) return count;

	char* line = NULL;
	size_t capacity = 0;
	while (count < LIST_LIMIT && getline(&line, &capacity, file) >= 0) {
		trimTrailingNewlines(line);
		char* name = line;
		while (isspace((unsigned char)*name)) name++;
		size_t length = strlen(name);
		while (length && isspace((unsigned char)name[length - 1])) name[--length] = '\0';
		if (!length || length >= LIST_NAME_SIZE || name[0] == '#' || name[0] == '.' ||
			strpbrk(name, "/\\|:\t\r?*<>\"")) continue;

		int duplicate = 0;
		for (int i = 0; i < count; i++) {
			if (!strcasecmp(name, names[i])) duplicate = 1;
		}
		if (!duplicate) strcpy(names[count++], name);
	}
	free(line);
	fclose(file);
	return count;
}

void Lists_focus(ListName name) {
	ListName names[LIST_LIMIT];
	int count = Lists_names(names);
	char selected[LIST_NAME_SIZE + 2] = {0};
	getFile(FOCUS_LIST_PATH, selected, sizeof(selected));
	normalizeNewline(selected);
	trimTrailingNewlines(selected);
	strcpy(name, names[0]);
	for (int i = 1; i < count; i++) {
		if (!strcasecmp(selected, names[i])) {
			strcpy(name, names[i]);
			return;
		}
	}
}

void Lists_path(const char* name, char* path) {
	if (!strcmp(name, "Favorites")) strcpy(path, FAVORITE_PATH);
	else snprintf(path, MAX_PATH, "%s/.minui/lists/%s.txt", SHARED_USERDATA_PATH, name);
}

static const char* Lists_relative(const char* path) {
	if (strncmp(path, SDCARD_PATH "/", sizeof(SDCARD_PATH))) return NULL;
	if (strlen(path) >= MAX_PATH || strpbrk(path, "\r\n")) return NULL;
	return path + strlen(SDCARD_PATH);
}

int Lists_has(const char* name, const char* sd_path) {
	const char* rel = Lists_relative(sd_path);
	if (!rel) return 0;
	char path[MAX_PATH];
	Lists_path(name, path);
	FILE* file = fopen(path, "r");
	if (!file) return 0;

	int found = 0;
	char line[MAX_PATH];
	while (fgets(line, sizeof(line), file)) {
		normalizeNewline(line);
		trimTrailingNewlines(line);
		if (!strcmp(line, rel)) { found = 1; break; }
	}
	fclose(file);
	return found;
}

int Lists_toggle(const char* name, const char* sd_path) {
	const char* rel = Lists_relative(sd_path);
	if (!rel) return 0;
	mkdir(SHARED_USERDATA_PATH, 0755);
	mkdir(SHARED_USERDATA_PATH "/.minui", 0755);
	if (strcmp(name, "Favorites")) mkdir(SHARED_USERDATA_PATH "/.minui/lists", 0755);

	char path[MAX_PATH], lock_path[MAX_PATH + 5], tmp_path[MAX_PATH + 5];
	Lists_path(name, path);
	snprintf(lock_path, sizeof(lock_path), "%s.lock", path);
	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	int lock = open(lock_path, O_CREAT | O_RDWR, 0644);
	if (lock < 0) return 0;
	if (flock(lock, LOCK_EX) < 0) {
		close(lock);
		return 0;
	}

	int ok = 0;
	FILE* out = fopen(tmp_path, "w");
	if (out) {
		int was = 0, read_error = 0;
		FILE* file = fopen(path, "r");
		if (file) {
			char line[MAX_PATH];
			while (fgets(line, sizeof(line), file)) {
				normalizeNewline(line);
				trimTrailingNewlines(line);
				if (!strcmp(line, rel)) { was = 1; continue; }
				if (line[0]) fprintf(out, "%s\n", line);
			}
			read_error = ferror(file);
			fclose(file);
		}
		else read_error = exists(path);
		if (!was) fprintf(out, "%s\n", rel);
		int write_error = ferror(out);
		if (fclose(out) == 0 && !write_error && !read_error) ok = rename(tmp_path, path) == 0;
		if (!ok) unlink(tmp_path);
	}
	close(lock);
	return ok;
}

int Favorites_has(char* sd_path) {
	return Lists_has("Favorites", sd_path);
}

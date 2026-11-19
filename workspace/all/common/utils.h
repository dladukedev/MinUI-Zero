#ifndef UTILS_H
#define UTILS_H

#include <stdint.h>

int prefixMatch(char* pre, char* str);
int suffixMatch(char* suf, char* str);
int exactMatch(char* str1, char* str2);
int containsString(char* haystack, char* needle);
int hide(char* file_name);

void getDisplayName(const char* in_name, char* out_name); // out_name needs 256 bytes
void getEmuName(const char* in_name, char* out_name); // out_name needs MAX_PATH bytes
void getEmuPath(char* emu_name, char* pak_path); // pak_path needs MAX_PATH bytes

void normalizeNewline(char* line);
void trimTrailingNewlines(char* line);
void trimSortingMeta(char** str);

int exists(char* path);
int flagExists(char* base); // true if <base> or <base>.txt exists (card-root flag, either form)
void touch(char* path);
void putFile(char* path, char* contents);
char* allocFile(char* path); // caller must free
void getFile(char* path, char* buffer, size_t buffer_size);
void putInt(char* path, int value);
int getInt(char* path);

#define LIST_LIMIT 32
#define LIST_NAME_SIZE 49
typedef char ListName[LIST_NAME_SIZE];
int Lists_names(ListName names[LIST_LIMIT]);
void Lists_focus(ListName name);
void Lists_path(const char* name, char* path);
int Lists_has(const char* name, const char* sd_path);
int Lists_toggle(const char* name, const char* sd_path);
int isMusicTrack(const char* path);
int isMusicAlbumPath(const char* path);
int hasMusicTracks(const char* path);
const char* resolveLegacyMusicTrack(const char* path, char* moved);
int isRG28XX(void);

int Favorites_has(char* sd_path);      // is this rom (absolute card path) in the list?

uint64_t getMicroseconds(void);
double uptime_seconds(void); // /proc/uptime, 0 if unreadable (boot guards: an unreadable clock reads as "too early")

#endif

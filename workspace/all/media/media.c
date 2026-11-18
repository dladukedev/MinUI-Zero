#define _GNU_SOURCE
#include <dirent.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <msettings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "defines.h"
#include "api.h"
#include "utils.h"

static mpv_handle* player;
static SDL_atomic_t frame_ready;
static int slept;
static int exit_player;

static int menuExit(void) {
	if (PAD_tappedMenu(SDL_GetTicks())) exit_player = 1;
	return exit_player;
}

static int regularFile(const char* path) {
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static const char* basenameOf(const char* path) {
	const char* slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static void drawLabel(SDL_Surface* screen, const char* title, int x, int y, int width) {
	char text[MAX_PATH];
	GFX_truncateText(font.small, title, text, width, 0);
	SDL_Surface* label = TTF_RenderUTF8_Blended(font.small, text, COLOR_WHITE);
	if (label) {
		SDL_BlitSurface(label, NULL, screen, &(SDL_Rect){.x = x, .y = y});
		SDL_FreeSurface(label);
	}
}

static void showMessage(SDL_Surface* screen, char* message) {
	int dirty = 1, setting = 0;
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (menuExit()) return;
		PWR_update(&dirty, &setting, NULL, NULL);
		if (dirty) {
			GFX_clear(screen);
			GFX_blitMessage(font.large, message, screen, NULL);
			GFX_blitButtonGroup((char*[]){"M", "EXIT", NULL}, 0, screen, 1);
			GFX_flip(screen);
			dirty = 0;
		}
		else GFX_sync();
	}
}

static int alphaOrder(const struct dirent** a, const struct dirent** b) {
	return strcasecmp((*a)->d_name, (*b)->d_name);
}

static int choose(SDL_Surface* screen, const char* title, char** paths, int count, int selected) {
	int dirty = 1, setting = 0;
	int top = 0;
	int row_h = SCALE1(PILL_SIZE);
	int offset = SCALE1(PADDING + PILL_SIZE);
	int visible = MAX(1, (screen->h - 2 * offset) / row_h);
	SDL_Surface* cover = NULL;
	int cover_index = -1;
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (menuExit() || PAD_justPressed(BTN_A)) {
			SDL_FreeSurface(cover);
			return exit_player ? -1 : selected;
		}
		if (PAD_justRepeated(BTN_UP)) {
			selected = (selected + count - 1) % count;
			dirty = 1;
		}
		if (PAD_justRepeated(BTN_DOWN)) {
			selected = (selected + 1) % count;
			dirty = 1;
		}
		PWR_update(&dirty, &setting, NULL, NULL);
		if (dirty) {
			if (selected < top) top = selected;
			if (selected >= top + visible) top = selected - visible + 1;
			GFX_clear(screen);
			GFX_blitHardwareGroup(screen, setting);
			int label_x = SCALE1(PADDING * 2);
			drawLabel(screen, title, label_x, SCALE1(PADDING), screen->w - 2 * label_x);
			if (cover_index != selected) {
				SDL_FreeSurface(cover);
				cover = GFX_loadArtwork(paths[selected], 1);
				cover_index = selected;
			}
			SDL_Rect art = GFX_blitArtwork(cover, screen, screen->h - offset);
			for (int i = top; i < count && i < top + visible; i++) {
				int y = offset + (i - top) * row_h;
				int right = art.w && y + row_h > art.y && y < art.y + art.h ? art.x : screen->w;
				char name[MAX_PATH];
				int width = GFX_truncateText(font.small, basenameOf(paths[i]), name,
					right - SCALE1(PADDING * 2), SCALE1(PADDING * 2));
				if (i == selected)
					GFX_blitPill(ASSET_WHITE_PILL, screen, &(SDL_Rect){SCALE1(PADDING), y, width, row_h});
				SDL_Surface* label = TTF_RenderUTF8_Blended(font.small, name, i == selected ? COLOR_BLACK : COLOR_WHITE);
				if (label) {
					SDL_BlitSurface(label, NULL, screen, &(SDL_Rect){.x = SCALE1(PADDING * 2), .y = y + (row_h - label->h) / 2});
					SDL_FreeSurface(label);
				}
			}
			GFX_blitButtonGroup((char*[]){"M", "EXIT", "A", "PLAY", NULL}, 0, screen, 1);
			GFX_flip(screen);
			dirty = 0;
		}
		else GFX_sync();
	}
}

static int folderContents(const char* folder, int albums, char*** paths) {
	struct dirent** entries;
	int count = scandir(folder, &entries, NULL, albums ? alphaOrder : versionsort);
	*paths = NULL;
	if (count < 0) return 0;
	char** found = calloc((size_t)count, sizeof(*found));
	int used = 0;
	for (int i = 0; i < count; i++) {
		const char* name = entries[i]->d_name;
		char path[MAX_PATH];
		struct stat st;
		if (found && name[0] != '.' && snprintf(path, sizeof(path), "%s/%s", folder, name) < (int)sizeof(path)
			&& stat(path, &st) == 0) {
			if ((albums && S_ISDIR(st.st_mode)) || (!albums && S_ISREG(st.st_mode) && isMusicTrack(name))) {
				char* copy = strdup(path);
				if (copy) found[used++] = copy;
			}
		}
		free(entries[i]);
	}
	free(entries);
	*paths = found;
	return used;
}

static void freeContents(char** paths, int count) {
	for (int i = 0; i < count; i++) free(paths[i]);
	free(paths);
}

static void frameAvailable(void* context) {
	SDL_AtomicSet(context, 1);
}

static void setPaused(int paused) {
	mpv_set_property_async(player, 0, "pause", MPV_FORMAT_FLAG, &paused);
}

static void beforeSleep(void) {
	setPaused(1);
}

static void afterSleep(void) {
	slept = 1;
}

static int initPlayer(int movie) {
	player = mpv_create();
	if (!player) return -1;
	// The donor mpv can be built without scripting, in which case this option is absent.
	int scripts = mpv_set_option_string(player, "load-scripts", "no");
	if (scripts < 0 && scripts != MPV_ERROR_OPTION_NOT_FOUND) return scripts;
	const char* options[][2] = {
		{"config", "no"}, {"idle", "yes"}, {"ao", "alsa"},
		{"access-references", "no"},
		{"vo", movie ? "libmpv" : "null"}, {"vid", movie ? "auto" : "no"},
		{"pause", movie ? "no" : "yes"},
		{"hwdec", "no"}, {"sws-fast", "yes"}
	};
	for (size_t i = 0; i < sizeof(options) / sizeof(*options); i++) {
		int result = mpv_set_option_string(player, options[i][0], options[i][1]);
		if (result < 0) {
			fprintf(stderr, "Media Player: %s: %s\n", options[i][0], mpv_error_string(result));
			return result;
		}
	}
	return mpv_initialize(player);
}

static void musicTag(const char* property, const char* fallback, char* out) {
	char* value = mpv_get_property_string(player, property);
	snprintf(out, MAX_PATH, "%s", value && *value ? value : fallback);
	mpv_free(value);
}

static void formatTime(char* out, size_t size, int64_t seconds) {
	if (seconds < 0) snprintf(out, size, "--:--");
	else if (seconds >= 3600)
		snprintf(out, size, "%lld:%02lld:%02lld", (long long)(seconds / 3600),
			(long long)(seconds / 60 % 60), (long long)(seconds % 60));
	else snprintf(out, size, "%lld:%02lld", (long long)(seconds / 60), (long long)(seconds % 60));
}

static void drawMusic(SDL_Surface* screen, SDL_Surface* cover, const char* title,
	const char* artist, const char* album, int64_t elapsed, int64_t duration) {
	int pad = SCALE1(PADDING);
	int art_size = MIN(screen->w * 5 / 12, screen->h - 4 * SCALE1(PILL_SIZE));
	int y = (screen->h - art_size) / 2;
	int x = art_size + 3 * pad;
	int width = screen->w - x - pad;
	int line = TTF_FontHeight(font.small) + pad;
	if (cover) {
		double scale = MIN((double)art_size / cover->w, (double)art_size / cover->h);
		int w = MAX(1, (int)(cover->w * scale));
		int h = MAX(1, (int)(cover->h * scale));
		SDL_Rect dest = {pad + (art_size - w) / 2, y + (art_size - h) / 2, w, h};
		SDL_BlitScaled(cover, NULL, screen, &dest);
	}
	drawLabel(screen, title, x, y, width);
	drawLabel(screen, artist, x, y + line, width);
	drawLabel(screen, album, x, y + 2 * line, width);
	char current[32], total[32], time[68];
	formatTime(current, sizeof(current), elapsed);
	formatTime(total, sizeof(total), duration);
	snprintf(time, sizeof(time), "%s / %s", current, total);
	drawLabel(screen, time, x, y + art_size - line, width);
}

enum { PLAYLIST_POS = 1, IDLE_ACTIVE, TIME_POS, DURATION };

static void play(SDL_Surface* screen, char** paths, int count, int movie) {
	int lists_locked = flagExists(LOCK_LISTS_PATH);
	SDL_Surface* cover = NULL;
	mpv_render_context* renderer = NULL;
	void* pixels = NULL;
	int size[2] = {screen->w, screen->h};
	size_t stride = ((size_t)screen->w * 4 + 63) & ~(size_t)63;
	char* error = "Could not start Media Player";
	if (initPlayer(movie) < 0) goto done;
	if (movie) {
		mpv_render_param init[] = {
			{MPV_RENDER_PARAM_API_TYPE, MPV_RENDER_API_TYPE_SW}, {0}
		};
		if (posix_memalign(&pixels, 64, stride * screen->h) != 0 ||
			mpv_render_context_create(&renderer, player, init) < 0) goto done;
		memset(pixels, 0, stride * screen->h);
		SDL_AtomicSet(&frame_ready, 0);
		mpv_render_context_set_update_callback(renderer, frameAvailable, &frame_ready);
	}
	if (movie) {
		if (mpv_command_async(player, 1, (const char*[]){"loadfile", paths[0], "replace", NULL}) < 0) goto done;
	}
	else {
		mpv_observe_property(player, PLAYLIST_POS, "playlist-pos", MPV_FORMAT_INT64);
		mpv_observe_property(player, IDLE_ACTIVE, "idle-active", MPV_FORMAT_FLAG);
		mpv_observe_property(player, TIME_POS, "time-pos", MPV_FORMAT_DOUBLE);
		mpv_observe_property(player, DURATION, "duration", MPV_FORMAT_DOUBLE);
		for (int i = 0; i < count; i++) {
			const char* mode = i == 0 ? "replace" : "append";
			if (mpv_command(player, (const char*[]){"loadfile", paths[i], mode, NULL}) < 0) goto done;
		}
		if (mpv_set_property_string(player, "pause", "no") < 0) goto done;
	}

	char folder[MAX_PATH] = "", title[MAX_PATH], artist[MAX_PATH] = "", album[MAX_PATH] = "";
	int64_t elapsed = 0, duration = -1;
	snprintf(title, sizeof(title), "%s", basenameOf(paths[0]));
	if (!movie) {
		size_t length = (size_t)(basenameOf(paths[0]) - paths[0]);
		if (length > 0 && length <= sizeof(folder)) memcpy(folder, paths[0], length - 1);
		snprintf(album, sizeof(album), "%s", basenameOf(folder));
		SDL_Surface* artwork = GFX_loadArtwork(folder, 1);
		if (artwork) {
			cover = SDL_ConvertSurface(artwork, screen->format, 0);
			SDL_FreeSurface(artwork);
		}
	}

	error = NULL;
	int dirty = 1, setting = 0, paused = 0, finished = 0, track = 0;
	int loaded = 0;
	int favorite = Favorites_has(paths[0]);
	slept = 0;
	while (!finished) {
		GFX_startFrame();
		PAD_poll();
		if (menuExit() || (!movie && PAD_justPressed(BTN_B))) break;
		if (PAD_justPressed(BTN_A)) {
			paused = !paused;
			setPaused(paused);
			dirty = 1;
		}
		if (paused && !lists_locked && PAD_justPressed(BTN_Y)) {
			if (GFX_editLists(screen, paths[track], 1, beforeSleep, afterSleep, NULL) < 0) {
				exit_player = 1;
				break;
			}
			favorite = Favorites_has(paths[track]);
			dirty = 1;
		}
		if (PAD_justRepeated(BTN_LEFT) || PAD_justRepeated(BTN_RIGHT)) {
			const char* step = PAD_justRepeated(BTN_LEFT) ? "-10" : "10";
			mpv_command_async(player, 0, (const char*[]){"seek", step, "relative", NULL});
		}
		if (!movie && PAD_justPressed(BTN_R1))
			mpv_command_async(player, 0, (const char*[]){"playlist-next", "weak", NULL});
		if (!movie && PAD_justPressed(BTN_L1))
			mpv_command_async(player, 0, (const char*[]){"playlist-prev", "weak", NULL});

		mpv_event* event;
		while ((event = mpv_wait_event(player, 0))->event_id != MPV_EVENT_NONE) {
			if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
				mpv_event_property* prop = event->data;
				if (event->reply_userdata == IDLE_ACTIVE && prop->format == MPV_FORMAT_FLAG && loaded && *(int*)prop->data) {
					finished = 1;
				}
				else if (event->reply_userdata == PLAYLIST_POS && prop->format == MPV_FORMAT_INT64) {
					int64_t pos = *(int64_t*)prop->data;
					if (pos >= 0 && pos < count) {
						track = (int)pos;
						favorite = Favorites_has(paths[track]);
						dirty = 1;
					}
				}
				else if (event->reply_userdata == TIME_POS || event->reply_userdata == DURATION) {
					int64_t* value = event->reply_userdata == TIME_POS ? &elapsed : &duration;
					int64_t seconds = prop->format == MPV_FORMAT_DOUBLE ? (int64_t)*(double*)prop->data : -1;
					if (*value != seconds) {
						*value = seconds;
						dirty = 1;
					}
				}
			}
			else if (event->event_id == MPV_EVENT_FILE_LOADED) {
				loaded = 1;
				if (!movie) {
					musicTag("metadata/by-key/title", basenameOf(paths[track]), title);
					musicTag("metadata/by-key/artist", "", artist);
					musicTag("metadata/by-key/album", basenameOf(folder), album);
					dirty = 1;
				}
			}
			else if (event->event_id == MPV_EVENT_END_FILE) {
				mpv_event_end_file* end = event->data;
				if (end->reason == MPV_END_FILE_REASON_ERROR) {
					fprintf(stderr, "Media Player: %s\n", mpv_error_string(end->error));
					error = "Could not play this file";
					finished = 1;
				}
				else if (end->reason == MPV_END_FILE_REASON_EOF && movie)
					finished = 1;
			}
			else if (event->event_id == MPV_EVENT_SHUTDOWN ||
				(event->event_id == MPV_EVENT_COMMAND_REPLY && event->reply_userdata == 1 && event->error < 0)) {
				error = "Could not load media";
				finished = 1;
			}
		}
		if (finished) break;

		if (paused) PWR_enableAutosleep();
		else PWR_disableAutosleep();
		PWR_update(&dirty, &setting, beforeSleep, afterSleep);
		if (slept) {
			paused = 1;
			slept = 0;
		}
		if (renderer && SDL_AtomicCAS(&frame_ready, 1, 0) &&
			(mpv_render_context_update(renderer) & MPV_RENDER_UPDATE_FRAME)) {
			mpv_render_param frame[] = {
				{MPV_RENDER_PARAM_SW_SIZE, size}, {MPV_RENDER_PARAM_SW_FORMAT, "rgb0"},
				{MPV_RENDER_PARAM_SW_STRIDE, &stride}, {MPV_RENDER_PARAM_SW_POINTER, pixels}, {0}
			};
			if (mpv_render_context_render(renderer, frame) >= 0) dirty = 1;
		}
		if (dirty) {
			if (movie && !paused) {
				SDL_ConvertPixels(size[0], size[1], SDL_PIXELFORMAT_ABGR8888, pixels, (int)stride,
					screen->format->format, screen->pixels, screen->pitch);
			}
			else {
				GFX_clear(screen);
				char label[MAX_PATH];
				snprintf(label, sizeof(label), "%s%.*s", favorite ? "★ " : "", MAX_PATH - 5, title);
				if (movie) {
					int x = SCALE1(PADDING * 2);
					drawLabel(screen, label, x, SCALE1(PADDING + PILL_SIZE), screen->w - 2 * x);
					GFX_blitMessage(font.large, "Paused", screen, NULL);
				}
				else drawMusic(screen, cover, label, artist, album, elapsed, duration);
				GFX_blitButtonGroup((char*[]){movie ? "M" : "B", movie ? "EXIT" : "BACK",
					"A", paused ? "PLAY" : "PAUSE", NULL}, 0, screen, 1);
				if (paused && !lists_locked)
					GFX_blitButtonGroup((char*[]){"Y", "LISTS", NULL}, 0, screen, 0);
			}
			if (setting) GFX_blitHardwareGroup(screen, setting);
			GFX_flip(screen);
			if (renderer) mpv_render_context_report_swap(renderer);
			dirty = 0;
		}
		else GFX_sync();
	}

done:
	PWR_enableAutosleep();
	if (renderer) mpv_render_context_free(renderer);
	if (player) mpv_terminate_destroy(player);
	player = NULL;
	free(pixels);
	SDL_FreeSurface(cover);
	if (error) showMessage(screen, error);
}

static void browseMusic(SDL_Surface* screen) {
	char** albums;
	int count = folderContents(MUSIC_PATH, 1, &albums);
	if (!count) showMessage(screen, "Add album folders to Music");
	int album = 0;
	while (!exit_player && count && (album = choose(screen, "Music", albums, count, album)) >= 0) {
		char** tracks;
		int n = folderContents(albums[album], 0, &tracks);
		if (!n) showMessage(screen, "No MP3, FLAC or M4A tracks");
		else play(screen, tracks, n, 0);
		freeContents(tracks, n);
	}
	freeContents(albums, count);
}

int main(int argc, char** argv) {
	if (argc != 2) return EXIT_FAILURE;
	SDL_Surface* screen = GFX_init(MODE_MAIN);
	PAD_init();
	PWR_init();
	InitSettings();

	if (!strcmp(argv[1], "--music")) browseMusic(screen);
	else if (!strncmp(argv[1], MUSIC_PATH "/", sizeof(MUSIC_PATH)) && isMusicTrack(argv[1]) && regularFile(argv[1]))
		play(screen, argv + 1, 1, 0);
	else {
		char tag[MAX_PATH];
		getEmuName(argv[1], tag);
		const char* ext = strrchr(argv[1], '.');
		if (strncmp(argv[1], ROMS_PATH "/", sizeof(ROMS_PATH)) || strcmp(tag, "MEDIA") ||
			!ext || strcasecmp(ext, ".mp4") || !regularFile(argv[1])) {
			showMessage(screen, "Choose an MP4 from Movies");
		}
		else play(screen, argv + 1, 1, 1);
	}

	QuitSettings();
	PWR_quit();
	PAD_quit();
	GFX_quit();
	return EXIT_SUCCESS;
}

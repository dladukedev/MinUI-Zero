#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <dirent.h>
#include <dlfcn.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <msettings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "defines.h"
#include "api.h"
#include "utils.h"

static mpv_handle* player;
static SDL_atomic_t frame_ready;
static int slept;
static int exit_player;
static int software_audio_pause;

// The RG28XX PCM can stall after hardware pause. Let libmpv drop the
// PCM buffer on pause and restart it on resume, as it does for non-pausable devices.
int snd_pcm_hw_params_can_pause(const snd_pcm_hw_params_t* params) {
	if (software_audio_pause) return 0;
	int (*can_pause)(const snd_pcm_hw_params_t*) = dlsym(RTLD_NEXT, "snd_pcm_hw_params_can_pause");
	return can_pause ? can_pause(params) : 0;
}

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

static void drawLabel(SDL_Surface* screen, TTF_Font* face, const char* title, int x, int y, int width) {
	char text[2 * MAX_PATH + sizeof("★  - ")];
	if (!*title || width <= 0 || GFX_truncateText(face, title, text, width, 0) > width) return;
	SDL_Surface* label = TTF_RenderUTF8_Blended(face, text, COLOR_WHITE);
	if (label) {
		SDL_BlitSurface(label, NULL, screen, &(SDL_Rect){x, y - label->h / 2});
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

static int albumTracks(const char* folder, char*** paths) {
	struct dirent** entries;
	int count = scandir(folder, &entries, NULL, versionsort);
	*paths = NULL;
	if (count < 0) return 0;
	char** found = calloc((size_t)count, sizeof(*found));
	int used = 0;
	for (int i = 0; i < count; i++) {
		char* name = entries[i]->d_name;
		char path[MAX_PATH];
		if (found && !hide(name) && isMusicTrack(name) &&
			snprintf(path, sizeof(path), "%s/%s", folder, name) < (int)sizeof(path) && regularFile(path)) {
			char* copy = strdup(path);
			if (copy) found[used++] = copy;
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

enum { LOAD_MOVIE = 1, PLAYLIST_POS, IDLE_ACTIVE, TIME_POS, DURATION,
	PAUSE_MEDIA, RESUME_MEDIA, RESUME_POSITION, BUFFERING, SEEKING, AUDIO_OUTPUT, RECOVER_RESUME };
enum { RESUME_WATCH, RESUME_REOPEN, RESUME_SEEK, RESUME_VERIFY };
#define RESUME_STALL_MS 1500

static int setPaused(int paused, uint64_t reply) {
	int result = mpv_set_property_async(player, reply, "pause", MPV_FORMAT_FLAG, &paused);
	if (result < 0) fprintf(stderr, "Media Player: pause request: %s\n", mpv_error_string(result));
	return result;
}

static int seekChapter(int step) {
	int64_t count, chapter;
	if (mpv_get_property(player, "chapters", MPV_FORMAT_INT64, &count) < 0 || count == 0 ||
		mpv_get_property(player, "chapter", MPV_FORMAT_INT64, &chapter) < 0) return 0;
	chapter += step;
	return chapter >= 0 && chapter < count &&
		mpv_set_property_async(player, 0, "chapter", MPV_FORMAT_INT64, &chapter) >= 0;
}

static void beforeSleep(void) {
	setPaused(1, 0);
}

static void afterSleep(void) {
	slept = 1;
}

static int initPlayer(int movie) {
	const char* device = getenv("DEVICE");
	software_audio_pause = getenv("ZERO_H700_BASEOS") && device && !strcmp(device, "rg28xx-h");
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
	const char* artist, const char* album, int64_t elapsed, int64_t duration,
	int track_index, int track_count, int favorite, int menu_hints, int setting) {
	int margin = screen->w / 15;
	int gap = SCALE1(5);
	int pill = SCALE1(PILL_SIZE);
	int header_y = screen->h * 3 / 25;
	int status_width = GFX_blitHardwareGroup(screen, setting);
	int header_right = screen->w - SCALE1(PADDING) - status_width;
	drawLabel(screen, font.large, album, margin, header_y, header_right - margin - gap);

	int footer_height = TTF_FontHeight(font.medium);
	int footer_margin = screen->w / 20;
	int footer_right = screen->w - footer_margin;
	int footer_y = MIN(screen->h * 19 / 20, screen->h - footer_height / 2 - gap);
	if (menu_hints)
		footer_y = MIN(footer_y, screen->h - SCALE1(PADDING + PILL_SIZE) - gap - footer_height / 2);
	int time_y = MIN(screen->h * 17 / 20, footer_y - footer_height - gap);

	int header_height = MAX(pill, TTF_FontHeight(font.large));
	int header_bottom = MAX(header_y + header_height / 2, SCALE1(PADDING) + pill);
	int art_top = header_bottom + gap;
	int art_bottom = time_y - footer_height / 2 - gap;
	int art_size = MIN(screen->h * 3 / 5, screen->w - 2 * margin);
	art_size = MIN(art_size, art_bottom - art_top);
	if (cover && art_size > 0) {
		double scale = MIN((double)art_size / cover->w, (double)art_size / cover->h);
		int w = MAX(1, (int)(cover->w * scale));
		int h = MAX(1, (int)(cover->h * scale));
		int y = MAX(art_top, MIN((screen->h - h) / 2, art_bottom - h));
		SDL_Rect dest = {(screen->w - w) / 2, y, w, h};
		SDL_BlitScaled(cover, NULL, screen, &dest);
	}

	char current[32], total[32], time[68];
	formatTime(current, sizeof(current), elapsed);
	formatTime(total, sizeof(total), duration);
	snprintf(time, sizeof(time), "%s / %s", current, total);
	SDL_Surface* timing = TTF_RenderUTF8_Blended(font.medium, time, COLOR_WHITE);
	if (timing) {
		SDL_BlitSurface(timing, NULL, screen, &(SDL_Rect){(screen->w - timing->w) / 2, time_y - timing->h / 2});
		SDL_FreeSurface(timing);
	}

	char count[32];
	snprintf(count, sizeof(count), "%d / %d", track_index + 1, track_count);
	SDL_Surface* counter = TTF_RenderUTF8_Blended(font.medium, count, COLOR_WHITE);
	int track_right = footer_right;
	if (counter) {
		int x = footer_right - counter->w;
		SDL_BlitSurface(counter, NULL, screen, &(SDL_Rect){x, footer_y - counter->h / 2});
		SDL_FreeSurface(counter);
		track_right = x - gap;
	}

	char track[2 * MAX_PATH + sizeof("★  - ")];
	snprintf(track, sizeof(track), "%s%s%s%s", favorite ? "★ " : "", title,
		*artist ? " - " : "", artist);
	drawLabel(screen, font.medium, track, footer_margin, footer_y, track_right - footer_margin);
}

static void play(SDL_Surface* screen, char** paths, int count, int movie, char* list_path) {
	int lists_locked = flagExists(LOCK_LISTS_PATH);
	int menu_hints = !flagExists(NO_HINTS_PATH);
	int show_clock = !movie && exists(SHOW_CLOCK_PATH);
	time_t clock_minute = show_clock ? time(NULL) / 60 : 0;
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
	mpv_request_log_messages(player, "warn");
	mpv_observe_property(player, BUFFERING, "paused-for-cache", MPV_FORMAT_FLAG);
	mpv_observe_property(player, SEEKING, "seeking", MPV_FORMAT_FLAG);
	mpv_observe_property(player, AUDIO_OUTPUT, "current-ao", MPV_FORMAT_STRING);
	if (movie) {
		if (mpv_command_async(player, LOAD_MOVIE, (const char*[]){"loadfile", paths[0], "replace", NULL}) < 0) goto done;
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
	if (!movie) {
		snprintf(title, sizeof(title), "%s", basenameOf(paths[0]));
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
	int buffering = 0, seeking = 0, audio_output = 0, discard_pause_reply = 0, recovering = 0;
	uint64_t pause_pending = 0;
	uint32_t resume_at = 0;
	double resume_position = -1;
	int favorite = !movie && Favorites_has(list_path);
	slept = 0;
	while (!finished) {
		GFX_startFrame();
		PAD_poll();
		if (menuExit()) break;
		if (PAD_justPressed(BTN_START) && !pause_pending) {
			uint64_t reply = paused ? RESUME_MEDIA : PAUSE_MEDIA;
			if (setPaused(!paused, reply) >= 0) pause_pending = reply;
		}
		if (paused && !lists_locked && PAD_justPressed(BTN_Y)) {
			if (GFX_editLists(screen, list_path, NULL, 1, beforeSleep, afterSleep, NULL) < 0) {
				exit_player = 1;
				break;
			}
			if (!movie) favorite = Favorites_has(list_path);
			dirty = 1;
		}
		int seek_requested = 0;
		if (PAD_justRepeated(BTN_LEFT) || PAD_justRepeated(BTN_RIGHT)) {
			const char* step = PAD_justRepeated(BTN_LEFT) ? "-10" : "10";
			seek_requested = mpv_command_async(player, 0, (const char*[]){"seek", step, "relative", NULL}) >= 0;
		}
		if (movie) {
			if (PAD_justPressed(BTN_L1)) seek_requested |= seekChapter(-1);
			else if (PAD_justPressed(BTN_R1)) seek_requested |= seekChapter(1);
		}
		else {
			if (PAD_justPressed(BTN_R1))
				seek_requested |= mpv_command_async(player, 0, (const char*[]){"playlist-next", "weak", NULL}) >= 0;
			if (PAD_justPressed(BTN_L1))
				seek_requested |= mpv_command_async(player, 0, (const char*[]){"playlist-prev", "weak", NULL}) >= 0;
		}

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
				else if (event->reply_userdata == BUFFERING || event->reply_userdata == SEEKING) {
					int* state = event->reply_userdata == BUFFERING ? &buffering : &seeking;
					*state = prop->format == MPV_FORMAT_FLAG && *(int*)prop->data;
				}
				else if (event->reply_userdata == AUDIO_OUTPUT)
					audio_output = prop->format == MPV_FORMAT_STRING;
				else if (event->reply_userdata == RESUME_POSITION && resume_at && prop->format == MPV_FORMAT_DOUBLE) {
					double position = *(double*)prop->data;
					if (resume_position < 0) resume_position = position;
					else if ((recovering == RESUME_WATCH || recovering == RESUME_VERIFY) &&
						position - resume_position >= 0.100) {
						if (recovering)
							fprintf(stderr, "Media Player: playback restarted at %.3fs\n", position);
						mpv_unobserve_property(player, RESUME_POSITION);
						resume_at = 0;
						recovering = 0;
					}
				}
			}
			else if (event->event_id == MPV_EVENT_SET_PROPERTY_REPLY && pause_pending &&
				event->reply_userdata == pause_pending) {
				pause_pending = 0;
				if (discard_pause_reply) {
					discard_pause_reply = 0;
					continue;
				}
				if (event->error < 0)
					fprintf(stderr, "Media Player: pause change: %s\n", mpv_error_string(event->error));
				else {
					paused = event->reply_userdata == PAUSE_MEDIA;
					dirty = 1;
					if (!paused && loaded && !resume_at &&
						mpv_observe_property(player, RESUME_POSITION, "time-pos", MPV_FORMAT_DOUBLE) >= 0) {
						resume_at = SDL_GetTicks() | 1;
						resume_position = -1;
						recovering = 0;
					}
				}
			}
			else if (event->event_id == MPV_EVENT_COMMAND_REPLY && event->reply_userdata == RECOVER_RESUME) {
				if (event->error < 0)
					fprintf(stderr, "Media Player: resume recovery: %s\n", mpv_error_string(event->error));
				if (recovering == RESUME_REOPEN && !seek_requested && !pause_pending) {
					// Refresh the decoder queues after closing the stalled PCM.
					int result = mpv_set_property_async(player, 0, "time-pos", MPV_FORMAT_DOUBLE, &resume_position);
					if (result < 0)
						fprintf(stderr, "Media Player: resume seek: %s\n", mpv_error_string(result));
					recovering = RESUME_SEEK;
				}
			}
			else if (event->event_id == MPV_EVENT_PLAYBACK_RESTART && recovering == RESUME_SEEK) {
				recovering = RESUME_VERIFY;
			}
			else if (event->event_id == MPV_EVENT_SEEK && !recovering) seek_requested = 1;
			else if (event->event_id == MPV_EVENT_LOG_MESSAGE) {
				mpv_event_log_message* msg = event->data;
				fprintf(stderr, "libmpv [%s]: %s", msg->prefix, msg->text);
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
				seek_requested = 1;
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
				(event->event_id == MPV_EVENT_COMMAND_REPLY && event->reply_userdata == LOAD_MOVIE && event->error < 0)) {
				error = "Could not load media";
				finished = 1;
			}
		}
		if (finished) break;

		if (paused) PWR_enableAutosleep();
		else PWR_disableAutosleep();
		PWR_update(&dirty, &setting, beforeSleep, afterSleep);
		if (show_clock) {
			time_t minute = time(NULL) / 60;
			if (minute != clock_minute) {
				clock_minute = minute;
				dirty = 1;
			}
		}
		if (slept) {
			paused = 1;
			// A pause queued by beforeSleep supersedes an outstanding resume.
			discard_pause_reply = pause_pending != 0;
			slept = 0;
		}
		int check_resume = resume_at && SDL_TICKS_PASSED(SDL_GetTicks(), resume_at + RESUME_STALL_MS);
		int cancel_resume = paused || pause_pending || seek_requested || (!recovering && (buffering || seeking));
		if (resume_at && check_resume && !cancel_resume && !recovering && resume_position >= 0) {
			// Reopen the PCM and let libmpv resynchronize at the current position.
			const char* action = audio_output ? "reopening audio" : "resyncing playback";
			const char** command = audio_output ? (const char*[]){"ao-reload", NULL}
				: (const char*[]){"seek", "0", "relative+exact", NULL};
			int result = mpv_command_async(player, RECOVER_RESUME, command);
			fprintf(stderr, "Media Player: resume stalled at %.3fs: %s\n", resume_position,
				result < 0 ? mpv_error_string(result) : action);
			if (result >= 0) recovering = audio_output ? RESUME_REOPEN : RESUME_SEEK;
			if (recovering) resume_at = SDL_GetTicks() | 1;
		}
		else if (resume_at && (check_resume || cancel_resume)) {
			if (recovering && check_resume && !cancel_resume)
				fprintf(stderr, "Media Player: playback still stalled after recovery\n");
			mpv_unobserve_property(player, RESUME_POSITION);
			resume_at = 0;
			recovering = 0;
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
				if (movie) GFX_blitMessage(font.large, "Pause", screen, NULL);
				else drawMusic(screen, cover, title, artist, album, elapsed, duration,
					track, count, favorite, menu_hints, setting);
				if (menu_hints) {
					GFX_blitButtonGroup((char*[]){"M", "EXIT", "START", paused ? "PLAY" : "PAUSE", NULL},
						0, screen, 1);
					if (paused && !lists_locked)
						GFX_blitButtonGroup((char*[]){"Y", "LISTS", NULL}, 0, screen, 0);
				}
			}
			if (movie && setting) GFX_blitHardwareGroup(screen, setting);
			GFX_flip(screen);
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

int main(int argc, char** argv) {
	if (argc != 2) return EXIT_FAILURE;
	SDL_Surface* screen = GFX_init(MODE_MAIN);
	PAD_init();
	PWR_init();
	InitSettings();

	char* path = argv[1];
	char moved[MAX_PATH];
	const char* legacy = resolveLegacyMusicTrack(path, moved);
	if (isMusicAlbumPath(path)) {
		char** tracks;
		int count = albumTracks(path, &tracks);
		if (count) play(screen, tracks, count, 0, path);
		else showMessage(screen, "No MP3, FLAC or M4A tracks");
		freeContents(tracks, count);
	}
	else if (legacy) {
		char* track[] = {legacy == moved ? moved : path};
		play(screen, track, 1, 0, path);
	}
	else {
		char tag[MAX_PATH];
		getEmuName(path, tag);
		const char* ext = strrchr(path, '.');
		if (strncmp(path, ROMS_PATH "/", sizeof(ROMS_PATH)) || strcmp(tag, "MEDIA") ||
			!ext || strcasecmp(ext, ".mp4") || !regularFile(path)) {
			showMessage(screen, "Choose an album or MP4 in MinUI");
		}
		else play(screen, argv + 1, 1, 1, path);
	}

	QuitSettings();
	PWR_quit();
	PAD_quit();
	GFX_quit();
	return EXIT_SUCCESS;
}

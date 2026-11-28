// PICO-8 uses a private software SDL window on BaseOS. Present that window
// through the same H700 framebuffer and rotation as the rest of MinUI.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include "defines.h"
#include "api.h"
#include "utils.h"
#include <msettings.h>

static SDL_Surface* screen;
static SDL_Surface* render_pixels;
static SDL_Window* pico_window;
static int menu_exit;

static const struct { int button; SDL_Scancode key; } keys[] = {
	{BTN_UP, SDL_SCANCODE_UP}, {BTN_DOWN, SDL_SCANCODE_DOWN},
	{BTN_LEFT, SDL_SCANCODE_LEFT}, {BTN_RIGHT, SDL_SCANCODE_RIGHT},
	{BTN_A, SDL_SCANCODE_Z}, {BTN_B, SDL_SCANCODE_X},
	{BTN_START, SDL_SCANCODE_RETURN},
};

static void shutdownBridge(void) {
	if (render_pixels) SDL_FreeSurface(render_pixels);
	PAD_quit();
	QuitSettings();
	GFX_quit();
}

SDL_Window* SDL_CreateWindow(const char* title, int x, int y, int w, int h, Uint32 flags) {
	SDL_Window* (*create)(const char*, int, int, int, int, Uint32) = dlsym(RTLD_NEXT, "SDL_CreateWindow");
	if (!screen) {
		InitSettings();
		screen = GFX_init(MODE_MAIN);
		PLAT_setFullFramePresent();
		PAD_init();
		atexit(shutdownBridge);
	}
	pico_window = create(title, x, y, w, h, flags & ~(SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP));
	return pico_window;
}

SDL_Window* SDL_GetKeyboardFocus(void) {
	// The dummy driver has no window manager. This is the foreground application.
	return pico_window;
}

SDL_Renderer* SDL_CreateRenderer(SDL_Window* window, int index, Uint32 flags) {
	SDL_Renderer* (*create)(SDL_Window*, int, Uint32) = dlsym(RTLD_NEXT, "SDL_CreateRenderer");
	return create(window, -1, SDL_RENDERER_SOFTWARE);
}

static void present(SDL_Surface* source) {
	if (!screen || !source || !source->w || !source->h) return;
	SDL_Rect dst = {0, 0, screen->w, screen->h};
	if (source->w * dst.h > source->h * dst.w) dst.h = dst.w * source->h / source->w;
	else dst.w = dst.h * source->w / source->h;
	dst.x = (screen->w - dst.w) / 2;
	dst.y = (screen->h - dst.h) / 2;
	GFX_clear(screen);
	if (SDL_BlitScaled(source, NULL, screen, &dst) == 0) GFX_flip(screen);
}

int SDL_UpdateWindowSurface(SDL_Window* window) {
	static int (*update)(SDL_Window*);
	if (!update) update = dlsym(RTLD_NEXT, "SDL_UpdateWindowSurface");
	present(SDL_GetWindowSurface(window));
	return update(window);
}

void SDL_RenderPresent(SDL_Renderer* renderer) {
	static void (*draw)(SDL_Renderer*);
	if (!draw) draw = dlsym(RTLD_NEXT, "SDL_RenderPresent");
	int w, h;
	if (SDL_GetRendererOutputSize(renderer, &w, &h) == 0) {
		if (!render_pixels || render_pixels->w != w || render_pixels->h != h) {
			SDL_FreeSurface(render_pixels);
			render_pixels = SDL_CreateRGBSurfaceWithFormat(0, w, h, 16, SDL_PIXELFORMAT_RGB565);
		}
		if (render_pixels && SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGB565,
			render_pixels->pixels, render_pixels->pitch) == 0) present(render_pixels);
	}
	draw(renderer);
}

int SDL_PollEvent(SDL_Event* event) {
	static int (*poll)(SDL_Event*);
	if (!poll) poll = dlsym(RTLD_NEXT, "SDL_PollEvent");
	int pending = poll(event);
	if (pending || !screen) return pending;

	PAD_poll();
	if (!menu_exit && PAD_tappedMenu(SDL_GetTicks())) menu_exit = 1;
	if (menu_exit == 1 && event) {
		*event = (SDL_Event){.type = SDL_QUIT};
		menu_exit = 2;
		return 1;
	}
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		int down = PAD_justPressed(keys[i].button);
		int up = PAD_justReleased(keys[i].button);
		if (!down && !up) continue;
		SDL_Event key = {.type = down ? SDL_KEYDOWN : SDL_KEYUP};
		key.key.windowID = SDL_GetWindowID(pico_window);
		key.key.state = down ? SDL_PRESSED : SDL_RELEASED;
		key.key.keysym.scancode = keys[i].key;
		key.key.keysym.sym = SDL_GetKeyFromScancode(keys[i].key);
		SDL_PushEvent(&key);
	}
	return poll(event);
}

const Uint8* SDL_GetKeyboardState(int* count) {
	static const Uint8* (*get_keys)(int*);
	static Uint8 keyboard[SDL_NUM_SCANCODES];
	if (!get_keys) get_keys = dlsym(RTLD_NEXT, "SDL_GetKeyboardState");
	int available = 0;
	const Uint8* original = get_keys(&available);
	if (count) *count = SDL_NUM_SCANCODES;
	memset(keyboard, 0, sizeof(keyboard));
	if (original && available > 0) memcpy(keyboard, original, MIN(available, SDL_NUM_SCANCODES));
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		keyboard[keys[i].key] |= !!PAD_isPressed(keys[i].button);
	return keyboard;
}

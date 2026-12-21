/* FGX: the SDL 2 calls OpenTyrian makes, for the first (headless) FGX build.
 *
 * Surfaces are real: 8-bit, malloc'd (a 320x200 one is 64000 bytes, which
 * malloc gives a bank of its own).  There is no audio or joystick device, and
 * no events: the game runs its demos.  Time is the trace build's virtual
 * clock (src/trace.c), so frame waits complete at once and the demo plays as
 * it does on the desktop, while fgx_trace.c times each frame on the IIgs's
 * own clock. */
#include "fgx_card.h"
#include "SDL.h"

/* ---- core ---- */

/* The game holds every sprite table and sheet as small malloc blocks, about
 * 450 KB of them on the desktop's own load path (sprite.c), and libc keeps a
 * process to two 64 KB heap arenas unless it sets a data-size budget
 * (libc_c/malloc.c, _marenas).  So set one.  1.5 MB is the 450 KB with the
 * level loads' churn on top and room to spare; the machine has 8 MB.  The game
 * never forks, so the banks this costs fork nothing. */
#include <sys/resource.h>

#define FGX_DATA_BUDGET 0x180000L

int SDL_Init(Uint32 flags)
{
	struct rlimit rl;

	(void)flags;
	if (getrlimit(RLIMIT_DATA, &rl) == 0 &&
	    (rl.rlim_cur == RLIM_INFINITY || rl.rlim_cur < FGX_DATA_BUDGET))
	{
		rl.rlim_cur = FGX_DATA_BUDGET;
		if (rl.rlim_max != RLIM_INFINITY && rl.rlim_max < FGX_DATA_BUDGET)
			rl.rlim_cur = rl.rlim_max;
		setrlimit(RLIMIT_DATA, &rl);
	}
	return 0;
}

int SDL_InitSubSystem(Uint32 flags)
{
	if (flags & SDL_INIT_AUDIO)
		return -1;          /* the game then runs with audio_disabled */
	return 0;
}

void SDL_QuitSubSystem(Uint32 flags) { (void)flags; }
void SDL_Quit(void) { }
/* FGX libc has no atexit.  opentyr.c registers only SDL_Quit, which is the
 * no-op above, so accepting the registration and never calling it loses
 * nothing. */
int atexit(void (*fn)(void)) { (void)fn; return 0; }
const char *SDL_GetError(void) { return "not on FGX"; }
int SDL_SetHint(const char *name, const char *value) { (void)name; (void)value; return 0; }

static unsigned long vclock;      /* virtual ms */
static unsigned getticks_calls;

Uint32 SDL_GetTicks(void)
{
	if (++getticks_calls % 256 == 0)  /* let pure polling loops make progress */
		++vclock;
	return (Uint32)vclock;
}

void SDL_Delay(Uint32 ms)
{
	vclock += ms ? ms : 1;
}

char *SDL_GetBasePath(void) { return NULL; }
void SDL_free(void *p) { free(p); }

size_t SDL_strlcpy(char *dst, const char *src, size_t maxlen)
{
	size_t n = strlen(src);
	if (maxlen != 0) {
		size_t c = n < maxlen - 1 ? n : maxlen - 1;
		memcpy(dst, src, c);
		dst[c] = '\0';
	}
	return n;
}

int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, SDL_Window *window)
{
	(void)flags; (void)window;
	fprintf(stderr, "%s: %s\n", title, message);
	return 0;
}

/* ---- logging ---- */

static void vlog(const char *fmt, va_list ap)
{
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
}

void SDL_Log(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt); vlog(fmt, ap); va_end(ap);
}

void SDL_LogDebug(int category, const char *fmt, ...)
{
	(void)category; (void)fmt;
}

void SDL_LogWarn(int category, const char *fmt, ...)
{
	va_list ap;
	(void)category;
	va_start(ap, fmt); vlog(fmt, ap); va_end(ap);
}

void SDL_LogError(int category, const char *fmt, ...)
{
	va_list ap;
	(void)category;
	va_start(ap, fmt); vlog(fmt, ap); va_end(ap);
}

void SDL_LogSetPriority(int category, int priority) { (void)category; (void)priority; }

void SDL_LogGetOutputFunction(SDL_LogOutputFunction *callback, void **userdata)
{
	*callback = NULL;
	*userdata = NULL;
}

/* ---- surfaces ---- */

static SDL_PixelFormat format8 = { 0, 8, 1 };

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	SDL_Surface *s;
	unsigned long n = (unsigned long)width * height;

	(void)flags; (void)Rmask; (void)Gmask; (void)Bmask; (void)Amask;
	if (depth != 8)
		return NULL;
	s = malloc(sizeof *s);
	if (s == NULL)
		return NULL;
	s->pixels = malloc(n);
	if (s->pixels == NULL) {
		free(s);
		return NULL;
	}
	memset(s->pixels, 0, n);
	s->flags = 0;
	s->format = &format8;
	s->w = width;
	s->h = height;
	s->pitch = width;
	return s;
}

void SDL_FreeSurface(SDL_Surface *s)
{
	if (s != NULL) {
		free(s->pixels);
		free(s);
	}
}

/* Clip r to s; 0 when nothing is left. */
static int clip(const SDL_Surface *s, SDL_Rect *r)
{
	if (r->x < 0) { r->w += r->x; r->x = 0; }
	if (r->y < 0) { r->h += r->y; r->y = 0; }
	if (r->x + r->w > s->w) r->w = s->w - r->x;
	if (r->y + r->h > s->h) r->h = s->h - r->y;
	return r->w > 0 && r->h > 0;
}

int SDL_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color)
{
	SDL_Rect r;
	Uint8 *p;
	int y;

#ifdef TYR_CARD
	if (fgx_card_fill(dst, rect, (int)color))
		return 0;
#endif
	if (rect == NULL) {
		memset(dst->pixels, (int)color, (unsigned long)dst->pitch * dst->h);
		return 0;
	}
	r = *rect;
	if (!clip(dst, &r))
		return 0;
	p = (Uint8 *)dst->pixels + r.y * dst->pitch + r.x;
	for (y = 0; y < r.h; y++, p += dst->pitch)
		memset(p, (int)color, r.w);
	return 0;
}

int SDL_BlitSurface(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
	SDL_Rect s, d;
	const Uint8 *sp;
	Uint8 *dp;
	int y;

	if (srcrect != NULL) s = *srcrect;
	else { s.x = 0; s.y = 0; s.w = src->w; s.h = src->h; }
	d.x = dstrect != NULL ? dstrect->x : 0;
	d.y = dstrect != NULL ? dstrect->y : 0;
	if (!clip(src, &s))
		return 0;
	d.w = s.w; d.h = s.h;
	if (d.x < 0) { s.x -= d.x; d.w += d.x; d.x = 0; }
	if (d.y < 0) { s.y -= d.y; d.h += d.y; d.y = 0; }
	if (!clip(dst, &d))
		return 0;
	sp = (const Uint8 *)src->pixels + s.y * src->pitch + s.x;
	dp = (Uint8 *)dst->pixels + d.y * dst->pitch + d.x;
	for (y = 0; y < d.h; y++, sp += src->pitch, dp += dst->pitch)
		memcpy(dp, sp, d.w);
	if (dstrect != NULL)
		*dstrect = d;
	return 0;
}

SDL_PixelFormat *SDL_AllocFormat(Uint32 pixel_format) { (void)pixel_format; return &format8; }
void SDL_FreeFormat(SDL_PixelFormat *format) { (void)format; }

Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b)
{
	(void)format;
	return ((Uint32)r << 16) | ((Uint32)g << 8) | b;
}

const char *SDL_GetPixelFormatName(Uint32 format) { (void)format; return "INDEX8"; }

/* ---- window: nothing to do ---- */

SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags)
{
	(void)title; (void)x; (void)y; (void)w; (void)h; (void)flags;
	return NULL;
}
void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
void SDL_ShowWindow(SDL_Window *w) { (void)w; }
void SDL_GetWindowSize(SDL_Window *w, int *wp, int *hp) { (void)w; *wp = 320; *hp = 200; }
void SDL_SetWindowSize(SDL_Window *w, int ww, int hh) { (void)w; (void)ww; (void)hh; }
void SDL_SetWindowPosition(SDL_Window *w, int x, int y) { (void)w; (void)x; (void)y; }
int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 flags) { (void)w; (void)flags; return 0; }
int SDL_GetWindowDisplayIndex(SDL_Window *w) { (void)w; return 0; }
int SDL_GetNumVideoDisplays(void) { return 1; }
int SDL_GetDisplayBounds(int display, SDL_Rect *rect)
{
	(void)display;
	rect->x = 0; rect->y = 0; rect->w = 320; rect->h = 200;
	return 0;
}
int SDL_ShowCursor(int toggle) { (void)toggle; return 0; }
int SDL_SetRelativeMouseMode(SDL_bool enabled) { (void)enabled; return 0; }

/* ---- events: none ---- */

int SDL_PollEvent(SDL_Event *e) { (void)e; return 0; }
int SDL_PushEvent(SDL_Event *e) { (void)e; return 0; }
void SDL_StartTextInput(void) { }
void SDL_StopTextInput(void) { }
SDL_Scancode SDL_GetScancodeFromName(const char *name) { (void)name; return SDL_SCANCODE_UNKNOWN; }
const char *SDL_GetScancodeName(SDL_Scancode sc) { (void)sc; return ""; }

/* ---- joystick: none ---- */

int SDL_NumJoysticks(void) { return 0; }
SDL_Joystick *SDL_JoystickOpen(int index) { (void)index; return NULL; }
void SDL_JoystickClose(SDL_Joystick *j) { (void)j; }
const char *SDL_JoystickName(SDL_Joystick *j) { (void)j; return ""; }
int SDL_JoystickNumAxes(SDL_Joystick *j) { (void)j; return 0; }
int SDL_JoystickNumButtons(SDL_Joystick *j) { (void)j; return 0; }
int SDL_JoystickNumHats(SDL_Joystick *j) { (void)j; return 0; }
Sint16 SDL_JoystickGetAxis(SDL_Joystick *j, int axis) { (void)j; (void)axis; return 0; }
Uint8 SDL_JoystickGetButton(SDL_Joystick *j, int button) { (void)j; (void)button; return 0; }
Uint8 SDL_JoystickGetHat(SDL_Joystick *j, int hat) { (void)j; (void)hat; return 0; }
void SDL_JoystickUpdate(void) { }
int SDL_JoystickEventState(int state) { (void)state; return 0; }

/* ---- audio: none (the Ensoniq DOC path replaces it) ---- */

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int allowed_changes)
{
	(void)device; (void)iscapture; (void)desired; (void)obtained; (void)allowed_changes;
	return 0;
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) { (void)dev; }
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) { (void)dev; (void)pause_on; }
void SDL_LockAudioDevice(SDL_AudioDeviceID dev) { (void)dev; }
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev) { (void)dev; }
int SDL_BuildAudioCVT(SDL_AudioCVT *cvt, SDL_AudioFormat src_format, Uint8 src_channels, int src_rate, SDL_AudioFormat dst_format, Uint8 dst_channels, int dst_rate)
{
	(void)cvt; (void)src_format; (void)src_channels; (void)src_rate;
	(void)dst_format; (void)dst_channels; (void)dst_rate;
	return -1;
}
int SDL_ConvertAudio(SDL_AudioCVT *cvt) { (void)cvt; return -1; }

/* ---- OPL emulation (opl.c) is not built: music on FGX is the DOC's ---- */

void adlib_init(unsigned long samplerate) { (void)samplerate; }
void adlib_write(unsigned long idx, unsigned char val) { (void)idx; (void)val; }
void adlib_getsample(short *sndptr, long numsamples) { (void)sndptr; (void)numsamples; }

/* ---- the Destruct minigame (destruct.c) is not built ---- */

void JE_destructGame(void) { }

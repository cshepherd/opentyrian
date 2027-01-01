/* FGX: the SDL 2 calls OpenTyrian makes, for the first (headless) FGX build.
 *
 * Surfaces are real: 8-bit, malloc'd (a 320x200 one is 64000 bytes, which
 * malloc gives a bank of its own).  There is no audio device.  Events are the
 * console's keys and what the pads push (fgx_joystick.c).
 *
 * Time is the IIgs's own, but with TYR_DEMO, a measurement, or TYR_KEYS, a
 * script (fgx_trace.c), it is the trace
 * build's virtual clock (src/trace.c): frame waits complete at once and the
 * demo plays as it does on the desktop, as fast as it can, while fgx_trace.c
 * times each frame. */
#include "fgx_card.h"
#include "SDL.h"
#include "trace.h"

#include <signal.h>
#include <sgtty.h>
#include <stdbool.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

void fgx_card_close(void);
bool trace_virtual(void);
long fgx_lclock(void);             /* fgx_trace.c: screen lines, 262 a frame */
bool fgx_tick_on(void);            /* fgx_loudness.c: the sound's tick counts, */
unsigned long fgx_ms(void);        /* milliseconds too */
bool fgx_keys_open(void);          /* and it asks the keyboard, in a level */
void fgx_keys_close(void);
int fgx_keys_lost(void);
int fgx_keys_next(void);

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

/* ms since the first call, of the lines the IIgs's screen has gone through:
 * 262 lines are 1/60 s. */
static Uint32 real_ms(void)
{
	static long start;
	long l = fgx_lclock();

	if (start == 0)
		start = l;
	l -= start;
	return (Uint32)(l / 262 * 50 / 3 + l % 262 * 25 / 393);
}

Uint32 SDL_GetTicks(void)
{
	if (!trace_virtual())
		return fgx_tick_on() ? fgx_ms() : real_ms();
	if (++getticks_calls % 256 == 0)  /* let pure polling loops make progress */
		++vclock;
	return (Uint32)vclock;
}

void SDL_Delay(Uint32 ms)
{
	if (!trace_virtual())
	{
		const Uint32 from = SDL_GetTicks();

		while (SDL_GetTicks() - from < ms)
			;
		return;
	}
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
#ifdef TYR_CARD
	if (dst->pitch == 320)
	{
		fgx_page_fill(p, r.w, r.h, (int)color);
		return 0;
	}
#endif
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

/* ---- events ---- */

/* The console gives characters, not keys going down and up: each is a key
 * that goes down, and up again HOLD ms after the last one like it, for what
 * looks at keysactive.  An arrow is ESC [ A to D, all there at once; an ESC
 * with nothing after it is the key.  That will do for a menu, but not to fly
 * and fire: in a level it is the keyboard's own codes (fgx_loudness.c). */
#define QUEUE 32                   /* a power of 2 */
#define HOLD 120
static struct input
{
	struct { int type, key; char ch; } q[QUEUE];
	unsigned head, n;
	struct sgttyb saved;
	bool tty, text, drained, script;
	bool console, level, lost;       /* is it the IIgs's own keyboard?  a level has it; not any more */
	int held;                        /* the key that is down */
	Uint32 until;
} *in;

static void put(int type, int key, char ch)
{
	unsigned i;

	if (in == NULL || in->n == QUEUE)
		return;
	i = (in->head + in->n++) & (QUEUE - 1);
	in->q[i].type = type;
	in->q[i].key = key;
	in->q[i].ch = ch;
}

static int key_char(void)
{
	struct timeval none;
	fd_set fds;
	char c;

	none.tv_sec = 0;
	none.tv_usec = 0;
	FD_ZERO(&fds);
	FD_SET(0, &fds);
	if (select(1, &fds, NULL, NULL, &none) <= 0 || read(0, &c, 1) != 1)
		return -1;
	return c & 0x7F;
}

static int scancode(int c)
{
	static const char other[] = "-=[]\\\0;'`,./";      /* from 45 */
	const char *p;

	if (c >= 'A' && c <= 'Z')
		c += 'a' - 'A';
	if (c >= 'a' && c <= 'z')
		return SDL_SCANCODE_A + (c - 'a');
	if (c >= '1' && c <= '9')
		return 30 + (c - '1');
	switch (c)
	{
	case '0':  return 39;
	case 13:
	case 10:   return SDL_SCANCODE_RETURN;
	case 8:
	case 127:  return SDL_SCANCODE_BACKSPACE;
	case 9:    return SDL_SCANCODE_TAB;
	case ' ':  return SDL_SCANCODE_SPACE;
	}
	for (p = other; p < other + sizeof(other) - 1; p++)
		if (*p == c && c != 0)
			return SDL_SCANCODE_MINUS + (int)(p - other);
	return SDL_SCANCODE_UNKNOWN;
}

static void release(void)
{
	if (in->held != 0)
		put(SDL_KEYUP, in->held, 0);
	in->held = 0;
}

#ifdef TYR_CARD
extern bool keysactive[];          /* keyboard.c */
extern int fgxd_w0;

/* The key of a code of the keyboard: what the console would have for it, and those
 * that it has not. */
static int code_key(int c)
{
	static const char chars[] =
		"asdfhgzxcv\0bqwer" "yt123465=97-80]o" "u[ip\rlj'k;\\,/nm." "\t `\177\0"
		"\0\0\0\0\0\0\0\0\0\0\0" "\0.\0\0\0\0\0\0\0\0\0/\r\0-\0" "\0=" "01234567\0" "89";

	switch (c)
	{
	case 0x35: return SDL_SCANCODE_ESCAPE;
	case 0x36:
	case 0x7D: return SDL_SCANCODE_LCTRL;
	case 0x38:
	case 0x7B: return SDL_SCANCODE_LSHIFT;
	case 0x3A:
	case 0x7C: return SDL_SCANCODE_LALT;
	case 0x3B: return SDL_SCANCODE_LEFT;
	case 0x3C: return SDL_SCANCODE_RIGHT;
	case 0x3D: return SDL_SCANCODE_DOWN;
	case 0x3E: return SDL_SCANCODE_UP;
	}
	return c < (int)sizeof(chars) ? scancode(chars[c]) : SDL_SCANCODE_UNKNOWN;
}

/* Whose the keys are now: a level's, not where a whole picture is up, as the
 * menu's, nor where text is typed. */
static bool level_keys(void)
{
	const bool want = fgxc_level && !fgxp_tracking && in->console && !in->text;

	if (want && !in->level && !in->lost)
	{
		if (!fgx_keys_open())
			return false;
		/* what is down stays so until it comes up: $C025's bit 3 is a key
		 * that repeats, 1 Control and 6 Option */
		__asm("SEP #$20", "LDAL $E0C025", "STA fgxd_w0", "REP #$20");
		if (!(fgxd_w0 & 0x08))
			release();
		in->held = 0;
		if (fgxd_w0 & 0x02)
			put(SDL_KEYDOWN, SDL_SCANCODE_LCTRL, 0);
		if (fgxd_w0 & 0x40)
			put(SDL_KEYDOWN, SDL_SCANCODE_LALT, 0);
		in->level = true;
	}
	else if (in->level && (!want || fgx_keys_lost()))
	{
		in->lost = fgx_keys_lost() == 0x7F;
		fgx_keys_close();
		while (key_char() >= 0)          /* from before */
			;
		memset(keysactive, 0, SDL_NUM_SCANCODES * sizeof(keysactive[0]));
		in->level = false;
	}
	if (!want)
		in->lost = false;
	return in->level;
}

static void read_codes(void)
{
	int c, key;

	while (in->n < QUEUE - 4 && (c = fgx_keys_next()) >= 0)
	{
		key = code_key(c & 0x7F);
		if (key != 0)
			put(c & 0x80 ? SDL_KEYUP : SDL_KEYDOWN, key,
			    key >= SDL_SCANCODE_A && key < SDL_SCANCODE_A + 26 ? 'a' + (key - SDL_SCANCODE_A) : 0);
	}
}
#endif

/* Whether to ask for characters.  Asking is a select(), 2.3 ms of a tick's 28.7 on
 * a 10 MHz TransWarp with what it puts out of the cache.  They wait to be read, so
 * in a level without the keyboard's codes (no sound, or a terminal) it is done every
 * other tick. */
static bool keys_due(void)
{
#ifdef TYR_CARD
	static bool due;

	if (fgxc_level && !fgxp_tracking && !(due = !due))
		return false;
#endif
	return true;
}

static void read_keys(void)
{
	static const int arrow[4] = { SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT };
	int c, key;

	while (in->tty && in->n < QUEUE - 4 && (c = key_char()) >= 0)
	{
		if (c == 27)
		{
			key = SDL_SCANCODE_ESCAPE;
			c = key_char();
			if (c == '[' || c == 'O')
			{
				c = key_char();
				if (c < 'A' || c > 'D')
					continue;
				key = arrow[c - 'A'];
			}
			c = 0;
		}
		else
			key = scancode(c);
		if (key != in->held)
			release();
		put(SDL_KEYDOWN, key, (char)c);
		if (in->text && c >= ' ' && c < 127)
			put(SDL_TEXTINPUT, 0, (char)c);
		in->held = key;
		in->until = SDL_GetTicks() + HOLD;
	}
}

int SDL_PushEvent(SDL_Event *e)
{
	put((int)e->type, e->key.keysym.scancode, 0);
	return 1;
}

int SDL_PollEvent(SDL_Event *e)
{
	unsigned i;
	int type;
	char c;

	if (in == NULL)
		return 0;
	if (in->n == 0)
	{
		/* the keys are looked at once a round, not once an event */
		if (in->drained)
		{
			in->drained = false;
			return 0;
		}
		if (in->script)
		{
			in->held = trace_key();
			if (in->held != 0)
				put(SDL_KEYDOWN, in->held, in->held >= SDL_SCANCODE_A && in->held < SDL_SCANCODE_A + 26 ? 'a' + (in->held - SDL_SCANCODE_A) : 0);
			release();
		}
		else if (trace_pilot())
		{
			bool down;
			int key;

			while (in->n < QUEUE - 4 && (key = trace_pilot_key(&down)) != 0)
				put(down ? SDL_KEYDOWN : SDL_KEYUP, key, 0);
		}
#ifdef TYR_CARD
		else if (level_keys())
			read_codes();
#endif
		else
		{
			if (in->held != 0 && (Sint32)(SDL_GetTicks() - in->until) >= 0)
				release();
			if (keys_due())
				read_keys();
		}
		in->drained = true;
		if (in->n == 0)
		{
			in->drained = false;
			return 0;
		}
	}
	i = in->head;
	in->head = (i + 1) & (QUEUE - 1);
	in->n--;
	type = in->q[i].type;
	c = in->q[i].ch;
	memset(e, 0, sizeof(*e));
	e->type = type;
	if (type == SDL_TEXTINPUT)
		e->text.text[0] = c;
	else
	{
		e->key.type = type;
		e->key.state = type == SDL_KEYDOWN;
		e->key.keysym.scancode = in->q[i].key;
		e->key.keysym.sym = c >= 'A' && c <= 'Z' ? c + 32 : c;
	}
	return 1;
}

/* How far a data cube's text goes (game_menu.c), called for each picture: by is the
 * game's own step, 0 for none, and into how far the line at the top has gone.  A line
 * goes by in 12 steps, one a picture, and all of them together stop on a line.  A
 * picture of it takes this machine seven times as long as a step and more, so it is as
 * many steps as there was time for, and the rest of the line if little is left. */
int fgx_cube_step(int by, int into)
{
	static Uint32 last;
	const Uint32 now = SDL_GetTicks(), ms = now - last;
	const int left = by < 0 && into != 0 ? into : 12 - into;
	int n = ms > 999 ? 12 : (int)ms / 29;

	last = now;
	if (n < 1)
		n = 1;
	if (by == 2 || by == -2)
		n *= 2;
	if (n > left || left - n < 3)
		n = left;
	return by < 0 ? -n : by == 0 ? 0 : n;
}

void SDL_StartTextInput(void) { if (in != NULL) in->text = true; }
void SDL_StopTextInput(void) { if (in != NULL) in->text = false; }

/* The screen and the terminal as they were; also from fgx_video.c's end. */
void fgx_tty_restore(void)
{
	fgx_keys_close();
	if (in != NULL && in->tty)
		ioctl(0, TIOCSETN, &in->saved);
	if (in != NULL)
		in->tty = false;
}

static void stopped(int sig)
{
	(void)sig;
#ifdef TYR_CARD
	fgx_card_close();
#endif
	fgx_tty_restore();
	_exit(1);
}

/* From here on keys come as they are typed.  Not for a measurement: its
 * profiler holds an interrupt vector and must not be stopped half way. */
char *ttyname(int fd);

void fgx_tty_open(void)
{
	struct sgttyb t;
	const char *name;

	in = calloc(1, sizeof(*in));
	if (in != NULL)
		in->script = getenv("TYR_KEYS") != NULL;
	if (in == NULL || trace_virtual() || ioctl(0, TIOCGETP, &in->saved) < 0)
		return;
	t = in->saved;
	t.sg_flags &= ~(ECHO | RAW);
	t.sg_flags |= CBREAK;
	ioctl(0, TIOCSETN, &t);
	in->tty = true;
	name = getenv("TYR_TTY") != NULL ? NULL : ttyname(0);     /* TYR_TTY=1: the console's keys */
	in->console = name != NULL && (strcmp(name, "/dev/console") == 0 || strncmp(name, "/dev/ttyv", 9) == 0);
	signal(SIGTSTP, SIG_IGN);
	signal(SIGINT, stopped);
	signal(SIGTERM, stopped);
	signal(SIGHUP, stopped);
	signal(SIGQUIT, stopped);
}

/* ---- the keys' names: SDL's own, for the settings file and the menu ---- */

static const char key_names[] =         /* from 4, A; and from 224, Left Ctrl */
	"A\nB\nC\nD\nE\nF\nG\nH\nI\nJ\nK\nL\nM\nN\nO\nP\nQ\nR\nS\nT\nU\nV\nW\nX\nY\nZ\n"
	"1\n2\n3\n4\n5\n6\n7\n8\n9\n0\nReturn\nEscape\nBackspace\nTab\nSpace\n"
	"-\n=\n[\n]\n\\\n#\n;\n'\n`\n,\n.\n/\nCapsLock\n"
	"F1\nF2\nF3\nF4\nF5\nF6\nF7\nF8\nF9\nF10\nF11\nF12\n"
	"PrintScreen\nScrollLock\nPause\nInsert\nHome\nPageUp\nDelete\nEnd\nPageDown\n"
	"Right\nLeft\nDown\nUp\n";
static const char mod_names[] =
	"Left Ctrl\nLeft Shift\nLeft Alt\nLeft GUI\nRight Ctrl\nRight Shift\nRight Alt\nRight GUI\n";
static char key_name[16];

/* The name at *p, copied to key_name; *p moves past it.  False at the end. */
static bool next_name(const char **p)
{
	const char *s = *p;
	int n = 0;

	if (*s == '\0')
		return false;
	while (*s != '\n')
		key_name[n++] = *s++;
	key_name[n] = '\0';
	*p = s + 1;
	return true;
}

SDL_Scancode SDL_GetScancodeFromName(const char *name)
{
	const char *p = key_names;
	int sc;

	for (sc = 4; next_name(&p); ++sc)
		if (strcmp(key_name, name) == 0)
			return sc;
	p = mod_names;
	for (sc = 224; next_name(&p); ++sc)
		if (strcmp(key_name, name) == 0)
			return sc;
	return SDL_SCANCODE_UNKNOWN;
}

const char *SDL_GetScancodeName(SDL_Scancode sc)       /* good until the next */
{
	const char *p = sc >= 224 ? mod_names : key_names;
	int k = (int)sc - (sc >= 224 ? 224 : 4);

	if (k >= 0)
		while (next_name(&p))
			if (k-- == 0)
				return key_name;
	return "";
}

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

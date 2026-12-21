/* FGX: the part of SDL2 OpenTyrian uses, for fcc.  Constants are SDL 2's own
 * values (generated from the SDL 2 headers by fgx/port/gen_sdl_consts.sh);
 * the functions are fgx/port/fgx_sdl.c's.  Not used by the desktop build. */
#ifndef FGX_SDL_H
#define FGX_SDL_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* missing from FGX's stdint.h (intptr_t/uintptr_t are there now) */
typedef int int_fast16_t; typedef unsigned uint_fast16_t;
typedef int int_fast8_t; typedef unsigned char uint_fast8_t;
typedef long int_fast32_t; typedef unsigned long uint_fast32_t;

/* fcc does not evaluate this one in a constant expression (finding B-6) */
#define COMPILE_TIME_ASSERT(name, cond) extern int assert_ ## name

#define SDL_PRINTF_FORMAT_STRING
#define SDL_PRINTF_VARARG_FUNC(n)
#define SDL_SCANF_FORMAT_STRING
#define SDL_SCANF_VARARG_FUNC(n)
#define SDL_FORCE_INLINE static
#define SDLCALL
#define DECLSPEC
#define SDL_VERSION_ATLEAST(a,b,c) 1
#define SDL_MUSTLOCK(s) 0
#define SDL_BUTTON(x) (1 << ((x) - 1))
#define SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE "SDL_MOUSE_RELATIVE_SYSTEM_SCALE"
#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))
#define SDL_min(a,b) ((a) < (b) ? (a) : (b))
#define SDL_max(a,b) ((a) > (b) ? (a) : (b))
/* the 65816 is little-endian */
#define SDL_SwapLE16(x) (x)
#define SDL_SwapLE32(x) (x)
#define SDL_SwapBE16(x) ((Uint16)((((Uint16)(x)) << 8) | (((Uint16)(x)) >> 8)))

typedef unsigned char Uint8;   typedef signed char Sint8;
typedef unsigned short Uint16; typedef short Sint16;
typedef unsigned long Uint32;  typedef long Sint32;
typedef unsigned long long Uint64; typedef long long Sint64;
typedef int SDL_bool;
typedef int SDL_Scancode;
typedef long SDL_Keycode;
typedef int SDL_Keymod;
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef long SDL_JoystickID;

#define AUDIO_S16SYS 32784L
#define AUDIO_S8 32776L
#define KMOD_ALT 768
#define KMOD_CTRL 192
#define KMOD_GUI 3072
#define KMOD_NONE 0
#define KMOD_SHIFT 3
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 1
#define SDL_AUDIO_ALLOW_SAMPLES_CHANGE 8
#define SDL_BIG_ENDIAN 4321
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_LMASK 1
#define SDL_BUTTON_MMASK 2
#define SDL_BUTTON_RIGHT 3
#define SDL_BUTTON_RMASK 4
#define SDL_BYTEORDER 1234
#define SDL_DISABLE 0
#define SDL_ENABLE 1
#define SDL_FALSE 0
#define SDL_HAT_CENTERED 0
#define SDL_HAT_DOWN 4
#define SDL_HAT_LEFT 8
#define SDL_HAT_RIGHT 2
#define SDL_HAT_UP 1
#define SDL_IGNORE 0
#define SDL_INIT_AUDIO 16
#define SDL_INIT_JOYSTICK 512
#define SDL_INIT_VIDEO 32
#define SDL_KEYDOWN 768
#define SDL_KEYUP 769
#define SDL_LOG_CATEGORY_APPLICATION 0
#define SDL_LOG_PRIORITY_CRITICAL 6
#define SDL_LOG_PRIORITY_DEBUG 2
#define SDL_MESSAGEBOX_ERROR 16
#define SDL_MOUSEBUTTONDOWN 1025
#define SDL_MOUSEBUTTONUP 1026
#define SDL_MOUSEMOTION 1024
#define SDL_NUM_SCANCODES 512
#define SDL_PIXELFORMAT_RGB565 353701890L
#define SDL_PIXELFORMAT_RGB888 370546692L
#define SDL_QUIT 256
#define SDL_RELEASED 0
#define SDL_SCANCODE_0 39
#define SDL_SCANCODE_1 30
#define SDL_SCANCODE_2 31
#define SDL_SCANCODE_3 32
#define SDL_SCANCODE_4 33
#define SDL_SCANCODE_5 34
#define SDL_SCANCODE_6 35
#define SDL_SCANCODE_7 36
#define SDL_SCANCODE_8 37
#define SDL_SCANCODE_9 38
#define SDL_SCANCODE_A 4
#define SDL_SCANCODE_BACKSLASH 49
#define SDL_SCANCODE_BACKSPACE 42
#define SDL_SCANCODE_C 6
#define SDL_SCANCODE_CAPSLOCK 57
#define SDL_SCANCODE_COMMA 54
#define SDL_SCANCODE_DELETE 76
#define SDL_SCANCODE_DOWN 81
#define SDL_SCANCODE_END 77
#define SDL_SCANCODE_EQUALS 46
#define SDL_SCANCODE_ESCAPE 41
#define SDL_SCANCODE_F 9
#define SDL_SCANCODE_F1 58
#define SDL_SCANCODE_F10 67
#define SDL_SCANCODE_F11 68
#define SDL_SCANCODE_F12 69
#define SDL_SCANCODE_F2 59
#define SDL_SCANCODE_F3 60
#define SDL_SCANCODE_F4 61
#define SDL_SCANCODE_F5 62
#define SDL_SCANCODE_F6 63
#define SDL_SCANCODE_F7 64
#define SDL_SCANCODE_F8 65
#define SDL_SCANCODE_F9 66
#define SDL_SCANCODE_GRAVE 53
#define SDL_SCANCODE_HOME 74
#define SDL_SCANCODE_INSERT 73
#define SDL_SCANCODE_KP_0 98
#define SDL_SCANCODE_KP_2 90
#define SDL_SCANCODE_KP_3 91
#define SDL_SCANCODE_KP_4 92
#define SDL_SCANCODE_KP_5 93
#define SDL_SCANCODE_KP_6 94
#define SDL_SCANCODE_KP_8 96
#define SDL_SCANCODE_KP_9 97
#define SDL_SCANCODE_KP_ENTER 88
#define SDL_SCANCODE_LALT 226
#define SDL_SCANCODE_LCTRL 224
#define SDL_SCANCODE_LEFT 80
#define SDL_SCANCODE_LEFTBRACKET 47
#define SDL_SCANCODE_LSHIFT 225
#define SDL_SCANCODE_MINUS 45
#define SDL_SCANCODE_N 17
#define SDL_SCANCODE_NUMLOCKCLEAR 83
#define SDL_SCANCODE_P 19
#define SDL_SCANCODE_PAGEDOWN 78
#define SDL_SCANCODE_PAGEUP 75
#define SDL_SCANCODE_PERIOD 55
#define SDL_SCANCODE_Q 20
#define SDL_SCANCODE_R 21
#define SDL_SCANCODE_RALT 230
#define SDL_SCANCODE_RCTRL 228
#define SDL_SCANCODE_RETURN 40
#define SDL_SCANCODE_RIGHT 79
#define SDL_SCANCODE_RIGHTBRACKET 48
#define SDL_SCANCODE_S 22
#define SDL_SCANCODE_SCROLLLOCK 71
#define SDL_SCANCODE_SEMICOLON 51
#define SDL_SCANCODE_SLASH 56
#define SDL_SCANCODE_SPACE 44
#define SDL_SCANCODE_T 23
#define SDL_SCANCODE_TAB 43
#define SDL_SCANCODE_UNKNOWN 0
#define SDL_SCANCODE_UP 82
#define SDL_SCANCODE_V 25
#define SDL_SCANCODE_W 26
#define SDL_SCANCODE_X 27
#define SDL_SCANCODE_Z 29
#define SDL_TEXTINPUT 771
#define SDL_TEXTUREACCESS_STREAMING 1
#define SDL_WINDOW_FULLSCREEN_DESKTOP 4097
#define SDL_WINDOW_HIDDEN 8
#define SDL_WINDOW_RESIZABLE 32
#define SDL_WINDOWEVENT 512
#define SDL_WINDOWEVENT_FOCUS_GAINED 12
#define SDL_WINDOWEVENT_FOCUS_LOST 13
#define SDL_WINDOWEVENT_RESIZED 5
#define SDL_WINDOWPOS_CENTERED 805240832L
#define SDLK_d 100
#define SDLK_g 103
#define SDLK_l 108
#define SDLK_o 111
#define SDLK_r 114
#define SDLK_RIGHTBRACKET 93
#define SDLK_s 115

typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int x, y; } SDL_Point;
typedef struct { Uint32 format; Uint8 BitsPerPixel; Uint8 BytesPerPixel; } SDL_PixelFormat;
typedef struct { Uint32 flags; SDL_PixelFormat *format; int w, h; int pitch; void *pixels; } SDL_Surface;
typedef struct SDL_Texture_ SDL_Texture;
typedef struct SDL_Window_ SDL_Window;
typedef struct SDL_Renderer_ SDL_Renderer;
typedef struct SDL_Joystick_ SDL_Joystick;

typedef struct { SDL_Scancode scancode; SDL_Keycode sym; Uint16 mod; } SDL_Keysym;
typedef struct {
	Uint32 type;
	struct { Uint32 type; Uint8 state; Uint8 repeat; SDL_Keysym keysym; } key;
	struct { Uint32 type; Uint32 state; int x, y, xrel, yrel; } motion;
	struct { Uint32 type; Uint8 button; Uint8 state; int x, y; } button;
	struct { Uint32 type; Uint8 event; int data1, data2; } window;
	struct { Uint32 type; char text[32]; } text;
	struct { Uint32 type; int x, y; } wheel;
	struct { Uint32 type; SDL_JoystickID which; Uint8 axis; Sint16 value; } jaxis;
} SDL_Event;

typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);
typedef struct {
	int freq; SDL_AudioFormat format; Uint8 channels; Uint8 silence;
	Uint16 samples; Uint16 padding; Uint32 size;
	SDL_AudioCallback callback; void *userdata;
} SDL_AudioSpec;
typedef struct {
	int needed; SDL_AudioFormat src_format, dst_format; double rate_incr;
	Uint8 *buf; int len, len_cvt, len_mult; double len_ratio;
} SDL_AudioCVT;

typedef void (*SDL_LogOutputFunction)(void *userdata, int category, int priority, const char *message);

/* core */
int SDL_Init(Uint32 flags);
int SDL_InitSubSystem(Uint32 flags);
void SDL_QuitSubSystem(Uint32 flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
int SDL_SetHint(const char *name, const char *value);
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);
char *SDL_GetBasePath(void);
void SDL_free(void *p);
size_t SDL_strlcpy(char *dst, const char *src, size_t maxlen);
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, SDL_Window *window);
/* logging */
void SDL_Log(const char *fmt, ...);
void SDL_LogDebug(int category, const char *fmt, ...);
void SDL_LogWarn(int category, const char *fmt, ...);
void SDL_LogError(int category, const char *fmt, ...);
void SDL_LogSetPriority(int category, int priority);
void SDL_LogGetOutputFunction(SDL_LogOutputFunction *callback, void **userdata);
/* surfaces */
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
void SDL_FreeSurface(SDL_Surface *s);
int SDL_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color);
int SDL_BlitSurface(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
SDL_PixelFormat *SDL_AllocFormat(Uint32 pixel_format);
void SDL_FreeFormat(SDL_PixelFormat *format);
Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b);
const char *SDL_GetPixelFormatName(Uint32 format);
/* window, renderer, texture: the FGX video.c does not call these */
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
void SDL_DestroyWindow(SDL_Window *w);
void SDL_ShowWindow(SDL_Window *w);
void SDL_GetWindowSize(SDL_Window *w, int *wp, int *hp);
void SDL_SetWindowSize(SDL_Window *w, int ww, int hh);
void SDL_SetWindowPosition(SDL_Window *w, int x, int y);
int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 flags);
int SDL_GetWindowDisplayIndex(SDL_Window *w);
int SDL_GetNumVideoDisplays(void);
int SDL_GetDisplayBounds(int display, SDL_Rect *rect);
int SDL_ShowCursor(int toggle);
int SDL_SetRelativeMouseMode(SDL_bool enabled);
/* events, keyboard */
int SDL_PollEvent(SDL_Event *e);
int SDL_PushEvent(SDL_Event *e);
void SDL_StartTextInput(void);
void SDL_StopTextInput(void);
SDL_Scancode SDL_GetScancodeFromName(const char *name);
const char *SDL_GetScancodeName(SDL_Scancode sc);
/* joystick */
int SDL_NumJoysticks(void);
SDL_Joystick *SDL_JoystickOpen(int index);
void SDL_JoystickClose(SDL_Joystick *j);
const char *SDL_JoystickName(SDL_Joystick *j);
int SDL_JoystickNumAxes(SDL_Joystick *j);
int SDL_JoystickNumButtons(SDL_Joystick *j);
int SDL_JoystickNumHats(SDL_Joystick *j);
Sint16 SDL_JoystickGetAxis(SDL_Joystick *j, int axis);
Uint8 SDL_JoystickGetButton(SDL_Joystick *j, int button);
Uint8 SDL_JoystickGetHat(SDL_Joystick *j, int hat);
void SDL_JoystickUpdate(void);
int SDL_JoystickEventState(int state);
/* audio */
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int allowed_changes);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_LockAudioDevice(SDL_AudioDeviceID dev);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev);
int SDL_BuildAudioCVT(SDL_AudioCVT *cvt, SDL_AudioFormat src_format, Uint8 src_channels, int src_rate, SDL_AudioFormat dst_format, Uint8 dst_channels, int dst_rate);
int SDL_ConvertAudio(SDL_AudioCVT *cvt);

#endif

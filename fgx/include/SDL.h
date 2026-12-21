/* fgx Phase 0 compile-matrix stub: SDL types and names only, no behaviour. */
#ifndef SDL_STUB_H
#define SDL_STUB_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* missing from FGX stdint.h */
typedef long intptr_t; typedef int int_fast16_t; typedef unsigned uint_fast16_t; typedef int int_fast8_t; typedef unsigned char uint_fast8_t; typedef long int_fast32_t; typedef unsigned long uint_fast32_t; typedef unsigned long uintptr_t;
/* fcc cannot evaluate this one in a constant expression (finding B-6) */
#define COMPILE_TIME_ASSERT(name, cond) extern int assert_ ## name
#define SDL_PRINTF_FORMAT_STRING
#define SDL_PRINTF_VARARG_FUNC(n)
#define SDL_SCANF_FORMAT_STRING
#define SDL_SCANF_VARARG_FUNC(n)
#define SDL_FORCE_INLINE static inline
#define SDLCALL
#define DECLSPEC
typedef unsigned char Uint8; typedef signed char Sint8; typedef unsigned short Uint16; typedef short Sint16;
typedef unsigned long Uint32; typedef long Sint32; typedef unsigned long long Uint64; typedef long long Sint64;
typedef int SDL_bool; typedef int SDL_Scancode; typedef long SDL_Keycode; typedef int SDL_Keymod; typedef Uint32 SDL_AudioDeviceID; typedef long SDL_JoystickID;
typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int x, y; } SDL_Point;
typedef struct { Uint32 format; Uint8 BitsPerPixel; Uint8 BytesPerPixel; } SDL_PixelFormat;
typedef struct { Uint32 flags; SDL_PixelFormat *format; int w, h; int pitch; void *pixels; } SDL_Surface;
typedef struct SDL_Texture_ SDL_Texture; typedef struct SDL_Window_ SDL_Window; typedef struct SDL_Renderer_ SDL_Renderer; typedef struct SDL_Joystick_ SDL_Joystick; typedef struct SDL_RWops_ SDL_RWops;
typedef struct { int type; struct { int type; struct { SDL_Scancode scancode; SDL_Keycode sym; Uint16 mod; } keysym; Uint8 repeat; } key; struct { int x, y, xrel, yrel; Uint8 button; } motion; struct { int x, y; Uint8 button; } button; struct { int event; int data1, data2; } window; struct { char text[32]; } text; struct { int x, y; } wheel; struct { int which; Uint8 axis; Sint16 value; } jaxis; } SDL_Event;
typedef struct { int freq; Uint16 format; Uint8 channels; Uint16 samples; void (*callback)(); void *userdata; } SDL_AudioSpec;
typedef struct { int needed; Uint8 *buf; int len; int len_mult; double len_ratio; } SDL_AudioCVT;
typedef struct { char *name; Uint32 flags; } SDL_RendererInfo;
typedef struct { Uint32 format; int w, h, refresh_rate; } SDL_DisplayMode;
typedef struct { Uint8 major, minor, patch; } SDL_version;
#define SDL_FALSE 0
#define SDL_TRUE 1
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 1
#define SDL_AUDIO_ALLOW_SAMPLES_CHANGE 2
#define SDL_BIG_ENDIAN 4321
#define SDL_BUTTON 4
#define SDL_BUTTON_LEFT 5
#define SDL_BUTTON_LMASK 6
#define SDL_BUTTON_MMASK 7
#define SDL_BUTTON_RIGHT 8
#define SDL_BUTTON_RMASK 9
#define SDL_BYTEORDER 1234
#define SDL_DISABLE 11
#define SDL_ENABLE 12
#define SDL_HAT_CENTERED 13
#define SDL_HAT_DOWN 14
#define SDL_HAT_LEFT 15
#define SDL_HAT_RIGHT 16
#define SDL_HAT_UP 17
#define SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE 18
#define SDL_IGNORE 19
#define SDL_INIT_AUDIO 20
#define SDL_INIT_JOYSTICK 21
#define SDL_INIT_VIDEO 22
#define SDL_KEYDOWN 23
#define SDL_KEYUP 24
#define SDL_LOG_CATEGORY_APPLICATION 25
#define SDL_LOG_PRIORITY_CRITICAL 26
#define SDL_LOG_PRIORITY_DEBUG 27
#define SDL_MESSAGEBOX_ERROR 28
#define SDL_MOUSEBUTTONDOWN 29
#define SDL_MOUSEBUTTONUP 30
#define SDL_MOUSEMOTION 31
#define SDL_NUM_SCANCODES 32
#define SDL_PIXELFORMAT_RGB565 33
#define SDL_PIXELFORMAT_RGB888 34
#define SDL_POLL_INTERVAL 10
#define SDL_QUIT 38
#define SDL_RELEASED 39
#define SDL_SCANCODE_0 40
#define SDL_SCANCODE_1 41
#define SDL_SCANCODE_2 42
#define SDL_SCANCODE_3 43
#define SDL_SCANCODE_4 44
#define SDL_SCANCODE_5 45
#define SDL_SCANCODE_6 46
#define SDL_SCANCODE_7 47
#define SDL_SCANCODE_8 48
#define SDL_SCANCODE_9 49
#define SDL_SCANCODE_A 50
#define SDL_SCANCODE_BACKSLASH 51
#define SDL_SCANCODE_BACKSPACE 52
#define SDL_SCANCODE_C 53
#define SDL_SCANCODE_CAPSLOCK 54
#define SDL_SCANCODE_COMMA 55
#define SDL_SCANCODE_DELETE 56
#define SDL_SCANCODE_DOWN 57
#define SDL_SCANCODE_END 58
#define SDL_SCANCODE_EQUALS 59
#define SDL_SCANCODE_ESCAPE 60
#define SDL_SCANCODE_F 61
#define SDL_SCANCODE_F1 62
#define SDL_SCANCODE_F10 63
#define SDL_SCANCODE_F11 64
#define SDL_SCANCODE_F12 65
#define SDL_SCANCODE_F2 66
#define SDL_SCANCODE_F3 67
#define SDL_SCANCODE_F4 68
#define SDL_SCANCODE_F5 69
#define SDL_SCANCODE_F6 70
#define SDL_SCANCODE_F7 71
#define SDL_SCANCODE_F8 72
#define SDL_SCANCODE_F9 73
#define SDL_SCANCODE_GRAVE 74
#define SDL_SCANCODE_HOME 75
#define SDL_SCANCODE_INSERT 76
#define SDL_SCANCODE_KP_0 77
#define SDL_SCANCODE_KP_2 78
#define SDL_SCANCODE_KP_3 79
#define SDL_SCANCODE_KP_4 80
#define SDL_SCANCODE_KP_5 81
#define SDL_SCANCODE_KP_6 82
#define SDL_SCANCODE_KP_8 83
#define SDL_SCANCODE_KP_9 84
#define SDL_SCANCODE_KP_ENTER 85
#define SDL_SCANCODE_LALT 86
#define SDL_SCANCODE_LCTRL 87
#define SDL_SCANCODE_LEFT 88
#define SDL_SCANCODE_LEFTBRACKET 89
#define SDL_SCANCODE_LSHIFT 90
#define SDL_SCANCODE_MINUS 91
#define SDL_SCANCODE_N 92
#define SDL_SCANCODE_NUMLOCKCLEAR 93
#define SDL_SCANCODE_P 94
#define SDL_SCANCODE_PAGEDOWN 95
#define SDL_SCANCODE_PAGEUP 96
#define SDL_SCANCODE_PERIOD 97
#define SDL_SCANCODE_Q 98
#define SDL_SCANCODE_R 99
#define SDL_SCANCODE_RALT 100
#define SDL_SCANCODE_RCTRL 101
#define SDL_SCANCODE_RETURN 102
#define SDL_SCANCODE_RIGHT 103
#define SDL_SCANCODE_RIGHTBRACKET 104
#define SDL_SCANCODE_S 105
#define SDL_SCANCODE_SCROLLLOCK 106
#define SDL_SCANCODE_SEMICOLON 107
#define SDL_SCANCODE_SLASH 108
#define SDL_SCANCODE_SPACE 109
#define SDL_SCANCODE_T 110
#define SDL_SCANCODE_TAB 111
#define SDL_SCANCODE_UNKNOWN 112
#define SDL_SCANCODE_UP 113
#define SDL_SCANCODE_V 114
#define SDL_SCANCODE_W 115
#define SDL_SCANCODE_X 116
#define SDL_SCANCODE_Z 117
#define SDL_TEXTINPUT 118
#define SDL_TEXTUREACCESS_STREAMING 119
#define SDL_WINDOWEVENT 120
#define SDL_WINDOWEVENT_FOCUS_GAINED 121
#define SDL_WINDOWEVENT_FOCUS_LOST 122
#define SDL_WINDOWEVENT_RESIZED 123
#define SDL_WINDOWPOS_CENTERED 124
#define SDL_WINDOW_FULLSCREEN_DESKTOP 125
#define SDL_WINDOW_HIDDEN 126
#define SDL_WINDOW_RESIZABLE 127
#define SDL_SwapLE16(x) (x)
#define SDL_SwapLE32(x) (x)
#define SDL_SwapBE16(x) ((Uint16)(((x)<<8)|((Uint16)(x)>>8)))
#define SDL_SwapBE32(x) (x)
#define SDL_MUSTLOCK(s) 0
#define SDL_VERSION_ATLEAST(a,b,c) 1
#define SDL_arraysize(a) (sizeof(a)/sizeof((a)[0]))
#define SDL_min(a,b) ((a)<(b)?(a):(b))
#define SDL_max(a,b) ((a)>(b)?(a):(b))
extern SDL_PixelFormat *SDL_AllocFormat();
extern long SDL_BlitSurface();
extern long SDL_BuildAudioCVT();
extern long SDL_CloseAudioDevice();
extern long SDL_ConvertAudio();
extern SDL_Surface *SDL_CreateRGBSurface();
extern SDL_Renderer *SDL_CreateRenderer();
extern SDL_Texture *SDL_CreateTexture();
extern SDL_Window *SDL_CreateWindow();
extern long SDL_Delay();
extern long SDL_DestroyRenderer();
extern long SDL_DestroyTexture();
extern long SDL_DestroyWindow();
extern long SDL_FillRect();
extern long SDL_FreeFormat();
extern long SDL_FreeSurface();
extern char *SDL_GetBasePath();
extern long SDL_GetDisplayBounds();
extern char *SDL_GetError();
extern long SDL_GetNumVideoDisplays();
extern char *SDL_GetPixelFormatName();
extern long SDL_GetScancodeFromName();
extern char *SDL_GetScancodeName();
extern long SDL_GetTicks();
extern long SDL_GetWindowDisplayIndex();
extern long SDL_GetWindowSize();
extern long SDL_Init();
extern long SDL_InitSubSystem();
extern long SDL_JoystickClose();
extern long SDL_JoystickEventState();
extern long SDL_JoystickGetAxis();
extern long SDL_JoystickGetButton();
extern long SDL_JoystickGetHat();
extern char *SDL_JoystickName();
extern long SDL_JoystickNumAxes();
extern long SDL_JoystickNumButtons();
extern long SDL_JoystickNumHats();
extern SDL_Joystick *SDL_JoystickOpen();
extern long SDL_JoystickUpdate();
extern long SDL_LockAudioDevice();
extern long SDL_LockTexture();
extern long SDL_Log();
extern long SDL_LogDebug();
extern long SDL_LogError();
extern long SDL_LogGetOutputFunction();
extern long SDL_LogOutputFunction();
extern long SDL_LogSetPriority();
extern long SDL_LogWarn();
extern long SDL_MapRGB();
extern long SDL_NumJoysticks();
extern long SDL_OpenAudioDevice();
extern long SDL_PauseAudioDevice();
extern long SDL_PollEvent();
extern long SDL_PushEvent();
extern long SDL_QueryTexture();
extern long SDL_Quit();
extern long SDL_QuitSubSystem();
extern long SDL_RenderClear();
extern long SDL_RenderCopy();
extern long SDL_RenderFlush();
extern long SDL_RenderPresent();
extern long SDL_SetHint();
extern long SDL_SetRelativeMouseMode();
extern long SDL_SetRenderDrawColor();
extern long SDL_SetWindowFullscreen();
extern long SDL_SetWindowPosition();
extern long SDL_SetWindowSize();
extern long SDL_ShowCursor();
extern long SDL_ShowSimpleMessageBox();
extern long SDL_ShowWindow();
extern long SDL_StartTextInput();
extern long SDL_StopTextInput();
extern long SDL_UnlockAudioDevice();
extern long SDL_UnlockTexture();
extern long SDL_endian();
extern long SDL_free();
extern long SDL_net();
extern long SDL_strlcpy();
extern long SDL_types();
#endif

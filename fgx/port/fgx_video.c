/* FGX: video.h and video_scale.h, in place of video.c, video_scale.c and
 * video_scale_hqNx.c.
 *
 * The game draws into 8-bit 320x200 surfaces as on any platform.  This first
 * build is headless: JE_showVGA marks the frame (trace.h's trace_frame, timed
 * by fgx_trace.c) and shows nothing.  The A2FPGA card's presentation goes
 * here; the window, renderer and scaler machinery of the desktop has no part
 * in it, and scaling is the card's. */
#include "fgx_card.h"
#include "video.h"
#include "video_scale.h"
#include "trace.h"

#include <string.h>

void fgx_tty_open(void);           /* fgx_sdl.c */
void fgx_tty_restore(void);
bool fgx_pads_there(void);         /* fgx_joystick.c */

const char *const scaling_mode_names[ScalingMode_MAX] = {
	"Center",
	"Integer",
	"Fit 8:5",
	"Fit 4:3",
};

int fullscreen_display;
ScalingMode scaling_mode = SCALE_INTEGER;

SDL_Surface *VGAScreen, *VGAScreenSeg;
SDL_Surface *VGAScreen2;
SDL_Surface *game_screen;

SDL_Window *main_window = NULL;
SDL_PixelFormat *main_window_tex_format = NULL;

uint scaler;
const struct Scalers scalers[] =
{
	{ vga_width, vga_height, NULL, NULL, "None" },
};
const uint scalers_count = COUNTOF(scalers);

void set_scaler_by_name(const char *name)
{
	(void)name;
	scaler = 0;
}

void init_video(void)
{
	if (!fgx_pads_there())
		exit(EXIT_FAILURE);
	VGAScreen = VGAScreenSeg = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	VGAScreen2 = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	game_screen = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	if (VGAScreen == NULL || VGAScreen2 == NULL || game_screen == NULL)
	{
		fprintf(stderr, "init_video: no memory for the screens\n");
		exit(1);
	}
	main_window_tex_format = SDL_AllocFormat(0);
	fgx_tty_open();
#ifdef TYR_CARD
	fgx_card_init();
#endif
}

void deinit_video(void)
{
#ifdef TYR_CARD
	fgx_card_close();
#endif
	fgx_tty_restore();
	SDL_FreeSurface(VGAScreenSeg);
	SDL_FreeSurface(VGAScreen2);
	SDL_FreeSurface(game_screen);
}

void video_on_win_resize(void) { }
void reinit_fullscreen(int new_display) { (void)new_display; }
void toggle_fullscreen(void) { }

bool init_scaler(unsigned int new_scaler)
{
	(void)new_scaler;
	scaler = 0;
	return true;
}

bool set_scaling_mode_by_name(const char *name)
{
	for (int i = 0; i < ScalingMode_MAX; ++i)
	{
		if (strcmp(name, scaling_mode_names[i]) == 0)
		{
			scaling_mode = i;
			return true;
		}
	}
	return false;
}

void JE_clr256(SDL_Surface *screen)
{
	SDL_FillRect(screen, NULL, 0);
}

void JE_showVGA(void)
{
#ifdef TYR_CARD
	fgx_page_flush();
#endif
	TRACE_CTL(trace_frame(0));
#ifdef TYR_CARD
	fgx_card_showvga();
#endif
	scale_and_render_screen(VGAScreen);
	present_screen();
}

void scale_and_render_screen(SDL_Surface *src_surface)
{
	(void)src_surface;
}

void present_screen(void)
{
}

void mapScreenPointToWindow(Sint32 *inout_x, Sint32 *inout_y) { (void)inout_x; (void)inout_y; }
void mapWindowPointToScreen(Sint32 *inout_x, Sint32 *inout_y) { (void)inout_x; (void)inout_y; }
void scaleWindowDistanceToScreen(Sint32 *inout_x, Sint32 *inout_y) { (void)inout_x; (void)inout_y; }

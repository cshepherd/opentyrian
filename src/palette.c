/* 
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include "trace.h"
#include "palette.h"
#if defined(__FGX__) && defined(TYR_CARD)
#include "fgx_card.h"
#endif

#include "file.h"
#include "keyboard.h"
#include "logging.h"
#include "nortsong.h"
#include "opentyr.h"
#include "video.h"

#include <assert.h>
#include <stdlib.h>

#ifdef __FGX__
/* Only the desktop's scalers read the YUV colours. */
#define SET_YUV(i)
#else
#define SET_YUV(i) yuv_palette[i] = rgb_to_yuv(palette[i].r, palette[i].g, palette[i].b)
static Uint32 rgb_to_yuv(int r, int g, int b);
#endif

#ifdef __FGX__
Palette *palettes;
#define PALETTES_COUNT 23
#else
Palette palettes[23];
#define PALETTES_COUNT COUNTOF(palettes)
#endif
size_t palettesCount = 0;

static Palette palette;
Uint32 rgb_palette[256];
#ifndef __FGX__
Uint32 yuv_palette[256];
#endif

Palette colors;

void loadPals(void)
{
	const char *filename = "palette.dat";

	File file = dataFileOpen(filename, "rb");
	if (file.error)
	{
		logFatal("Failed to open file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	palettesCount = fileGetLength(&file) / (256 * 3);
	assert(palettesCount == PALETTES_COUNT);
	palettesCount = MIN(palettesCount, PALETTES_COUNT);

	for (size_t p = 0; p < palettesCount; ++p)
	{
		Uint8 data[3 * 256];
		fileReadExactly(&file, data, sizeof data);

		Uint8 *rgb = data;
		for (size_t i = 0; i < 256; ++i, rgb += 3)
		{
			// The VGA hardware palette used only 6 bits per component, so the values need to be rescaled to
			// 8 bits. The naive way to do this is to simply do (c << 2), padding it with 0's, however this
			// makes the maximum value 252 instead of the proper 255. A trick to fix this is to use the upper 2
			// bits of the original value instead. This ensures that the value goes to 255 as the original goes
			// to 63.

			palettes[p][i].r = (rgb[0] << 2) | (rgb[0] >> 4);
			palettes[p][i].g = (rgb[1] << 2) | (rgb[1] >> 4);
			palettes[p][i].b = (rgb[2] << 2) | (rgb[2] >> 4);
		}
	}
	
	if (file.error)
	{
		logFatal("Failed to read from file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	fileClose(&file);
}

void set_palette(Palette colors, unsigned int first_color, unsigned int last_color)
{
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_palette_changed();
#endif
	TRACE(trace_ev("PAL set %u %u", first_color, last_color));
	for (uint i = first_color; i <= last_color; ++i)
	{
		palette[i] = colors[i];
		rgb_palette[i] = SDL_MapRGB(main_window_tex_format, palette[i].r, palette[i].g, palette[i].b);
		SET_YUV(i);
	}
}

void set_colors(SDL_Color color, unsigned int first_color, unsigned int last_color)
{
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_palette_changed();
#endif
	TRACE(trace_ev("PAL colors %u %u", first_color, last_color));
	for (uint i = first_color; i <= last_color; ++i)
	{
		palette[i] = color;
		rgb_palette[i] = SDL_MapRGB(main_window_tex_format, palette[i].r, palette[i].g, palette[i].b);
		SET_YUV(i);
	}
}

#if !(defined(__FGX__) && defined(TYR_CARD))
void init_step_fade_palette(int diff[256][3], Palette colors, unsigned int first_color, unsigned int last_color)
{
	for (unsigned int i = first_color; i <= last_color; i++)
	{
		diff[i][0] = (int)colors[i].r - palette[i].r;
		diff[i][1] = (int)colors[i].g - palette[i].g;
		diff[i][2] = (int)colors[i].b - palette[i].b;
	}
}
#endif

#if !(defined(__FGX__) && defined(TYR_CARD))
void init_step_fade_solid(int diff[256][3], SDL_Color color, unsigned int first_color, unsigned int last_color)
{
	for (unsigned int i = first_color; i <= last_color; i++)
	{
		diff[i][0] = (int)color.r - palette[i].r;
		diff[i][1] = (int)color.g - palette[i].g;
		diff[i][2] = (int)color.b - palette[i].b;
	}
}
#endif

#if !(defined(__FGX__) && defined(TYR_CARD))
void step_fade_palette(int diff[256][3], int steps, unsigned int first_color, unsigned int last_color)
{
	TRACE(trace_ev("PAL step %u %u", first_color, last_color));
	assert(steps > 0);
	
	for (unsigned int i = first_color; i <= last_color; i++)
	{
		const int delta[3] = { diff[i][0] / steps, diff[i][1] / steps, diff[i][2] / steps };
		
		diff[i][0] -= delta[0];
		diff[i][1] -= delta[1];
		diff[i][2] -= delta[2];
		
		palette[i].r += delta[0];
		palette[i].g += delta[1];
		palette[i].b += delta[2];
		
		rgb_palette[i] = SDL_MapRGB(main_window_tex_format, palette[i].r, palette[i].g, palette[i].b);
		SET_YUV(i);
	}
}
#endif

#if defined(__FGX__) && defined(TYR_CARD)
/* The card's colours alone change, in as many steps as elsewhere. */
static void fade_on_card(const SDL_Color *to, const SDL_Color *solid, int steps, unsigned int first_color, unsigned int last_color)
{
	Uint16 *const now = fgx_card_colours();
	const bool stepped = fgx_fade_start(palette, to, solid, steps, first_color, last_color) && now != NULL;

	TRACE_CTL(trace_fading = true);
	fgx_card_fade();
	for (; steps > 0; steps--)
	{
		setFrameCount(1);

		if (steps > 1)
		{
			if (stepped)
			{
				fgx_fade_step(now, first_color, last_color);
				fgx_card_colours_now();
			}
		}
		else
		{
			for (unsigned int i = first_color; i <= last_color; i++)
			{
				const SDL_Color *const c = solid != NULL ? solid : &to[i];

				palette[i] = *c;
				rgb_palette[i] = SDL_MapRGB(main_window_tex_format, palette[i].r, palette[i].g, palette[i].b);
			}
			fgx_card_palette_now();
		}
		TRACE_CTL(trace_frame(0));

		waitUntilElapsed();
	}
	TRACE_CTL(trace_fading = false);

	// Discard input during fade.
	keyboardClearInput();
	mouseClearInput();
}
#else
static int diff[256][3];  // shared by the fades
#endif

void fade_palette(Palette colors, int steps, unsigned int first_color, unsigned int last_color)
{
	assert(steps > 0);
	
#if defined(__FGX__) && defined(TYR_CARD)
	fade_on_card(colors, NULL, steps, first_color, last_color);
#else
	init_step_fade_palette(diff, colors, first_color, last_color);
	
	TRACE_CTL(trace_fading = true);
	for (; steps > 0; steps--)
	{
		setFrameCount(1);
		
		step_fade_palette(diff, steps, first_color, last_color);
		
		JE_showVGA();
		
		waitUntilElapsed();
	}

	TRACE_CTL(trace_fading = false);
	// Discard input during fade.
	keyboardClearInput();
	mouseClearInput();
#endif
}

void fade_solid(SDL_Color color, int steps, unsigned int first_color, unsigned int last_color)
{
	assert(steps > 0);
	
#if defined(__FGX__) && defined(TYR_CARD)
	fade_on_card(NULL, &color, steps, first_color, last_color);
#else
	init_step_fade_solid(diff, color, first_color, last_color);
	
	TRACE_CTL(trace_fading = true);
	for (; steps > 0; steps--)
	{
		setFrameCount(1);
		
		step_fade_palette(diff, steps, first_color, last_color);
		
		JE_showVGA();
		
		waitUntilElapsed();
	}

	TRACE_CTL(trace_fading = false);
	// Discard input during fade.
	keyboardClearInput();
	mouseClearInput();
#endif
}

void fade_black(int steps)
{
	SDL_Color black = { 0, 0, 0 };
	fade_solid(black, steps, 0, 255);
}

void fade_white(int steps)
{
	SDL_Color white = { 255, 255, 255 };
	fade_solid(white, steps, 0, 255);
}

#ifndef __FGX__
static Uint32 rgb_to_yuv(int r, int g, int b)
{
	int y = (r + g + b) >> 2,
	    u = 128 + ((r - b) >> 2),
	    v = 128 + ((-r + 2 * g - b) >> 3);
	return (y << 16) + (u << 8) + v;
}
#endif

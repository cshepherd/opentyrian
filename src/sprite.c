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
#include "sprite.h"
#if defined(__FGX__) && defined(TYR_CARD)
#include "fgx_card.h"
#endif

#include "file.h"
#include "logging.h"
#include "opentyr.h"
#include "video.h"

#include <assert.h>
#include <ctype.h>
#include <stdlib.h>

#if defined(__FGX__) && defined(TYR_CARD)
/* Phase 0 C: the card build draws with fgx_card.c's versions of these, which
 * hold no pixel loop and so save no registers; these draw only what is not
 * the playfield (the HUD, the menus). */
#define blit_sprite fgx_sw_blit_sprite
#define blit_sprite_blend fgx_sw_blit_sprite_blend
#define blit_sprite_hv_unsafe fgx_sw_blit_sprite_hv_unsafe
#define blit_sprite_hv fgx_sw_blit_sprite_hv
#define blit_sprite_hv_blend fgx_sw_blit_sprite_hv_blend
#define blit_sprite_dark fgx_sw_blit_sprite_dark
#define blit_sprite2 fgx_sw_blit_sprite2
#define blit_sprite2_clip fgx_sw_blit_sprite2_clip
#define blit_sprite2_blend fgx_sw_blit_sprite2_blend
#define blit_sprite2_darken fgx_sw_blit_sprite2_darken
#define blit_sprite2_filter fgx_sw_blit_sprite2_filter
#define blit_sprite2_filter_clip fgx_sw_blit_sprite2_filter_clip
#define blit_sprite2x2 fgx_sw_blit_sprite2x2
#define blit_sprite2x2_clip fgx_sw_blit_sprite2x2_clip
#define blit_sprite2x2_blend fgx_sw_blit_sprite2x2_blend
#define blit_sprite2x2_darken fgx_sw_blit_sprite2x2_darken
#define blit_sprite2x2_filter fgx_sw_blit_sprite2x2_filter
#define blit_sprite2x2_filter_clip fgx_sw_blit_sprite2x2_filter_clip
#endif

Sprite_array sprite_table[SPRITE_TABLES_MAX];

Sprite2_array shopSpriteSheet;

Sprite2_array explosionSpriteSheet;

Sprite2_array enemySpriteSheets[4];
Uint8 enemySpriteSheetIds[4];

Sprite2_array destructSpriteSheet;

Sprite2_array spriteSheet8;
Sprite2_array spriteSheet9;
Sprite2_array spriteSheet10;
Sprite2_array spriteSheet11;
Sprite2_array spriteSheet12;

void load_sprites_file(unsigned int table, const char *filename)
{
	free_sprites(table);

	File file = dataFileOpen(filename, "rb");
	if (file.error)
	{
		logFatal("Failed to open file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	load_sprites(table, &file);

	if (file.error)
	{
		logFatal("Failed to read from file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	fileClose(&file);
}

void load_sprites(unsigned int table, File *file)
{
	free_sprites(table);
	
	Uint16 count = fileReadU16(file);
	assert(count <= SPRITES_PER_TABLE_MAX);
	count = MIN(count, SPRITES_PER_TABLE_MAX);
	
	sprite_table[table].count = count;
	
	for (size_t i = 0; i < sprite_table[table].count; ++i)
	{
		Sprite *sprite_ = sprite(table, i);

		bool populated = fileReadBool(file);
		if (!populated)
		{
			sprite_->width  = 0;
			sprite_->height = 0;
			sprite_->size   = 0;
			sprite_->data   = NULL;
		}
		else
		{
			sprite_->width  = fileReadU16(file);
			sprite_->height = fileReadU16(file);
			sprite_->size   = fileReadU16(file);
			sprite_->data   = malloc(sprite_->size);
			fileReadExactly(file, sprite_->data, sprite_->size);
		}
	}
}

void free_sprites(unsigned int table)
{
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_shapes_loaded(table);
#endif
	for (unsigned int i = 0; i < sprite_table[table].count; ++i)
	{
		Sprite * const cur_sprite = sprite(table, i);
		
		cur_sprite->width  = 0;
		cur_sprite->height = 0;
		cur_sprite->size   = 0;
		
		free(cur_sprite->data);
		cur_sprite->data = NULL;
	}
	
	sprite_table[table].count = 0;
}

// does not clip on left or right edges of surface
void blit_sprite(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("spr", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, 0));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
				*pixels = *data;
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("sprblend", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, 0));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
				*pixels = (*data & 0xf0) | (((*pixels & 0x0f) + (*data & 0x0f)) / 2);
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

// does not clip on left or right edges of surface
// unsafe because it doesn't check that value won't overflow into hue
// we can replace it when we know that we don't rely on that 'feature'
void blit_sprite_hv_unsafe(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("sprhv", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, (hue<<8)|(Uint8)value));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	hue <<= 4;
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
				*pixels = hue | ((*data & 0x0f) + value);
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite_hv(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("sprhv", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, (hue<<8)|(Uint8)value));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	hue <<= 4;
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
			{
				Uint8 temp_value = (*data & 0x0f) + value;
				if (temp_value > 0xf)
					temp_value = (temp_value >= 0x1f) ? 0x0 : 0xf;
				
				*pixels = hue | temp_value;
			}
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite_hv_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("sprhvblend", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, (hue<<8)|(Uint8)value));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	hue <<= 4;
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
			{
				Uint8 temp_value = (*data & 0x0f) + value;
				if (temp_value > 0xf)
					temp_value = (temp_value >= 0x1f) ? 0x0 : 0xf;
				
				*pixels = hue | (((*pixels & 0x0f) + temp_value) / 2);
			}
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite_dark(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, bool black)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr("sprdark", surface, table, index, x, y, sprite(table, index)->width, sprite(table, index)->height, black));
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
	{
		assert(false);
		return;
	}
	
	const Sprite * const cur_sprite = sprite(table, index);
	
	const Uint8 *data = cur_sprite->data;
	const Uint8 * const data_ul = data + cur_sprite->size;
	
	const unsigned int width = cur_sprite->width;
	unsigned int x_offset = 0;
	
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	for (; data < data_ul; ++data)
	{
		switch (*data)
		{
		case 255:  // transparent pixels
			data++;  // next byte tells how many
			pixels += *data;
			x_offset += *data;
			break;
			
		case 254:  // next pixel row
			pixels += width - x_offset;
			x_offset = width;
			break;
			
		case 253:  // 1 transparent pixel
			pixels++;
			x_offset++;
			break;
			
		default:  // set a pixel
			if (pixels >= pixels_ul)
				return;
			if (pixels >= pixels_ll)
				*pixels = black ? 0x00 : ((*pixels & 0xf0) | ((*pixels & 0x0f) / 2));
			
			pixels++;
			x_offset++;
			break;
		}
		if (x_offset >= width)
		{
			pixels += surface->pitch - x_offset;
			x_offset = 0;
		}
	}
}

void JE_loadCompShapes(Sprite2_array *sprite2s, char s)
{
	free_sprite2s(sprite2s);

	char filename[11];
	snprintf(filename, sizeof filename, "newsh%c.shp", tolower(s));
	
	File file = dataFileOpen(filename, "rb");
	if (file.error)
	{
		logFatal("Failed to open file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	sprite2s->size = fileGetLength(&file);
	
	JE_loadCompShapesB(sprite2s, &file);
	TRACE(trace_sheet_loaded(sprite2s->data, s));

	if (file.error)
	{
		logFatal("Failed to read from file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	fileClose(&file);
}

void JE_loadCompShapesB(Sprite2_array *sprite2s, File *file)
{
	assert(sprite2s->data == NULL);

	sprite2s->data = malloc(sprite2s->size);
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_sheet_loaded(sprite2s->data);
#endif
	fileReadExactly(file, sprite2s->data, sprite2s->size);
}

void free_sprite2s(Sprite2_array *sprite2s)
{
#if defined(__FGX__) && defined(TYR_CARD)
	fgx_card_sheet_freed(sprite2s->data);
#endif
	free(sprite2s->data);
	sprite2s->data = NULL;

	sprite2s->size = 0;
}

// does not clip on left or right edges of surface
void blit_sprite2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2", surface, sprite2s.data, index, x, y, 12, 14, 0));
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);
	
	for (; *data != 0x0f; ++data)
	{
		pixels += *data & 0x0f;                   // second nibble: transparent pixel count
		unsigned int count = (*data & 0xf0) >> 4; // first nibble: opaque pixel count
		
		if (count == 0) // move to next pixel row
		{
			pixels += VGAScreen->pitch - 12;
		}
		else
		{
			while (count--)
			{
				++data;
				
				if (pixels >= pixels_ul)
					return;
				if (pixels >= pixels_ll)
					*pixels = *data;
				
				++pixels;
			}
		}
	}
}

#if !(defined(__FGX__) && defined(TYR_CARD))  /* the card draws these */
void blit_sprite2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2", surface, sprite2s.data, index, x, y, 12, 14, 0));
	assert(surface->format->BitsPerPixel == 8);

	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);

	for (; *data != 0x0f; ++data)
	{
		if (y >= surface->h)
			return;

		Uint8 skip_count = *data & 0x0f;
		Uint8 fill_count = (*data >> 4) & 0x0f;

		x += skip_count;

		if (fill_count == 0) // move to next pixel row
		{
			y += 1;
			x -= 12;
		}
		else if (y >= 0)
		{
			Uint8 *const pixel_row = (Uint8 *)surface->pixels + (y * surface->pitch);
			do
			{
				++data;

				if (x >= 0 && x < surface->pitch)
					pixel_row[x] = *data;
				x += 1;
			} while (--fill_count);
		}
		else
		{
			data += fill_count;
			x += fill_count;
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite2_blend(SDL_Surface *surface,  int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2blend", surface, sprite2s.data, index, x, y, 12, 14, 0));
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);
	
	for (; *data != 0x0f; ++data)
	{
		pixels += *data & 0x0f;                   // second nibble: transparent pixel count
		unsigned int count = (*data & 0xf0) >> 4; // first nibble: opaque pixel count
		
		if (count == 0) // move to next pixel row
		{
			pixels += VGAScreen->pitch - 12;
		}
		else
		{
			while (count--)
			{
				++data;
				
				if (pixels >= pixels_ul)
					return;
				if (pixels >= pixels_ll)
					*pixels = (((*data & 0x0f) + (*pixels & 0x0f)) / 2) | (*data & 0xf0);
				
				++pixels;
			}
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2dark", surface, sprite2s.data, index, x, y, 12, 14, 0));
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);
	
	for (; *data != 0x0f; ++data)
	{
		pixels += *data & 0x0f;                   // second nibble: transparent pixel count
		unsigned int count = (*data & 0xf0) >> 4; // first nibble: opaque pixel count
		
		if (count == 0) // move to next pixel row
		{
			pixels += VGAScreen->pitch - 12;
		}
		else
		{
			while (count--)
			{
				++data;
				
				if (pixels >= pixels_ul)
					return;
				if (pixels >= pixels_ll)
					*pixels = ((*pixels & 0x0f) / 2) + (*pixels & 0xf0);
				
				++pixels;
			}
		}
	}
}

// does not clip on left or right edges of surface
void blit_sprite2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2filter", surface, sprite2s.data, index, x, y, 12, 14, filter));
	assert(surface->format->BitsPerPixel == 8);
	Uint8 *             pixels =    (Uint8 *)surface->pixels + (y * surface->pitch) + x;
	const Uint8 * const pixels_ll = (Uint8 *)surface->pixels,  // lower limit
	            * const pixels_ul = (Uint8 *)surface->pixels + (surface->h * surface->pitch);  // upper limit
	
	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);
	
	for (; *data != 0x0f; ++data)
	{
		pixels += *data & 0x0f;                   // second nibble: transparent pixel count
		unsigned int count = (*data & 0xf0) >> 4; // first nibble: opaque pixel count
		
		if (count == 0) // move to next pixel row
		{
			pixels += VGAScreen->pitch - 12;
		}
		else
		{
			while (count--)
			{
				++data;
				
				if (pixels >= pixels_ul)
					return;
				if (pixels >= pixels_ll)
					*pixels = filter | (*data & 0x0f);
				
				++pixels;
			}
		}
	}
}

void blit_sprite2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("s2filter", surface, sprite2s.data, index, x, y, 12, 14, filter));
	assert(surface->format->BitsPerPixel == 8);

	const Uint8 *data = sprite2s.data + SDL_SwapLE16(((Uint16 *)sprite2s.data)[index - 1]);

	for (; *data != 0x0f; ++data)
	{
		if (y >= surface->h)
			return;

		Uint8 skip_count = *data & 0x0f;
		Uint8 fill_count = (*data >> 4) & 0x0f;

		x += skip_count;

		if (fill_count == 0) // move to next pixel row
		{
			y += 1;
			x -= 12;
		}
		else if (y >= 0)
		{
			Uint8 *const pixel_row = (Uint8 *)surface->pixels + (y * surface->pitch);
			do
			{
				++data;

				if (x >= 0 && x < surface->pitch)
					pixel_row[x] = filter | (*data & 0x0f);;
				x += 1;
			} while (--fill_count);
		}
		else
		{
			data += fill_count;
			x += fill_count;
		}
	}
}

#endif

// does not clip on left or right edges of surface
void blit_sprite2x2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2", surface, sprite2s.data, index, x, y, 24, 28, 0); trace_depth++);
	blit_sprite2(surface, x,      y,      sprite2s, index);
	blit_sprite2(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2(surface, x + 12, y + 14, sprite2s, index + 20);
	TRACE(trace_depth--);
}

#if !(defined(__FGX__) && defined(TYR_CARD))  /* the card draws these */
void blit_sprite2x2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2", surface, sprite2s.data, index, x, y, 24, 28, 0); trace_depth++);
	blit_sprite2_clip(surface, x,      y,      sprite2s, index);
	blit_sprite2_clip(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_clip(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_clip(surface, x + 12, y + 14, sprite2s, index + 20);
	TRACE(trace_depth--);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2blend", surface, sprite2s.data, index, x, y, 24, 28, 0); trace_depth++);
	blit_sprite2_blend(surface, x,      y,      sprite2s, index);
	blit_sprite2_blend(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_blend(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_blend(surface, x + 12, y + 14, sprite2s, index + 20);
	TRACE(trace_depth--);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2dark", surface, sprite2s.data, index, x, y, 24, 28, 0); trace_depth++);
	blit_sprite2_darken(surface, x,      y,      sprite2s, index);
	blit_sprite2_darken(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_darken(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_darken(surface, x + 12, y + 14, sprite2s, index + 20);
	TRACE(trace_depth--);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2filter", surface, sprite2s.data, index, x, y, 24, 28, filter); trace_depth++);
	blit_sprite2_filter(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter(surface, x + 12, y + 14, sprite2s, index + 20, filter);
	TRACE(trace_depth--);
}

void blit_sprite2x2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
#if defined(__FGX__) && defined(TYR_NODRAW) && !defined(TYR_CARD)
	return;  /* FGX timing: Phase 0 B.3's headless tick -- pixels only, no state */
#endif
	TRACE(trace_spr2("x2filter", surface, sprite2s.data, index, x, y, 24, 28, filter); trace_depth++);
	blit_sprite2_filter_clip(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter_clip(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter_clip(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter_clip(surface, x + 12, y + 14, sprite2s, index + 20, filter);
	TRACE(trace_depth--);
}

#endif

void JE_loadMainShapeTables(const char *filename)
{
	enum { SHP_NUM = 12 };
	
	File file = dataFileOpen(filename, "rb");
	if (file.error)
	{
		logFatal("Failed to open file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	long positions[SHP_NUM + 1];

	Uint16 count = fileReadU16(&file);
	assert(count == SHP_NUM);
	count = MIN(count, SHP_NUM);

	for (size_t i = 0; i < count; ++i)
		positions[i] = fileReadU32(&file);

	long fileLength = fileGetLength(&file);
	for (size_t i = count; i < COUNTOF(positions); ++i)
		positions[i] = fileLength;
	
	size_t i;

	// fonts, interface, option sprites
	for (i = 0; i < 7; i++)
	{
		fileSetPosition(&file, positions[i]);

		load_sprites(i, &file);
	}
	
	// player shot sprites
	spriteSheet8.size = positions[i + 1] - positions[i];
	JE_loadCompShapesB(&spriteSheet8, &file);
	TRACE(trace_sheet_loaded(spriteSheet8.data, '8'));
	i++;
	
	// player ship sprites
	spriteSheet9.size = positions[i + 1] - positions[i];
	JE_loadCompShapesB(&spriteSheet9, &file);
	TRACE(trace_sheet_loaded(spriteSheet9.data, '9'));
	i++;
	
	// power-up sprites
	spriteSheet10.size = positions[i + 1] - positions[i];
	JE_loadCompShapesB(&spriteSheet10, &file);
	TRACE(trace_sheet_loaded(spriteSheet10.data, 'A'));
	i++;
	
	// coins, datacubes, etc sprites
	spriteSheet11.size = positions[i + 1] - positions[i];
	JE_loadCompShapesB(&spriteSheet11, &file);
	TRACE(trace_sheet_loaded(spriteSheet11.data, 'B'));
	i++;
	
	// more player shot sprites
	spriteSheet12.size = positions[i + 1] - positions[i];
	JE_loadCompShapesB(&spriteSheet12, &file);
	TRACE(trace_sheet_loaded(spriteSheet12.data, 'C'));

	if (file.error)
	{
		logFatal("Failed to read from file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	fileClose(&file);
}

void free_main_shape_tables(void)
{
	for (uint i = 0; i < COUNTOF(sprite_table); ++i)
		free_sprites(i);
	
	free_sprite2s(&spriteSheet8);
	free_sprite2s(&spriteSheet9);
	free_sprite2s(&spriteSheet10);
	free_sprite2s(&spriteSheet11);
	free_sprite2s(&spriteSheet12);
}

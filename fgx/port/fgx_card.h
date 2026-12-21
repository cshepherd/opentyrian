/* FGX: the game's sprites as the card's (fgx_card.c, -DTYR_CARD). */
#ifndef FGX_CARD_H
#define FGX_CARD_H
#ifdef TYR_CARD
#include "SDL.h"
#include "sprite.h"

void fgx_card_init(void);
void fgx_card_close(void);
void fgx_card_frame(void);
void fgx_card_palette_changed(void);
void fgx_card_sheet_loaded(const Uint8 *data);
void fgx_card_sheet_freed(const Uint8 *data);
void fgx_card_shapes_loaded(unsigned table);
void fgx_card_sprite2(SDL_Surface *surface, int x, int y, const Uint8 *data, unsigned index, unsigned mode, bool twobytwo);
void fgx_card_shape(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, unsigned mode);

extern unsigned long fgx_card_regbytes, fgx_card_tilebytes;
extern unsigned fgx_card_ndesc, fgx_card_uploads;
extern unsigned fgx_card_pflines, fgx_card_pftiles;

extern bool fgx_card_on;
extern const Uint8 *fgxc_data;
extern Uint16 *fgxc_tiles;
extern unsigned fgxc_slots, fgxc_n;
extern char *fgxc_p;
extern int fc_x, fc_y, fc_t, fc_m;
extern SDL_Surface *game_screen;

/* The entry below fgxc_p: x, y (moved to the middle of the card's picture),
 * fc_t (tile | show), fc_m (size | mode << 8). */
#define FGX_CARD_PUT() \
	__asm("LDA fgxc_p", "SEC", "SBC #8", "STA fgxc_p", "STA _fcc_fpr0", \
	    "LDA fgxc_p+2", "STA _fcc_fpr0+2", \
	    "LDA fc_x", "CLC", "ADC #164", "STA [_fcc_fpr0]", \
	    "LDY #2", "LDA fc_y", "CLC", "ADC #88", "STA [_fcc_fpr0],Y", \
	    "LDY #4", "LDA fc_t", "STA [_fcc_fpr0],Y", \
	    "LDY #6", "LDA fc_m", "STA [_fcc_fpr0],Y")

/* A sprite2 draw: in place when its sheet is the last one and its pattern
 * is on the card, else by fgx_card_sprite2(). */
#define FGX_CARD_S2(surf, x, y, d, idx, mode, two) do { \
	unsigned fgxc_slot_ = (idx) * 2 + (two), fgxc_t_; \
	if (fgx_card_on && (surf) == game_screen && (d) == fgxc_data && (idx) != 0 && \
	    fgxc_slot_ < fgxc_slots && (fgxc_t_ = fgxc_tiles[fgxc_slot_]) != 0 && fgxc_n < 256) { \
		fgxc_n++; fc_x = (x); fc_y = (y); fc_t = fgxc_t_ | 0x8000; \
		fc_m = ((two) ? 5 : 0) | ((mode) << 8); \
		FGX_CARD_PUT(); \
	} else \
		fgx_card_sprite2(surf, x, y, d, idx, mode, two); \
	} while (0)

/* Card sprite modes (descriptor byte 7). */
#define FGX_COVER   0
#define FGX_SHADOW  1
#define FGX_AVERAGE 2
#define FGX_RECOLOUR(filter) (((filter) & 0xF0) | 3)
#endif
#endif

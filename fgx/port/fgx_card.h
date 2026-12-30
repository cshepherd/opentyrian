/* FGX: the game's sprites as the card's (fgx_card.c, -DTYR_CARD). */
#ifndef FGX_CARD_H
#define FGX_CARD_H
#ifdef TYR_CARD
#include "SDL.h"
#include "sprite.h"
#include "fgx_page.h"

void fgx_card_init(void);
void fgx_card_close(void);
void fgx_card_frame(void);
/* fgx_card_frame() for a level's tick, which may be too late to be shown */
void fgx_card_tick(void);
extern bool fgx_card_late;          /* -F: a late tick is made up for */
extern unsigned fgx_card_skip;      /*   and at most one in so many not shown; 0: none */
extern unsigned fgx_card_skipped;   /* so many were */
void fgx_card_palette_changed(void);
void fgx_card_sheet_loaded(const Uint8 *data);
void fgx_card_sheet_freed(const Uint8 *data);
void fgx_card_shapes_loaded(unsigned table);
void fgx_card_sprite2(SDL_Surface *surface, int x, int y, const Uint8 *data, unsigned index, unsigned mode, bool twobytwo);
/* sheet s's tiles, two to a sprite (12x14, 2x2), and how many; NULL: none */
Uint16 *fgx_card_sheet(Sprite2_array s, unsigned *slots);
/* whether what tyrian2.c noted of the sheets still holds */
extern bool fgx_ed_valid;
void fgx_card_shape(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, unsigned mode);
/* player i's cash in decimal, made again only when it changes */
const char *fgx_card_cash(unsigned i, unsigned long cash);
bool fgx_card_replay(SDL_Surface *surface, int x, int y, const char *s, unsigned how);
/* n sprites the full table has no room for */
void fgx_card_full(unsigned n);
void fgx_card_record(void);
bool fgx_card_text(SDL_Surface *surface, int x, int y, const char *s, unsigned hue, int value);
bool fgx_card_fill(SDL_Surface *surface, const SDL_Rect *rect, int color);
bool fgx_card_bar(SDL_Surface *surface, int x, int y, int w, int h, int col, bool whole);
void fgx_card_dirty(SDL_Surface *surface, int x, int y, int w, int h);
void fgx_card_gauge(SDL_Surface *surface, int x, int y, int w, int h);
void fgx_card_showvga(void);
/* before a fade: what it fades is on the card */
void fgx_card_fade(void);
void trace_ended(void);           /* fgx_trace.c: TYR_TIMES */
bool trace_virtual(void);          /* fgx_trace.c: TYR_DEMO or TYR_KEYS */
void fgx_card_palette_now(void);
Uint16 *fgx_card_colours(void);
void fgx_card_colours_now(void);
/* a level is being loaded: what is drawn until fgx_card_level() is a picture */
void fgx_card_level_over(void);
/* pictures that move, made by the card */
bool fgx_card_slide_start(const Uint8 *pic);
void fgx_card_slide(int how, int z);
void fgx_card_slide_end(void);
bool fgx_card_float_start(int x, unsigned table, unsigned index);
void fgx_card_float(int y, int moved);
void fgx_card_float_end(void);
void fgx_card_keep(void);
void fgx_card_again(void);
void fgx_card_map(int layer, const Uint8 *map, int width, int rows, Uint8 *const *ref);
void fgx_card_level(void);
bool fgx_card_cells(int set, Uint16 shape[3][128], Uint8 *ref[3][128]);
void fgx_card_bg(int layer, const char *at, const char *base, unsigned rowbytes, int x, int y, bool blend);
void fgx_card_filter(int hue, int brightness);
/* the smoothies, where the game has them (backgrnd.c); the hue is 0-15 */
#define FGX_FX_LAVA  1
#define FGX_FX_WATER 2
#define FGX_FX_ICE   3
void fgx_card_fx(int kind, int hue);
bool fgx_card_stars(int move);
void fgx_card_stars_sync(void);
extern bool fgxc_stars_kept;
void fgx_card_particles(int n);

extern unsigned long fgx_card_regbytes, fgx_card_tilebytes;
extern unsigned fgx_card_ndesc, fgx_card_uploads;
extern unsigned fgx_card_pflines, fgx_card_pftiles;

extern bool fgx_card_on;
extern bool fgxc_level;            /* on, and what goes to game_screen is a level's */
extern const Uint8 *fgxc_data;
extern Uint16 *fgxc_tiles;
extern unsigned fgxc_slots, fgxc_n;
extern char *fgxc_p;
extern int fc_x, fc_y, fc_t, fc_m;
extern int fgxc_show;
extern SDL_Surface *game_screen, *VGAScreenSeg;

/* The table is in bank 0, in room main() has on its stack for it, and entries
 * go below one another, the way a stack grows: so one is written by pointing
 * the stack pointer at the last and pushing mode and size, tile, y and x, 16
 * clocks where storing through a pointer took 50.  An interrupt meanwhile
 * pushes below the last entry, where nothing is yet; FGX_CARD_BELOW bytes are
 * kept under the table for one that comes when it is full (the kernel's own
 * margin is 128, FCC_STK_FLOOR_MARGIN).  `; fccstk away' and `back' tell
 * stack_check.py that what is pushed between them is not the frame's. */
#define FGX_CARD_BELOW 256
#define FGX_CARD_ROOM  (FGX_CARD_BELOW + 256 * 8)
extern char *fgx_card_room;         /* main()'s, FGX_CARD_ROOM bytes */

/* The entry below fgxc_p: x, y (moved to the middle of the card's picture),
 * fc_t (tile | show), fc_m (size | mode << 8). */
#define FGX_CARD_PUT() \
	__asm("LDA fc_x", "CLC", "ADC #136", "TAX", \
	    "LDA fc_y", "CLC", "ADC #80", "TAY", \
	    "TSC", "STA _fcc_fpr0", "LDA fgxc_p", "DEC", "TCS ; fccstk away", \
	    "LDA fc_m", "PHA", "LDA fc_t", "PHA", "PHY", "PHX", \
	    "TSC", "INC", "STA fgxc_p", "LDA _fcc_fpr0", "TCS ; fccstk back")

/* Something drew on a surface itself. */
#define FGX_TOUCH(s, x, y, w, h) do { if (fgxp_tracking) fgx_touch(s, x, y, w, h); } while (0)
/* A drawing of vga256d.c's: on the list, and that is all; or go on. */
#define FGX_LIST(kind, s, x, y, w, h, a) do { \
	if (fgxp_listing && (s) == VGAScreenSeg && fgx_page_list(kind, x, y, w, h, NULL, a, 0)) return; \
	if (fgxp_tracking) fgx_touch(s, x, y, w, h); } while (0)

/* Card sprite modes (descriptor byte 7). */
#define FGX_COVER   0
#define FGX_SHADOW  1
#define FGX_AVERAGE 2
#define FGX_RECOLOUR(filter) (((filter) & 0xF0) | 3)
#else
#define FGX_TOUCH(s, x, y, w, h) do { } while (0)
#define FGX_LIST(kind, s, x, y, w, h, a) do { } while (0)
#endif
#endif

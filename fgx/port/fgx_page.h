/* FGX: whole pictures (fgx_page.c, -DTYR_CARD). */
#ifndef FGX_PAGE_H
#define FGX_PAGE_H
#include "SDL.h"
#include "palette.h"
#include "sprite.h"

extern bool fgxp_tracking, fgxp_listing;
extern unsigned fgxp_copies;
extern long fgxp_at;
extern unsigned fgxp_bytes;
void fgx_page_start(void);
/* before it is written to, or read */
void fgx_touch(SDL_Surface *surface, int x, int y, int w, int h);
bool fgx_page_copy(void *to, const void *from, unsigned n);
unsigned fgx_page_send(char *sent, long at);
void fgx_page_is_sent(char *sent);
void fgx_page_check(const char *sent);

/* a drawing for the list, or false: it is to be made at once */
bool fgx_page_list(int kind, int x, int y, int w, int h, const Uint8 *p, int a, int b);
void fgx_page_flush(void);
void fgx_page_forget(void);

#define FGXP_COPY  0
#define FGXP_HV    1
#define FGXP_CLAMP 2
#define FGXP_DARK  3
#define FGXP_BLACK 4
#define FGXP_BLEND 5
#define FGXP_CLAMPBLEND 6
#define FGXP_FILL  7
#define FGXP_RECT  8
#define FGXP_SHADE 9
#define FGXP_BRIGHT 10
#define FGXP_PIX   11
#define FGXP_SPRITE2 12
void fgx_page_draw(SDL_Surface *surface, int x, int y, const Sprite *sp, int how, int hue, int value);
void fgx_page_blit(SDL_Surface *surface, int x, int y, unsigned table, unsigned index, int how, int hue, int value);
void fgx_page_fill(Uint8 *to, int w, int h, int color);
void fgx_page_cross(Uint8 *pixels, int x, int y, int color);
void fgx_unpcx(Uint8 *to, const Uint8 *from, unsigned size);
bool fgx_fade_start(const SDL_Color *from, const SDL_Color *to, const SDL_Color *solid, int steps, unsigned first, unsigned last);
void fgx_fade_step(Uint16 *pal, unsigned first, unsigned last);
#endif

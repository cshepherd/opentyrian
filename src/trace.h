/* fgx Phase 0 instrumentation. Compiled only with -DTYR_TRACE (make TRACE=1). */
#ifndef TRACE_H
#define TRACE_H

/* TRACE() hooks log draws; TRACE_CTL() hooks run the demo and mark frames.
   TYR_TIMING (the FGX build, fgx/port/fgx_trace.c) compiles only the second. */
#if defined(TYR_TRACE) || defined(TYR_TIMING)
#include "SDL.h"

extern int trace_fading;     /* in a fade: trace_key waits */
extern int trace_depth;      /* >0 while inside a composite blit */
extern int trace_autodemo;   /* TYR_DEMO=n: play demo n from the title screen, then exit */

void trace_init(void);
void trace_frame(int ingame);
void trace_spr(const char *kind, SDL_Surface *s, int table, unsigned idx, int x, int y, int w, int h, int mod);
void trace_spr2(const char *kind, SDL_Surface *s, const void *sheetdata, unsigned idx, int x, int y, int w, int h, int mod);
void trace_sheet_loaded(const void *sheetdata, char which);
void trace_ev(const char *fmt, ...);
void trace_dump_level(void);
void trace_demo_ended(void);
int  trace_demo_number(void);
int  trace_key(void);        /* TYR_KEYS: the scancode to give now, or 0 */
void trace_pics_end(void);
#include <stdbool.h>
#ifdef TYR_CARD
void trace_from(void);      /* what a tick's time goes to (fgx_trace.c) */
void trace_to(int k);
#else
#define trace_from()
#define trace_to(k)
#endif
bool trace_pilot(void);     /* trace_pilot.c: the network game's tests */
int  trace_pilot_key(bool *down);
bool trace_pilot_tick(void);

#define TRACE_CTL(stmt) do { stmt; } while (0)
#ifdef TYR_TRACE
#define TRACE(stmt) do { stmt; } while (0)
#else
#define TRACE(stmt) do { } while (0)
#endif
#else
#define TRACE(stmt) do { } while (0)
#define TRACE_CTL(stmt) do { } while (0)
#endif

#endif

/* A player for the network game's tests, for both of its ends: TYR_PILOT=seed
 * flies at random, holds the fire button down, and in the menus takes what is
 * selected.  Unlike a demo or TYR_KEYS it plays on the real clock, because the
 * other end has one too.  Its random numbers are its own, so the game's are left
 * alone.  TYR_STOP=n ends the program after n ticks of play, and TYR_ARMOR=1
 * repairs both ships every tick, to get to the end of a level.
 *
 * TYR_ASK=n:keys,n:keys...: at the n'th tick these keys are pressed one after
 * the other: P the pause, X Esc, U D up and down, E Enter, S the three that skip
 * the level, _ none for a second.
 * So 60:P_P,200:XUE pauses for a second, and later quits the level. */
#if defined(TYR_TRACE) || defined(TYR_TIMING)
#include "trace.h"
#include "keyboard.h"
#include "network.h"
#include "player.h"

#include "SDL.h"
#include <stdlib.h>

static unsigned long pilot_ticks, pilot_stop;
static Uint32 last_play;       /* when the last tick of play was */

static const char *ask;        /* what is left of TYR_ASK */
static unsigned long ask_tick;
static bool asking;            /* its keys' turn: ask is at the next */

static void next_ask(void)
{
	asking = false;
	ask_tick = 0;
	if (ask == NULL || *ask == '\0')
		return;
	ask_tick = strtoul(ask, (char **)&ask, 10);
	if (*ask == ':')
		++ask;
}

bool trace_pilot(void)
{
	static int is = -1;

	if (is < 0)
	{
		is = getenv("TYR_PILOT") != NULL;
		pilot_stop = getenv("TYR_STOP") != NULL ? strtoul(getenv("TYR_STOP"), NULL, 10) : 0;
		ask = getenv("TYR_ASK");
		next_ask();
	}
	return is;
}

static unsigned pilot_random(void)
{
	static unsigned long s;

	if (s == 0)
		s = strtoul(getenv("TYR_PILOT"), NULL, 10) * 2 + 1;
	s = (s * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
	return (unsigned)(s >> 16);
}

/* The next change of a key, 0 when there is none now. */
int trace_pilot_key(bool *down)
{
	static const int way[5] = { 0, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT };
	static int held;               /* the way it flies */
	static int asked;              /* the key asked for that is down */
	static bool fire, enter;
	static Uint32 turn, press, again;
	const Uint32 now = SDL_GetTicks();
	/* not for long after a tick: a way pressed in a menu is another line of it */
	const bool play = pilot_ticks != 0 && now - last_play < 250;
	int k;

	*down = false;
	if (ask_tick != 0 && pilot_ticks >= ask_tick && !asking)
	{
		asking = true;
		again = now;
	}
	if (asking)
	{
		static const int skip[3] = { SDL_SCANCODE_F2, SDL_SCANCODE_F6, SDL_SCANCODE_F7 };
		static int skips;          /* 1 to 3: its next to go down; 4 to 6: up */

		if ((Sint32)(now - again) < 0)
			return 0;
		if (skips != 0)
		{
			k = skip[(skips - 1) % 3];
			*down = skips <= 3;
			if (skips == 3)
				again = now + 150;
			skips = skips == 6 ? 0 : skips + 1;
			return k;
		}
		again = now + 300;
		if (asked != 0)
		{
			k = asked;
			asked = 0;
			return k;
		}
		switch (*ask != '\0' ? *ask++ : ' ')
		{
		case 'P': asked = SDL_SCANCODE_P; break;
		case 'X': asked = SDL_SCANCODE_ESCAPE; break;
		case 'U': asked = SDL_SCANCODE_UP; break;
		case 'D': asked = SDL_SCANCODE_DOWN; break;
		case 'E': asked = SDL_SCANCODE_RETURN; break;
		case '_': again = now + 1000; break;
		case 'S': again = now; skips = 1; return trace_pilot_key(down);
		default: next_ask(); break;
		}
		if (asked != 0)
			again = now + 150;
		*down = asked != 0;
		return asked;
	}
	if (enter)
	{
		enter = false;
		return SDL_SCANCODE_RETURN;
	}
	if (!play)
	{
		if (held != 0)
		{
			k = held;
			held = 0;
			return k;
		}
		if (fire)
		{
			fire = false;
			press = now + 700;
			return SDL_SCANCODE_SPACE;
		}
		if ((Sint32)(now - press) < 0)
			return 0;
		press = now + 700;
		enter = true;
		*down = true;
		return SDL_SCANCODE_RETURN;
	}
	if (!fire)
	{
		fire = true;
		*down = true;
		return SDL_SCANCODE_SPACE;
	}
	if ((Sint32)(now - turn) < 0)
		return 0;
	if (held != 0)
	{
		k = held;
		held = 0;
		return k;
	}
	turn = now + 100 + pilot_random() % 400;
	held = way[pilot_random() % 5];
	*down = held != 0;
	return held;
}

/* After a tick of play; true when the last one asked for is over.  The other
 * end may be behind and ask again for what was lost on the way. */
bool trace_pilot_tick(void)
{
	Uint32 from;

	static int repair = -1;

	last_play = SDL_GetTicks();
	if (!trace_pilot())
		return false;
	if (repair < 0)
		repair = getenv("TYR_ARMOR") != NULL;
	if (repair)
	{
		player[0].armor = 28;
		player[1].armor = 28;
	}
	if (++pilot_ticks != pilot_stop)
		return false;
#ifdef WITH_NETWORK
	from = SDL_GetTicks();
	while (isNetworkGame && SDL_GetTicks() - from < 3000)
		network_check();
#else
	(void)from;
#endif
	return true;
}
#else
typedef int trace_pilot_unused;
#endif

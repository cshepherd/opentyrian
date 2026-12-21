/* FGX: src/joystick.c for a machine with no SDL joysticks.
 *
 * fgx_sdl.c's SDL_NumJoysticks() is 0, so on FGX src/joystick.c only ever
 * runs its zero-joystick paths, and the rest (axis and hat handling,
 * assignment parsing and saving, about 12 KB of 65816 code) is dead weight
 * in a binary that has to fit eight 64 KB segments.  This file keeps the
 * header's API and the zero-joystick behaviour exactly; every function that
 * takes a joystick index is reachable only for j < joysticks, which is never,
 * and returns a neutral value.  The desktop build still uses src/joystick.c.
 */
#include "joystick.h"

#include "logging.h"

#include <string.h>

int joystick_repeat_delay = 300; // milliseconds, repeat delay for buttons
bool joydown = false;            // any joystick buttons down, updated by poll_joysticks()
bool ignore_joystick = false;

int joysticks = 0;
Joystick *joystick = NULL;

int joystick_axis_reduce(int j, int value) { (void)j; (void)value; return 0; }
bool joystick_analog_angle(int j, float *angle) { (void)j; (void)angle; return false; }

void poll_joystick(int j) { (void)j; }

void poll_joysticks(void)
{
	joydown = false;
}

// sends SDL KEYDOWN and KEYUP events for a key (as src/joystick.c)
void push_key(SDL_Scancode key)
{
	SDL_Event e;

	memset(&e.key.keysym, 0, sizeof(e.key.keysym));

	e.key.keysym.scancode = key;
	e.key.state = SDL_RELEASED;

	e.type = SDL_KEYDOWN;
	SDL_PushEvent(&e);

	e.type = SDL_KEYUP;
	SDL_PushEvent(&e);
}

void push_joysticks_as_keyboard(void)
{
	poll_joysticks();
}

void init_joysticks(void)
{
	if (ignore_joystick)
		return;

	if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) != 0)
	{
		logWarn("Failed to initialize SDL joystick: %s", SDL_GetError());
		ignore_joystick = true;
		return;
	}

	SDL_JoystickEventState(SDL_IGNORE);

	joysticks = 0;
	joystick = NULL;

	logInfo("No joysticks detected.");
}

void deinit_joysticks(void)
{
	if (ignore_joystick)
		return;

	SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}

void reset_joystick_assignments(int j) { (void)j; }
bool load_joystick_assignments(Config *config, int j) { (void)config; (void)j; return false; }
bool save_joystick_assignments(Config *config, int j) { (void)config; (void)j; return true; }

void joystick_assignments_to_string(char *buffer, size_t buffer_len, const Joystick_assignment *assignments)
{
	(void)assignments;
	if (buffer_len > 0)
		buffer[0] = '\0';
}

bool detect_joystick_assignment(int j, Joystick_assignment *assignment)
{
	(void)j; (void)assignment;
	return false;
}

// compares relevant parts of joystick assignments for equality (as src/joystick.c)
bool joystick_assignment_cmp(const Joystick_assignment *a, const Joystick_assignment *b)
{
	if (a->type == b->type)
	{
		switch (a->type)
		{
		case NONE:
			return true;
		case AXIS:
			return (a->num == b->num) &&
			       (a->negative_axis == b->negative_axis);
		case BUTTON:
			return (a->num == b->num);
		case HAT:
			return (a->num == b->num) &&
			       (a->x_axis == b->x_axis) &&
			       (a->negative_axis == b->negative_axis);
		}
	}

	return false;
}

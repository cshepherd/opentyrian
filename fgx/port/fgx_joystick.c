/* FGX: src/joystick.c for the SNES MAX, a slot card with two SNES pads.
 *
 * The header's API, but a pad is always eight buttons and a cross, so there
 * are no axes or hats to read, calibrate or parse: the cross is the
 * directions, and each action has up to two buttons, which the game's
 * Joystick menu changes and the configuration file keeps.  src/joystick.c is
 * 12 KB of 65816 code, more than there is room for.
 *
 * The card, in slot n: a write to $C080 + n * $10 takes both pads' buttons;
 * then sixteen times a read there has pad 1's next one in bit 7 and pad 2's in
 * bit 6, 0 when it is down, and a write to the address after it moves on.
 * They come B Y Select Start Up Down Left Right A X L R, and four that are
 * always up.
 *
 * There is no way to ask what card a slot has, so the slot is the player's to
 * give (--snes-max), and no slot is touched without it. */
#include "joystick.h"

#include "config.h"

#include "keyboard.h"
#include "logging.h"
#include "nortsong.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int joystick_repeat_delay = 300; // milliseconds, repeat delay for buttons
bool joydown = false;            // any joystick buttons down, updated by poll_joysticks()
bool ignore_joystick = false;

int joysticks = 0;
Joystick *joystick = NULL;

int fgx_pad_slot;                /* --snes-max */
unsigned int fgx_pad[2];         /* what is down, as PAD_ below */
extern int __asm_w0, __asm_w1;

#define PADS 2
#define BUTTONS 8
#define PAD_UP    0x0800
#define PAD_RIGHT 0x0100
#define PAD_DOWN  0x0400
#define PAD_LEFT  0x0200

/* a button's number in an assignment: its bit, name */
static const unsigned int button_bit[BUTTONS] = {
	0x8000, 0x4000, 0x0080, 0x0040, 0x0020, 0x0010, 0x2000, 0x1000 };
static const char button_name[BUTTONS][7] = {
	"B", "Y", "A", "X", "L", "R", "Select", "Start" };
static const char action_name[6][16] = {
	"fire", "change fire", "left sidekick", "right sidekick", "menu", "pause" };
static const unsigned int direction_bit[4] = { PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT };

static unsigned int pad_raw;     /* pad 1, before it is found impossible */

/* The last four are never down on a pad, nor are opposite directions. */
static bool possible(unsigned int p)
{
	return (p & 0x000F) == 0 &&
	       (p & (PAD_UP | PAD_DOWN)) != (PAD_UP | PAD_DOWN) &&
	       (p & (PAD_LEFT | PAD_RIGHT)) != (PAD_LEFT | PAD_RIGHT);
}

static void read_pads(void)
{
	__asm_w0 = fgx_pad_slot << 4;
	/* _fcc_fpr0: pad 1, pad 2.  X: the slot; Y: how many more. */
	__asm("LDX __asm_w0", "LDY #16",
	    "SEP #$20", "MX %10",
	    "STAL $E0C080,X",
	    "@pd_l",
	    "LDAL $E0C080,X",
	    "ASL", "ROL _fcc_fpr0", "ROL _fcc_fpr0+1",
	    "ASL", "ROL _fcc_fpr0+2", "ROL _fcc_fpr0+3",
	    "STAL $E0C081,X",
	    "DEY", "BNE @pd_l",
	    "REP #$20", "MX %00",
	    "LDA _fcc_fpr0", "EOR #$FFFF", "STA fgx_pad",
	    "LDA _fcc_fpr0+2", "EOR #$FFFF", "STA fgx_pad+2");
	pad_raw = fgx_pad[0];
	if (!possible(fgx_pad[0]))
		fgx_pad[0] = 0;
	if (!possible(fgx_pad[1]))
		fgx_pad[1] = 0;
}

/* Is there a pad to read?  A slot set to the IIgs's own port in the Control
 * Panel, not to "Your Card", does not reach its card: a read is whatever was
 * on the bus last, which would play the game by itself.  Asked before the
 * card is taken from the console (fgx_video.c). */
bool fgx_pads_there(void)
{
	unsigned int n, p;

	if (ignore_joystick || fgx_pad_slot == 0)
		return true;

	__asm("SEP #$20", "LDAL $E0C02D", "STA __asm_w0", "REP #$20");
	if (!(__asm_w0 & (1 << fgx_pad_slot)))
	{
		logError("Slot %d is set to the IIgs's own port: choose Your Card for it in the Control Panel.", fgx_pad_slot);
		return false;
	}
	for (n = 0; n < 60; n++)
	{
		read_pads();
		p = pad_raw;
		if (!possible(p))
		{
			logError("There is no SNES MAX with a pad in slot %d.", fgx_pad_slot);
			return false;
		}
		SDL_Delay(1);
	}
	return true;
}

int joystick_axis_reduce(int j, int value) { (void)j; (void)value; return 0; }
bool joystick_analog_angle(int j, float *angle) { (void)j; (void)angle; return false; }

static void update(int j, unsigned int down)
{
	Joystick *const js = &joystick[j];
	const bool repeat = js->joystick_delay < SDL_GetTicks();
	unsigned int d, i;
	bool old;

	js->input_pressed = false;
	for (d = 0; d < 4; d++)
	{
		old = js->direction[d];
		js->direction[d] = (down & direction_bit[d]) != 0;
		joydown |= js->direction[d];
		js->direction_pressed[d] = js->direction[d] && (!old || repeat);
		js->input_pressed |= js->direction_pressed[d];
	}
	for (d = 0; d < 6; d++)
	{
		const Joystick_assignment *const a = js->assignment[4 + d];

		old = js->action[d];
		js->action[d] = false;
		for (i = 0; i < 2; i++)
			if (a[i].type == BUTTON && (down & button_bit[a[i].num]))
				js->action[d] = true;
		joydown |= js->action[d];
		js->action_pressed[d] = js->action[d] && (!old || repeat);
		js->input_pressed |= js->action_pressed[d];
	}
	/* In a menu Start is yes as fire is, and Select no as change fire is. */
	js->confirm = js->action[0] || js->action[5];
	js->cancel = js->action[1] || js->action[4];

	if (js->input_pressed)
		js->joystick_delay = SDL_GetTicks() + joystick_repeat_delay;
}

// updates joystick state
void poll_joystick(int j)
{
	if (j >= joysticks)
		return;
	read_pads();
	update(j, fgx_pad[j]);
}

// updates all joystick states
void poll_joysticks(void)
{
	joydown = false;

	if (joysticks == 0)
		return;
	read_pads();
	update(0, fgx_pad[0]);
	update(1, fgx_pad[1]);
}

// sends SDL KEYDOWN and KEYUP events for a key (as src/joystick.c)
void push_key(SDL_Scancode key)
{
	SDL_Event e;

	memset(&e, 0, sizeof(e));

	e.key.keysym.scancode = key;
	e.key.state = SDL_RELEASED;

	e.type = SDL_KEYDOWN;
	SDL_PushEvent(&e);

	e.type = SDL_KEYUP;
	SDL_PushEvent(&e);
}

// helps us be lazy by pretending joysticks are a keyboard (useful for menus)
void push_joysticks_as_keyboard(void)
{
	static const SDL_Scancode direction[4] = { SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT };
	int j;
	unsigned int d;

	poll_joysticks();

	for (j = 0; j < joysticks; j++)
	{
		if (!joystick[j].input_pressed)
			continue;

		if (joystick[j].confirm)
			push_key(SDL_SCANCODE_RETURN);
		if (joystick[j].cancel)
			push_key(SDL_SCANCODE_ESCAPE);

		for (d = 0; d < 4; d++)
			if (joystick[j].direction_pressed[d])
				push_key(direction[d]);
	}
}

void init_joysticks(void)
{
	int j;

	if (ignore_joystick || fgx_pad_slot == 0)
		return;

	joystick = calloc(PADS, sizeof(*joystick));
	if (joystick == NULL)
		return;
	joysticks = PADS;
	for (j = 0; j < PADS; j++)
		if (!load_joystick_assignments(&opentyrian_config, j))
			reset_joystick_assignments(j);
	logInfo("SNES MAX in slot %d.", fgx_pad_slot);
}

void deinit_joysticks(void)
{
	int j;

	for (j = 0; j < joysticks; j++)
		save_joystick_assignments(&opentyrian_config, j);
	joysticks = 0;
}

void reset_joystick_assignments(int j)
{
	/* fire B or A, change fire Y or X, the sidekicks L and R, menu Select,
	 * pause Start */
	static const signed char button[6][2] = {
		{ 0, 2 }, { 1, 3 }, { 4, -1 }, { 5, -1 }, { 6, -1 }, { 7, -1 } };
	unsigned int a, i;

	memset(joystick[j].assignment, 0, sizeof(joystick[j].assignment));
	for (a = 0; a < 6; a++)
		for (i = 0; i < 2; i++)
			if (button[a][i] >= 0)
			{
				joystick[j].assignment[4 + a][i].type = BUTTON;
				joystick[j].assignment[4 + a][i].num = button[a][i];
			}
	joystick[j].analog = false;
	joystick[j].sensitivity = 5;
	joystick[j].threshold = 5;
}

static const char *pad_name(int j) { return j == 0 ? "SNES MAX 1" : "SNES MAX 2"; }

bool load_joystick_assignments(Config *config, int j)
{
	ConfigSection *section = config_find_section(config, "joystick", pad_name(j));
	unsigned int a, i, b;
	const char *value;

	if (section == NULL)
		return false;
	reset_joystick_assignments(j);
	for (a = 0; a < 6; a++)
	{
		/* "B+A"; an empty one is an action with no button */
		if (!config_get_string_option(section, action_name[a], &value))
			continue;
		for (i = 0; i < 2; i++)
		{
			joystick[j].assignment[4 + a][i].type = NONE;
			for (b = 0; b < BUTTONS; b++)
			{
				const size_t n = strlen(button_name[b]);

				if (strncmp(value, button_name[b], n) == 0 && (value[n] == '\0' || value[n] == '+'))
				{
					joystick[j].assignment[4 + a][i].type = BUTTON;
					joystick[j].assignment[4 + a][i].num = b;
					value += n + (value[n] == '+');
					break;
				}
			}
		}
	}
	return true;
}

bool save_joystick_assignments(Config *config, int j)
{
	ConfigSection *section = config_find_or_add_section(config, "joystick", pad_name(j));
	unsigned int a;
	char text[16];

	if (section == NULL)
		return false;
	for (a = 0; a < 6; a++)
	{
		joystick_assignments_to_string(text, sizeof(text), joystick[j].assignment[4 + a]);
		config_set_string_option(section, action_name[a], text);
	}
	return true;
}

void joystick_assignments_to_string(char *buffer, size_t buffer_len, const Joystick_assignment *assignments)
{
	unsigned int i;

	(void)buffer_len;            /* two names and a + are 14 at most */
	buffer[0] = '\0';
	for (i = 0; i < 2; i++)
		if (assignments[i].type == BUTTON)
		{
			if (buffer[0] != '\0')
				strcat(buffer, "+");
			strcat(buffer, button_name[assignments[i].num]);
		}
}

/* The next button pressed; false if a key was, or the cross. */
bool detect_joystick_assignment(int j, Joystick_assignment *assignment)
{
	unsigned int old, now, b;

	read_pads();
	old = fgx_pad[j];
	for (;;)
	{
		setFrameCount(1);
		delayUntilElapsed();
		handleSdlEvents();
		if (hasInput(INPUT_NO_MOTION))
			return false;
		read_pads();
		now = fgx_pad[j] & ~old;
		old = fgx_pad[j];
		for (b = 0; b < BUTTONS; b++)
			if (now & button_bit[b])
			{
				memset(assignment, 0, sizeof(*assignment));
				assignment->type = BUTTON;
				assignment->num = b;
				return true;
			}
		if (now != 0)
			return false;
	}
}

// compares relevant parts of joystick assignments for equality
bool joystick_assignment_cmp(const Joystick_assignment *a, const Joystick_assignment *b)
{
	return a->type == b->type && (a->type == NONE || a->num == b->num);
}

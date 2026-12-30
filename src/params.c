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
#include "params.h"

#include "arg_parse.h"
#include "demo.h"
#include "file.h"
#include "joystick.h"
#include "logging.h"
#include "loudness.h"
#include "network.h"
#include "opentyr.h"
#include "xmas.h"

#include <assert.h>
#include <ctype.h>
#include <stdint.h>
#include <string.h>

#ifdef __FGX__
extern int fgx_pad_slot;       /* fgx_joystick.c */
extern bool fgx_card_late;     /* fgx_card.c */
extern unsigned fgx_card_skip;
#endif

JE_boolean richMode = false, constantPlay = false, constantDie = false;

/* YKS: Note: LOOT cheat had non letters removed. */
const char pars[][9] = {
	"LOOT", "RECORD", "NOJOY", "CONSTANT", "DEATH", "NOSOUND", "NOXMAS", "YESXMAS"
};

void JE_paramCheck(int argc, char *argv[])
{
	const Options options[] =
	{
		{ 'h', 'h', "help",              false },
		
		{ 's', 's', "no-sound",          false },
		{ 'j', 'j', "no-joystick",       false },
#ifdef __FGX__
		{ 'S', 'S', "snes-max",          true },
#ifdef TYR_CARD
		{ 'F', 'F', "frame-skip",        true },
#endif
#endif
		{ 'x', 'x', "no-xmas",           false },
		
		{ 't', 't', "data",              true },
		
		{ 'n', 'n', "net",               true },
		{ 256, 0,   "net-player-name",   true }, // TODO: no short codes because there should
		{ 257, 0,   "net-player-number", true }, //       be a menu for entering these in the future
		{ 'p', 'p', "net-port",          true },
		{ 'd', 'd', "net-delay",         true },
		
		{ 'X', 'X', "xmas",              false },
		{ 'c', 'c', "constant",          false },
		{ 'k', 'k', "death",             false },
		{ 'r', 'r', "record",            false },
		{ 'l', 'l', "loot",              false },
		
		{ 0, 0, NULL, false }
	};
	
	Option option;
	
	for (; ; )
	{
		option = parse_args(argc, (const char **)argv, options);
		
		if (option.value == NOT_OPTION)
			break;
		
		switch (option.value)
		{
		case INVALID_OPTION:
		case AMBIGUOUS_OPTION:
		case OPTION_MISSING_ARG:
			logError("Try '%s --help' for more information.", argv[0]);
			exit(EXIT_FAILURE);
			break;
			
		case 'h':
			logInfo("Usage: %s [OPTION...]", argv[0]);
			logInfo("%s", "");
			logInfo("Options:");
			logInfo("  -h, --help                   Show help about options");
			logInfo("  -s, --no-sound               Disable audio");
			logInfo("  -j, --no-joystick            Disable joystick/gamepad input");
#ifdef __FGX__
			logInfo("  -S, --snes-max=SLOT          Play with the SNES MAX card in slot SLOT");
#ifdef TYR_CARD
			logInfo("  -F, --frame-skip=N           Where a level is late, make up for it afterwards and");
			logInfo("                               leave out up to one picture in N (2 to 9; 0: none)");
#endif
#endif
			logInfo("  -x, --no-xmas                Disable Christmas mode");
			logInfo("  -t, --data=DIR               Set Tyrian data directory");
			logInfo("  -n, --net=HOST[:PORT]        Start a networked game");
			logInfo("  --net-player-name=NAME       Set local player name in a networked game");
			logInfo("  --net-player-number=NUMBER   Set local player number in a networked game");
			logInfo("                               (1 or 2)");
			logInfo("  -p, --net-port=PORT          Set local port to bind (default is 1333)");
			logInfo("  -d, --net-delay=FRAMES       Set lag-compensation delay (default is 1)");
			exit(EXIT_SUCCESS);
			break;
			
		case 's':
			// Disables sound/music usage
			audio_disabled = true;
			break;
			
		case 'j':
			// Disables joystick detection
			ignore_joystick = true;
			break;
			
#ifdef __FGX__
		case 'S':
			/* Its slot is not looked for: a write there could be anything to
			 * another card, and in slot 3 it would be to the A2FPGA. */
			fgx_pad_slot = atoi(option.arg);
			if (fgx_pad_slot < 1 || fgx_pad_slot > 7 || fgx_pad_slot == 3)
			{
				logError("%s: the SNES MAX's slot is 1 to 7, and not 3, the A2FPGA card's", argv[0]);
				exit(EXIT_FAILURE);
			}
			break;

#ifdef TYR_CARD
		case 'F':
			fgx_card_late = true;
			fgx_card_skip = option.arg[0] - '0';
			if (fgx_card_skip == 1 || fgx_card_skip > 9 || option.arg[1] != '\0')
			{
				logError("%s: --frame-skip is 2 to 9, one picture in so many, or 0", argv[0]);
				exit(EXIT_FAILURE);
			}
			break;
#endif
#endif

		case 'x':
			xmas = false;
			break;
			
		// set custom Tyrian data directory
		case 't':
			customDataDirPath = option.arg;
			break;
			
		case 'n':
			isNetworkGame = true;
			
			intptr_t temp = (intptr_t)strchr(option.arg, ':');
			if (temp)
			{
				temp -= (intptr_t)option.arg;
				
				int temp_port = atoi(&option.arg[temp + 1]);
				if (temp_port > 0 && temp_port < 49152)
					network_opponent_port = temp_port;
				else
				{
					logError("%s: invalid network port number", argv[0]);
					exit(EXIT_FAILURE);
				}
				
				network_opponent_host = malloc(temp + 1);
				SDL_strlcpy(network_opponent_host, option.arg, temp + 1);
			}
			else
			{
				network_opponent_host = malloc(strlen(option.arg) + 1);
				strcpy(network_opponent_host, option.arg);
			}
			break;
			
		case 256: // --net-player-name
			network_player_name = malloc(strlen(option.arg) + 1);
			strcpy(network_player_name, option.arg);
			break;
			
		case 257: // --net-player-number
		{
			int temp = atoi(option.arg);
			if (temp >= 1 && temp <= 2)
				thisPlayerNum = temp;
			else
			{
				logError("%s: invalid network player number", argv[0]);
				exit(EXIT_FAILURE);
			}
			break;
		}
		case 'p':
		{
			int temp = atoi(option.arg);
			if (temp > 0 && temp < 49152)
				network_player_port = temp;
			else
			{
				logError("%s: invalid network port number", argv[0]);
				exit(EXIT_FAILURE);
			}
			break;
		}
		case 'd':
		{
			int temp;
			if (sscanf(option.arg, "%d", &temp) == 1)
				network_delay = 1 + temp;
			else
			{
				logError("%s: invalid network delay value", argv[0]);
				exit(EXIT_FAILURE);
			}
			break;
		}
		case 'X':
			xmas = true;
			break;
			
		case 'c':
			/* Constant play for testing purposes (C key activates invincibility)
			   This might be useful for publishers to see everything - especially
			   those who can't play it */
			constantPlay = true;
			break;
			
		case 'k':
			constantDie = true;
			break;
			
		case 'r':
			recordDemo = true;
			break;
			
		case 'l':
			// Gives you mucho bucks
			richMode = true;
			break;
			
		default:
			assert(false);
			break;
		}
	}
	
	if (isNetworkGame && thisPlayerNum == 0)
	{
		logError("%s: a networked game needs --net-player-number=1 or 2", argv[0]);
		exit(EXIT_FAILURE);
	}

	// legacy parameter support
	for (int i = option.argn; i < argc; ++i)
	{
		for (uint j = 0; j < strlen(argv[i]); ++j)
			argv[i][j] = toupper(argv[i][j]);
		
		for (uint j = 0; j < COUNTOF(pars); ++j)
		{
			if (strcmp(argv[i], pars[j]) == 0)
			{
				switch (j)
				{
				case 0:
					richMode = true;
					break;
				case 1:
					recordDemo = true;
					break;
				case 2:
					ignore_joystick = true;
					break;
				case 3:
					constantPlay = true;
					break;
				case 4:
					constantDie = true;
					break;
				case 5:
					audio_disabled = true;
					break;
				case 6:
					xmas = false;
					break;
				case 7:
					xmas = true;
					break;
					
				default:
					assert(false);
					break;
				}
			}
		}
	}
}

/* FGX: the part of SDL2_net that network.c uses, on BSD sockets
 * (fgx/port/fgx_net.c).  Not used by the desktop build, except by the network
 * test's end of it (fgx/harness/net/). */
#ifndef FGX_SDL_NET_H
#define FGX_SDL_NET_H
#include "SDL.h"

typedef struct { Uint32 host; Uint16 port; } IPaddress;   /* both in network order */

typedef struct
{
	int channel;
	Uint8 *data;
	int len, maxlen, status;
	IPaddress address;
} UDPpacket;

typedef struct fgx_udp *UDPsocket;

int SDLNet_Init(void);
void SDLNet_Quit(void);
const char *SDLNet_GetError(void);
int SDLNet_ResolveHost(IPaddress *address, const char *host, Uint16 port);
UDPsocket SDLNet_UDP_Open(Uint16 port);
int SDLNet_UDP_Bind(UDPsocket sock, int channel, const IPaddress *address);
int SDLNet_UDP_Send(UDPsocket sock, int channel, UDPpacket *packet);
int SDLNet_UDP_Recv(UDPsocket sock, UDPpacket *packet);
UDPpacket *SDLNet_AllocPacket(int size);
void SDLNet_FreePacket(UDPpacket *packet);

/* Big-endian, at any address. */
#define SDLNet_Read16(p) \
	((Uint16)(((Uint16)((const Uint8 *)(p))[0] << 8) | ((const Uint8 *)(p))[1]))
#define SDLNet_Write16(v, p) \
	do { \
		Uint8 *net_at = (Uint8 *)(p); \
		Uint16 net_v = (Uint16)(v); \
		net_at[0] = (Uint8)(net_v >> 8); \
		net_at[1] = (Uint8)net_v; \
	} while (0)

#endif

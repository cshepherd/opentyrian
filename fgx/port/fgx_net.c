/* FGX: SDL2_net's UDP, as much as network.c uses, on BSD sockets.
 *
 * One socket and one opponent, so channel 0 is a connect(2): the stack then
 * keeps the route, finds the socket at once and passes nothing on from anyone
 * else.  A connected socket is also told that nobody listens at the other end
 * yet (ECONNREFUSED), in either player's next call.  That, and no room for a
 * packet now, are a lost packet, which network.c sends again. */
#ifdef WITH_NETWORK
#include "SDL_net.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct fgx_udp { int fd; IPaddress peer; };

static struct fgx_udp udp = { -1 };
static const char *what = "";

int SDLNet_Init(void) { return 0; }
void SDLNet_Quit(void)
{
	if (udp.fd >= 0)
		close(udp.fd);
	udp.fd = -1;
	udp.peer.port = 0;
}

const char *SDLNet_GetError(void) { return what; }

static void name(struct sockaddr_in *sin, Uint32 host, Uint16 port)
{
	memset(sin, 0, sizeof(*sin));
	sin->sin_family = AF_INET;
	sin->sin_addr.s_addr = host;
	sin->sin_port = port;
}

int SDLNet_ResolveHost(IPaddress *address, const char *host, Uint16 port)
{
	struct hostent *h;
	unsigned char *a = (unsigned char *)&address->host;

	address->port = htons(port);
	address->host = 0;
	if (host == NULL)
		return 0;
	address->host = inet_addr((char *)host);
	if (address->host != (Uint32)0xFFFFFFFFUL)
		return 0;
	h = gethostbyname((char *)host);
	if (h == NULL || h->h_addrtype != AF_INET)
	{
		what = "no such host";
		return -1;
	}
	memcpy(a, h->h_addr, 4);
	return 0;
}

UDPsocket SDLNet_UDP_Open(Uint16 port)
{
	struct sockaddr_in sin;

	udp.fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (udp.fd < 0)
	{
		what = strerror(errno);
		return NULL;
	}
	name(&sin, 0, htons(port));
	if (bind(udp.fd, (struct sockaddr *)&sin, sizeof(sin)) < 0)
	{
		what = strerror(errno);
		SDLNet_Quit();
		return NULL;
	}
	return &udp;
}

int SDLNet_UDP_Bind(UDPsocket sock, int channel, const IPaddress *address)
{
	struct sockaddr_in sin;

	name(&sin, address->host, address->port);
	if (connect(sock->fd, (struct sockaddr *)&sin, sizeof(sin)) < 0)
	{
		what = strerror(errno);
		return -1;
	}
	sock->peer = *address;
	return channel;
}

/* The errors that are only a packet lost. */
static bool lost(void)
{
	return errno == ECONNREFUSED || errno == ENOBUFS || errno == EWOULDBLOCK ||
	       errno == EHOSTDOWN || errno == EHOSTUNREACH || errno == EINTR;
}

#ifdef SO_DIRECT
/* FGX: an Uthernet II can take this socket's packets past the network stack,
 * whose code costs an accelerated IIgs 30 ms a tick, most of it in cache misses.
 * It wants the opponent's Ethernet address first, which the first packets bring;
 * on another card, or an FGX before it, all goes on as it did. */
static void go_direct(int fd)
{
	static bool settled = false;
	static unsigned sent = 0;
	int on = 1;

	if (settled || (++sent & 7) != 0)
		return;
	settled = setsockopt(fd, SOL_SOCKET, SO_DIRECT, (char *)&on, sizeof(on)) == 0 ||
	          errno != EWOULDBLOCK;
}
#else
#define go_direct(fd)
#endif

int SDLNet_UDP_Send(UDPsocket sock, int channel, UDPpacket *packet)
{
	go_direct(sock->fd);

	int n = send(sock->fd, (char *)packet->data, packet->len, MSG_DONTWAIT);

	(void)channel;
	/* that may have been the news of an earlier packet, and this one unsent */
	if (n < 0 && errno == ECONNREFUSED)
		n = send(sock->fd, (char *)packet->data, packet->len, MSG_DONTWAIT);
	packet->status = n;
	if (n >= 0 || lost())
		return 1;
	what = strerror(errno);
	return 0;
}

int SDLNet_UDP_Recv(UDPsocket sock, UDPpacket *packet)
{
	int n = recv(sock->fd, (char *)packet->data, packet->maxlen, MSG_DONTWAIT);

	if (n < 0)
	{
		if (lost())
			return 0;
		what = strerror(errno);
		return -1;
	}
	packet->channel = sock->peer.port != 0 ? 0 : -1;   /* no opponent yet: from anyone */
	packet->len = packet->status = n;
	packet->address = sock->peer;
	return 1;
}

/* network.c takes and gives back two or three packets a tick, all of one size:
 * they are kept, not freed.  It holds at most 16 in each of its five queues. */
struct room { UDPpacket p; struct room *next; };
static struct room *spare;

UDPpacket *SDLNet_AllocPacket(int size)
{
	struct room *r = spare;

	if (r != NULL && r->p.maxlen >= size)
		spare = r->next;
	else
	{
		r = malloc(sizeof(*r) + size);
		if (r == NULL)
		{
			what = "out of memory";
			return NULL;
		}
		r->p.data = (Uint8 *)(r + 1);
		r->p.maxlen = size;
	}
	r->p.len = r->p.status = 0;
	r->p.channel = -1;
	return &r->p;
}

void SDLNet_FreePacket(UDPpacket *packet)
{
	struct room *r = (struct room *)packet;

	if (packet == NULL)
		return;
	r->next = spare;
	spare = r;
}
#else
typedef int fgx_net_unused;
#endif

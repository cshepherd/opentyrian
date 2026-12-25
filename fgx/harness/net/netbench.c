/* netbench MODE N HOST PORT: MODE 0 the stack, 1 SO_DIRECT.  N datagrams out,
 * N empty receives, then N echoes of 1 to 600 bytes, compared. */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int errno;
long ticks();
static char out[700], in[700];
int main(int argc, char **argv)
{
	struct sockaddr_in to;
	int s, i, k, r, len, n = atoi(argv[2]), bad = 0, lost = 0, unsent = 0, stray = 0, on = 1;
	int want = atoi(argv[1]);
	long t, w, worst;

	setbuf(stdout, (char *)0);
	s = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&to, 0, sizeof to);
	to.sin_family = AF_INET;
	to.sin_port = htons(atoi(argv[4]));
	to.sin_addr.s_addr = inet_addr(argv[3]);
	if (want) {
		r = setsockopt(s, SOL_SOCKET, SO_DIRECT, (char *)&on, sizeof on);
		printf("unconnected: %d errno %d\n", r, errno);
	}
	connect(s, (struct sockaddr *)&to, sizeof to);
	if (want) {
		r = setsockopt(s, SOL_SOCKET, SO_DIRECT, (char *)&on, sizeof on);
		printf("before ARP: %d errno %d\n", r, errno);
	}
	send(s, "x", 1, 0);
	sleep(1);
	while (recv(s, in, 700, MSG_DONTWAIT) > 0)
		;
	if (want) {
		r = setsockopt(s, SOL_SOCKET, SO_DIRECT, (char *)&on, sizeof on);
		printf("after: %d errno %d\n", r, r < 0 ? errno : 0);
	}
	memset(out, 'N', sizeof out);        /* no echo for these */
	t = ticks();
	for (i = 0; i < n; i++)
		if (send(s, out, 28, MSG_DONTWAIT) != 28)
			bad++;
	t = ticks() - t;
	printf("%d sends: %ld ticks, %d failed\n", n, t, bad);
	sleep(1);
	t = ticks();
	for (i = 0; i < n; i++)
		if ((r = recv(s, in, 256, MSG_DONTWAIT)) >= 0 || errno != EWOULDBLOCK)
			stray++;
	t = ticks() - t;
	printf("%d empty recvs: %ld ticks, %d strange\n", n, t, stray);
	bad = stray = 0;
	worst = 0;
	t = ticks();
	for (i = 0; i < n; i++) {
		len = i % 3 == 0 ? 28 : 1 + (unsigned)(i * 37U) % 600;
		for (k = 0; k < len; k++)
			out[k] = (char)(i + k * 7 | 1);
		out[0] = 'E';
		if (len > 2) { out[1] = i; out[2] = i >> 8; }
		if ((r = send(s, out, len, MSG_DONTWAIT)) != len) { if (unsent++ < 3) printf("send %d: %d errno %d\n", len, r, errno); continue; }
		w = ticks();
		while ((r = recv(s, in, 700, MSG_DONTWAIT)) < 0 && errno == EWOULDBLOCK && ticks() - w < 30)
			;
		w = ticks() - w;
		if (w > worst) worst = w;
		if (r < 0) { lost++; if (errno != EWOULDBLOCK) stray++; continue; }
		if (r != len || memcmp(in, out, len) != 0) {
			if (bad < 4) printf("echo %d: %d of %d, %02x %02x %02x\n", i, r, len, in[0] & 255, in[1] & 255, in[2] & 255);
			bad++;
			while (recv(s, in, 700, MSG_DONTWAIT) > 0)
				;
		}
	}
	t = ticks() - t;
	printf("%d echoes: %ld ticks, %d bad, %d unsent, %d lost, %d errors, worst wait %ld\n", n, t, bad, unsent, lost, stray, worst);
	return 0;
}

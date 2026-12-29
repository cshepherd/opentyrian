"""netswitch.py PORT [options]: the wire between MAMEs, and from them to this machine.

Each MAME (mame-netwire's module, FGX_NETSWITCH=PORT) sends its Ethernet frames
here as datagrams on 127.0.0.1.  The switch passes them on by address, answers
ARP, ping and DHCP as 10.0.2.2 (the card in slot n is 10.0.2.(10+n)), and carries UDP and TCP to 10.0.2.2:p to
127.0.0.1:p.  TCP only from their side: a connection they make is one made here.
What a machine sends from port q comes here from port q + --shift, so the
program at this end can be told where to send:

    IIgs:      --net 10.0.2.2:1334            (its own port is 1333)
    desktop:   --net 127.0.0.1:2333 --net-port 1334

--delay MS and --jitter MS hold back and --loss PERCENT drops the game's packets,
each way.  --noise HZ sends every MAME, in turn, a ping, a datagram for a port
nobody has and a broadcast.  --lan KIND:HZ sends them what any house's network
carries and no program here wants: arp (who has an address that is another's), udp
(a small broadcast), big (one of 1,000 bytes), group (to a multicast address), or
mix, all four in turn.  --echo PORT gives back at that port what begins with
an E.  --log FILE: a line a packet of theirs: time, way, length, first four bytes."""
import argparse, heapq, random, select, signal, socket, struct, sys, time

a = argparse.ArgumentParser()
a.add_argument('port', type=int)
a.add_argument('--shift', type=int, default=1000)
a.add_argument('--delay', type=float, default=0)
a.add_argument('--jitter', type=float, default=0)
a.add_argument('--loss', type=float, default=0)
a.add_argument('--seed', type=int, default=1)
a.add_argument('--noise', type=float, default=0)
a.add_argument('--lan', default='')
a.add_argument('--echo', type=int, default=0)
a.add_argument('--log')
o = a.parse_args()
rnd = random.Random(o.seed)
HOST, HMAC = bytes([10, 0, 2, 2]), bytes([2, 0, 0, 0, 0, 2])
wire = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
wire.bind(('127.0.0.1', o.port))
ends, addrs = {}, {}         # MAC -> MAME; MAC -> its IP address
nat = {}                     # (MAC, guest port) -> socket
back = {}                    # fileno -> (socket, MAC, guest port)
held, n = [], 0
log = open(o.log, 'w', buffering=1) if o.log else None
count = {'out': 0, 'in': 0, 'lost': 0}


def cksum(b):
    if len(b) & 1:
        b += b'\0'
    s = sum(struct.unpack('>%dH' % (len(b) // 2), b))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF


def ip(src, dst, proto, body):
    h = struct.pack('>BBHHHBBH4s4s', 0x45, 0, 20 + len(body), 0, 0, 64, proto, 0, src, dst)
    return h[:10] + struct.pack('>H', cksum(h)) + h[12:] + body


def udp(src, dst, sp, dp, data):
    ln = 8 + len(data)
    c = cksum(src + dst + struct.pack('>BBH', 0, 17, ln) + struct.pack('>HHHH', sp, dp, ln, 0) + data) or 0xFFFF
    return ip(src, dst, 17, struct.pack('>HHHH', sp, dp, ln, c) + data)


def frame(mac, kind, body):
    if mac in ends:
        wire.sendto(mac + HMAC + struct.pack('>H', kind) + body, ends[mac])


def later(way, data, act):
    """The game's packets go through here."""
    global n
    drop = rnd.random() * 100 < o.loss
    if log:
        log.write('%.4f %s %d %s%s\n' % (time.monotonic(), way, len(data), data[:4].hex(), ' LOST' if drop else ''))
    count[way] += 1
    if drop:
        count['lost'] += 1
        return
    n += 1
    heapq.heappush(held, (time.monotonic() + (o.delay + rnd.random() * o.jitter) / 1000, n, act))


def noise(k):
    for mac in list(ends):
        if mac not in addrs:
            continue
        if k % 3 == 0:
            q = b'\x08\0\0\0' + struct.pack('>HH', 7, k & 0xFFFF) + bytes(range(56))
            frame(mac, 0x800, ip(HOST, addrs[mac], 1, q[:2] + struct.pack('>H', cksum(q)) + q[4:]))
        elif k % 3 == 1:
            frame(mac, 0x800, udp(HOST, addrs[mac], 999, 9, b'nobody has this port' * (1 + k % 40)))
        else:
            wire.sendto(b'\xff' * 6 + HMAC + b'\x08\0' + udp(HOST, b'\xff' * 4, 999, 9, b'to all'), ends[mac])


LAN = 'arp', 'udp', 'big', 'group'


def lan(kind, k):
    if kind == 'mix':
        kind = LAN[k % 4]
    he, all_ = bytes([10, 0, 2, 77]), b'\xff' * 6
    if kind == 'arp':
        f = all_ + HMAC + b'\x08\x06' + b'\0\1\x08\0\6\4\0\1' + HMAC + he + b'\0' * 6 + bytes([10, 0, 2, 100 + k % 100]) + b'\0' * 18
    elif kind == 'group':
        f = b'\1\0\x5e\0\0\xfb' + HMAC + b'\x08\0' + udp(he, bytes([224, 0, 0, 251]), 5353, 5353, b'm' * 150)
    else:
        f = all_ + HMAC + b'\x08\0' + udp(he, bytes([10, 0, 2, 255]), 137, 137, b'n' * (50 if kind == 'udp' else 1000))
    for mac in list(ends):
        wire.sendto(f, ends[mac])
    count['lan'] = count.get('lan', 0) + bool(ends)


def dhcp(mac, m):
    opt, i, kind = {}, 240, 0
    while i < len(m) and m[i] != 255:
        if m[i] == 0:
            i += 1
            continue
        opt[m[i]] = m[i + 2:i + 2 + m[i + 1]]
        i += 2 + m[i + 1]
    kind = opt.get(53, b'\0')[0]
    if kind not in (1, 3):
        return
    ipa = addrs.setdefault(mac, bytes([10, 0, 2, 10 + mac[5]]))
    r = struct.pack('>BBBB4sHH4s4s4s4s16s192s', 2, 1, 6, 0, m[4:8], 0, 0x8000, b'\0' * 4, ipa, HOST, b'\0' * 4, m[28:44], b'')
    r += b'\x63\x82\x53\x63' + bytes([53, 1, 2 if kind == 1 else 5, 54, 4]) + HOST + bytes([1, 4, 255, 255, 255, 0, 3, 4]) + HOST
    r += bytes([51, 4]) + struct.pack('>I', 86400) + b'\xff'
    bc = b'\xff' * 4
    wire.sendto(b'\xff' * 6 + HMAC + b'\x08\x00' + udp(HOST, bc, 67, 68, r), ends[mac])
    print('dhcp: %s is %s' % (mac.hex(':'), socket.inet_ntoa(ipa)), flush=True)


def to_host(mac, src, sp, dp, data):
    k = (mac, sp)
    if k not in nat:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind(('127.0.0.1', sp + o.shift if sp + o.shift < 65536 else 0))
        nat[k] = s
        back[s.fileno()] = (s, mac, sp)
        print('udp: %s:%d is 127.0.0.1:%d' % (socket.inet_ntoa(src), sp, s.getsockname()[1]), flush=True)
    s = nat[k]
    addrs[mac] = src
    later('out', data, lambda: s.sendto(data, ('127.0.0.1', dp)))


def from_mame(f, end):
    if len(f) < 14:
        return
    dst, mac, kind, b = f[:6], f[6:12], f[12:14], f[14:]
    if mac not in ends:
        print('station %s' % mac.hex(':'), flush=True)
    ends[mac] = end
    for m, e in ends.items():
        if m != mac and (dst == m or dst[0] & 1):
            wire.sendto(f, e)
    if dst != HMAC and not dst[0] & 1:
        return
    if kind == b'\x08\x06' and b[6:8] == b'\0\1' and b[24:28] == HOST:
        frame(mac, 0x806, b[:6] + b'\0\2' + HMAC + HOST + b[8:18])
    elif kind == b'\x08\0' and b[9] == 17:
        src, to, q = b[12:16], b[16:20], b[(b[0] & 15) * 4:]
        sp, dp, ln = struct.unpack('>HHH', q[:6])
        if dp == 67:
            dhcp(mac, q[8:ln])
        elif to == HOST:
            to_host(mac, src, sp, dp, q[8:ln])
    elif kind == b'\x08\0' and b[9] == 6 and b[16:20] == HOST:
        from_tcp(mac, b[12:16], b[(b[0] & 15) * 4:struct.unpack('>H', b[2:4])[0]])
    elif kind == b'\x08\0' and b[9] == 1 and b[16:20] == HOST and b[20] == 0:
        global pongs
        pongs += 1
    elif kind == b'\x08\0' and b[9] == 1 and b[16:20] == HOST and b[20] == 8:
        q = b[20:struct.unpack('>H', b[2:4])[0]]
        q = b'\0\0\0\0' + q[4:]
        frame(mac, 0x800, ip(HOST, b[12:16], 1, q[:2] + struct.pack('>H', cksum(q)) + q[4:]))


class Tcp:
    """A connection of theirs, ended here and made again to 127.0.0.1.  Their IP packets are not options' or fragments."""
    all, at = {}, {}

    def __init__(self, mac, src, sp, dp, seq, seg):
        self.mac, self.src, self.sp, self.dp = mac, src, sp, dp
        self.s = socket.create_connection(('127.0.0.1', dp))
        self.got, self.una, self.nxt = seq + 1 & M32, 1000, 1001      # theirs that is here; ours they have; ours sent
        self.mss, self.win, self.buf, self.last, self.eof, self.fin = 536, 0, b'', time.monotonic(), False, False
        o = seg[20:(seg[12] >> 4) * 4]
        while o and o[0]:
            if o[0] == 2:
                self.mss = struct.unpack('>H', o[2:4])[0]
            o = o[1:] if o[0] == 1 else o[o[1]:]
        Tcp.all[mac, sp, dp] = Tcp.at[self.s.fileno()] = self
        self.send(1000, 0x12, b'', b'\x02\x04\x05\xb4')
        self.una = 1001
        print('tcp: %s:%d to port %d' % (socket.inet_ntoa(src), sp, dp), flush=True)

    def send(self, seq, flags, data=b'', opt=b''):
        frame(self.mac, 0x800, ip(HOST, self.src, 6, tcp(HOST, self.src, self.dp, self.sp, seq, self.got, flags, data, opt)))

    def close(self):
        Tcp.all.pop((self.mac, self.sp, self.dp), None)
        Tcp.at.pop(self.s.fileno(), None)
        self.s.close()

    def heard(self, seq, ack, flags, win, data):
        if flags & 4:
            return self.close()
        self.win = win
        n = ack - self.una & M32
        if 0 < n <= len(self.buf) + self.fin:
            self.buf, self.una, self.last = self.buf[n:], ack, time.monotonic()
            if self.nxt - ack & M32 > 1 << 31:
                self.nxt = ack
            if self.fin and not self.buf and ack == self.end + 1 & M32:
                self.fin = 'heard'
        if data or flags & 1:
            if seq == self.got:
                try:
                    self.s.sendall(data)
                except OSError:
                    self.send(self.nxt, 4)
                    return self.close()
                self.got = seq + len(data) + (flags & 1) & M32
                if flags & 1:
                    self.s.shutdown(socket.SHUT_WR)
                    self.done = True
            self.send(self.nxt, 0x10)
        self.push()
        if self.fin == 'heard' and getattr(self, 'done', False):
            self.close()

    def push(self):
        if self.fin == 'heard':
            return
        if self.nxt != self.una and time.monotonic() - self.last > 1:   # it or its answer was lost
            self.nxt, self.last = self.una, time.monotonic()
        while True:
            at = self.nxt - self.una & M32
            d = self.buf[at:at + min(self.mss, max(0, self.win - at))]
            if not d:
                break
            if at == 0:
                self.last = time.monotonic()
            self.send(self.nxt, 0x18, d)
            self.nxt = self.nxt + len(d) & M32
        if self.eof and self.nxt - self.una & M32 == len(self.buf):
            self.fin, self.end = True, self.nxt
            self.send(self.nxt, 0x11)
            self.nxt = self.nxt + 1 & M32

    def read(self):
        try:
            d = self.s.recv(65536)
        except OSError:
            d = b''
        self.buf, self.eof = self.buf + d, not d
        self.push()


M32 = 0xFFFFFFFF


def tcp(src, dst, sp, dp, seq, ack, flags, data=b'', opt=b''):
    h = struct.pack('>HHIIBBHHH', sp, dp, seq, ack, (20 + len(opt)) << 2, flags, 0x4000, 0, 0) + opt + data
    return h[:16] + struct.pack('>H', cksum(src + dst + struct.pack('>BBH', 0, 6, len(h)) + h)) + h[18:]


def from_tcp(mac, src, seg):
    sp, dp, seq, ack, off, flags, win = struct.unpack('>HHIIBBH', seg[:16])
    addrs[mac] = src
    c = Tcp.all.get((mac, sp, dp))
    if flags & 2:
        if c:
            c.close()
        try:
            Tcp(mac, src, sp, dp, seq, seg)
        except OSError:
            frame(mac, 0x800, ip(HOST, src, 6, tcp(HOST, src, dp, sp, 0, seq + 1 & M32, 0x14)))
    elif c:
        c.heard(seq, ack, flags, win, seg[(off >> 4) * 4:])
    elif not flags & 4:
        frame(mac, 0x800, ip(HOST, src, 6, tcp(HOST, src, dp, sp, ack, 0, 4)))


signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
echo = None
if o.echo:
    echo = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    echo.bind(('127.0.0.1', o.echo))
noises, next_noise = 0, time.monotonic()
lans, next_lan = 0, time.monotonic()
pongs = 0
try:
    while True:
        t = max(0, held[0][0] - time.monotonic()) if held else 1
        if o.noise:
            if time.monotonic() >= next_noise:
                noise(noises)
                noises += 1
                next_noise += 1 / o.noise
            t = min(t, max(0, next_noise - time.monotonic()))
        if o.lan:
            if time.monotonic() >= next_lan:
                lan(o.lan.split(':')[0], lans)
                lans += 1
                next_lan = time.monotonic() + 1 / float(o.lan.split(':')[1])
            t = min(t, max(0, next_lan - time.monotonic()))
        for c in list(Tcp.all.values()):
            c.push()
            t = min(t, .2)
        for s in select.select([wire] + ([echo] if echo else []) + [v[0] for v in back.values()]
                               + [c.s for c in Tcp.all.values() if not c.eof and len(c.buf) < 1 << 17], [], [], t)[0]:
            if s.fileno() in Tcp.at:
                Tcp.at[s.fileno()].read()
                continue
            try:
                d, who = s.recvfrom(2048)
            except ConnectionError:
                continue
            if s is echo:
                if d[:1] == b'E':
                    echo.sendto(d, who)
            elif s is wire:
                from_mame(d, who)
            else:
                _, mac, sp = back[s.fileno()]
                later('in', d, lambda d=d, mac=mac, sp=sp, p=who[1]: frame(mac, 0x800, udp(HOST, addrs[mac], p, sp, d)))
        while held and held[0][0] <= time.monotonic():
            heapq.heappop(held)[2]()
finally:
    print(count, '%d noises, %d pings answered' % (noises, pongs), flush=True)

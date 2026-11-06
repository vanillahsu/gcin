"""Damaged packets on the XIM X transport."""
from harness import *
try:
    from Xlib import X, display, protocol, Xatom
except ImportError:
    X = None

OPS = [1, 2, 3, 30, 31, 32, 33, 39, 40, 42, 43, 44, 45, 50, 51, 52, 53, 54, 55, 56, 57, 58, 60, 61, 62, 63, 64, 70, 71, 72, 73, 74, 75, 82, 83, 84, 85, 86, 87]


def hdr(major, minor, body):
    return struct.pack('<BBH', major, minor, (len(body) + 3) // 4) + body + b'\0' * (-len(body) % 4)


XIM_CONNECT = hdr(1, 0, struct.pack('<BBHHH', 0x6c, 0, 0, 1, 0) + b'\0\0')
XIM_OPEN = hdr(30, 0, b'\x05C.UTF8\0\0')


class Transport:
    def __init__(self):
        self.d = display.Display(DISPLAY)
        self.d.set_error_handler(lambda *a, **k: None)
        s = self.d.screen()
        self.w = s.root.create_window(0, 0, 1, 1, 0, s.root_depth)
        prop = s.root.get_full_property(self.d.intern_atom('XIM_SERVERS'), Xatom.ATOM)
        sel = [x for x in (prop.value if prop else []) if 'gcin' in self.d.get_atom_name(x)]
        self.owner = self.d.get_selection_owner(sel[0]) if sel else None
        self.XC = self.d.intern_atom('_XIM_XCONNECT')
        self.PR = self.d.intern_atom('_XIM_PROTOCOL')
        self.comm = None

    def connect(self):
        ev = protocol.event.ClientMessage(window=self.owner, client_type=self.XC, data=(32, [self.w.id, 0, 0, 0, 0]))
        self.owner.send_event(ev)
        self.d.flush()
        end = time.time() + 5
        while time.time() < end:
            while self.d.pending_events():
                e = self.d.next_event()
                if e.type == X.ClientMessage and e.client_type == self.XC:
                    self.comm = self.d.create_resource_object('window', e.data[1][0])
                    return True
            time.sleep(0.02)
        return False

    def send(self, pkt, r):
        pkt = pkt[:60000]
        if len(pkt) <= 20:
            ev = protocol.event.ClientMessage(window=self.comm, client_type=self.PR, data=(8, pkt.ljust(20, b'\0')))
        else:
            a = self.d.intern_atom('_client%d' % r.randrange(1 << 20))
            self.w.change_property(a, Xatom.STRING, 8, pkt)
            ev = protocol.event.ClientMessage(window=self.comm, client_type=self.PR, data=(32, [len(pkt), a, 0, 0, 0]))
        self.comm.send_event(ev)
        self.d.flush()

    def drain(self):
        n = 0
        while self.d.pending_events():
            self.d.next_event()
            n += 1
        return n


def random_packet(r):
    n = r.choice([0, 4, 8, 12, 16, 20, 40, 100, 300])
    body = bytes(r.choice([0, 1, 2, 0xff, 0x7f, 0x80, r.randrange(256)]) for _ in range(n))
    claim = r.choice([None, None, 0, 1, 0xffff, r.randrange(65536)])
    return struct.pack('<BBH', r.choice(OPS), r.choice([0, 0, 1, 255]), (n + 3) // 4 if claim is None else claim) + body


def pad(b):
    return b + b'\0' * (-len(b) % 4)


def attr(r, depth=0):
    i = r.choice([r.randrange(0, 40), r.randrange(0, 40), 0xffff])
    k = r.random()
    if k < .3 and depth < 2:
        v = b''.join(attr(r, depth + 1) for _ in range(r.choice([1, 2, 5, 70])))
    elif k < .6:
        v = struct.pack('<I', r.choice([0, 1, 0x20000f, 0xffffffff]))[:r.choice([0, 1, 2, 3, 4, 4, 4])]
    elif k < .8:
        v = struct.pack('<H', r.choice([0, 1, 5, 2000, 65535])) + bytes(r.choice([0, 8, 40]))
    else:
        v = bytes(r.randrange(256) for _ in range(r.choice([0, 2, 4, 8, 16])))
    ln = r.choice([len(v)] * 6 + [0, 0x7fff, 0xffff, 0x8000])
    return struct.pack('<HH', i, ln & 0xffff) + pad(v[:40000])


def structured_packet(r):
    attrs = lambda: b''.join(attr(r) for _ in range(r.choice([0, 1, 3, 10, 65, 80])))
    strs = lambda: b''.join(bytes([l]) + bytes(l) for l in [r.choice([0, 5, 200]) for _ in range(r.choice([1, 3, 11, 30]))])
    im, ic = r.choice([1, 1, 2, 0]), r.choice([1, 1, 2, 0, 0xffff])
    op = r.choice([38, 39, 40, 42, 44, 50, 54, 56, 58, 60, 61, 62, 64, 70, 73, 82])
    if op == 50:
        a = attrs()
        b = struct.pack('<HH', im, len(a) & 0xffff) + a
    elif op == 54:
        a = attrs()
        b = struct.pack('<HHHH', im, ic, len(a) & 0xffff, 0) + a
    elif op == 56:
        ids = [r.choice([r.randrange(40), 0xffff]) for _ in range(r.choice([0, 1, 4, 63, 64, 65, 300]))]
        a = struct.pack('<%dH' % len(ids), *ids)
        b = struct.pack('<HHH', im, ic, len(a)) + pad(a)
    elif op == 44:
        ids = [r.randrange(40) for _ in range(r.choice([0, 1, 19, 20, 21, 300]))]
        a = struct.pack('<%dH' % len(ids), *ids)
        b = struct.pack('<HH', im, len(a) & 0xffff) + pad(a)
    elif op == 40:
        a = strs()
        b = struct.pack('<HH', im, len(a) & 0xffff) + pad(a)
    elif op == 38:
        a, e = strs(), r.choice([b'', strs()])
        b = struct.pack('<HH', im, len(a) & 0xffff) + pad(a) + struct.pack('<HH', len(e), 0) + pad(e)
    elif op == 60:
        b = struct.pack('<HHHH', im, ic, r.choice([0, 1]), 1) + bytes(r.choice([0, 8, 32, 32, 32]))
    else:
        b = struct.pack('<HHHH', im, ic, r.randrange(65536), r.randrange(65536))
    return struct.pack('<BBH', op, r.choice([0, 0, 1]), r.choice([min((len(b) + 3) // 4, 0xffff)] * 5 + [0xffff, 0])) + pad(b)


class Xim(GcinTest):
    def fuzz(self, make, seed, count):
        if X is None:
            self.skipTest('python3-xlib is not installed')
        with Daemon(env={'LC_ALL': 'C.UTF-8'}) as d:
            time.sleep(1)
            c = Transport()
            self.assertIsNotNone(c.owner, 'no XIM server')
            self.assertTrue(c.connect())
            for p in (XIM_CONNECT, XIM_OPEN):
                c.send(p, random)
                time.sleep(0.2)
            c.drain()
            r = random.Random(seed)
            for i in range(count):
                c.send(make(r), r)
                if i % 20 == 0:
                    c.drain()
                    time.sleep(0.01)
                    self.assertIsNone(d.p.poll(), d.problem())
            time.sleep(1)
            self.assertClean(d)
            # the packets may have closed that connection, so ask on a new one
            c = Transport()
            self.assertTrue(c.connect(), 'the server stopped answering')
            c.send(XIM_CONNECT, r)
            time.sleep(0.5)
            self.assertGreater(c.drain(), 0, 'the server stopped answering')

    def test_random_packets(self):
        self.fuzz(random_packet, 1, scaled(1500))

    def test_structured_packets(self):
        self.fuzz(structured_packet, 2, scaled(1500))

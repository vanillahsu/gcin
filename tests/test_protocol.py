"""Clients that misbehave on the daemon's socket."""
import threading
from harness import *


class Protocol(GcinTest):
    def test_overlong_message(self):
        with Daemon() as d:
            c = Client(d)
            msg = b'#gcin_message' + b'A' * 400 + b' icon text 100\0'
            c.s.sendall(req(MESSAGE) + struct.pack('<h', len(msg)) + msg)
            time.sleep(1)
            self.assertClean(d)

    def test_descriptor_exhaustion(self):
        with Daemon(nofile=48) as d:
            conns = []
            for _ in range(80):
                s = socket.socket(socket.AF_UNIX)
                s.settimeout(0.1)
                try:
                    s.connect(d.sock)
                    conns.append(s)
                except OSError:
                    s.close()
                time.sleep(0.02)
            self.assertClean(d)
            for s in conns:
                s.close()
            time.sleep(2.5)
            Client(d).key(0xffe1)
            self.assertClean(d)

    def test_partial_request_does_not_stall_others(self):
        with Daemon() as d:
            v = Client(d)
            s = socket.socket(socket.AF_UNIX)
            s.connect(d.sock)
            s.sendall(req(PRESS)[:10])
            time.sleep(0.05)
            t = time.time()
            v.key(0xffe1)
            self.assertLess(time.time() - t, 2)

    def test_truncated_request(self):
        with Daemon() as d:
            s = socket.socket(socket.AF_UNIX)
            s.settimeout(3)
            s.connect(d.sock)
            s.sendall(req(PRESS, ord('a'))[:20])
            s.shutdown(socket.SHUT_WR)
            self.assertEqual(s.recv(64), b'')
            self.assertClean(d)

    def test_client_that_never_reads(self):
        with Daemon() as d:
            v = Client(d)
            s = socket.socket(socket.AF_UNIX)
            s.connect(d.sock)
            s.setblocking(False)
            stop = []

            def flood():
                r = req(GET_PREEDIT)
                while not stop:
                    try:
                        s.send(r)
                    except BlockingIOError:
                        time.sleep(0.01)
                    except OSError:
                        return
            threading.Thread(target=flood, daemon=True).start()
            worst = 0
            end = time.time() + 6
            while time.time() < end:
                t = time.time()
                v.key(0xffe1)
                worst = max(worst, time.time() - t)
                time.sleep(0.02)
            stop.append(1)
            self.assertLess(worst, 2)
            self.assertClean(d)

    def test_framing(self):
        with Daemon() as d:
            a = Client(d)
            b = Client(d)
            r = req(PRESS, 0xffe1)
            for cut in (1, 10, 30, 51):
                a.s.sendall(r[:cut])
                b.key(0xffe1)
                time.sleep(0.05)
                a.s.sendall(r[cut:])
                a.recvn(8)
            a.s.sendall(r * 3)
            for _ in range(3):
                a.recvn(8)
            msg = b'#gcin_message icon text 100\0'
            full = req(MESSAGE) + struct.pack('<h', len(msg)) + msg
            for cut in (20, 53, 60):
                a.s.sendall(full[:cut])
                time.sleep(0.05)
                a.s.sendall(full[cut:])
                time.sleep(0.1)
            a.key(0xffe1)
            c = Client(d)
            c.s.sendall(req(MESSAGE) + struct.pack('<h', 600))
            c.s.settimeout(2)
            self.assertEqual(c.s.recv(8), b'')
            e = socket.socket(socket.AF_UNIX)
            e.connect(d.sock)
            e.sendall(r[:20])
            e.close()
            time.sleep(0.1)
            a.key(0xffe1)
            self.assertClean(d)

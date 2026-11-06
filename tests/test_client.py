"""The client library inside an application, with the server in trouble."""
import threading
from harness import *

PROBE = HELPERS + '/client_probe'


class ClientLibrary(GcinTest):
    def probe(self, d, *args, env=None, timeout=60):
        e = dict(d.env(), LD_LIBRARY_PATH=PLAIN_PREFIX + '/lib/gcin', **(env or {}))
        for k in SAN_OPTIONS:
            e.pop(k, None)
        with tempfile.TemporaryFile() as out:   # an auto-started daemon keeps a pipe open
            p = subprocess.run([PROBE] + [str(a) for a in args], env=e, stdout=out, stderr=subprocess.DEVNULL, timeout=timeout)
            out.seek(0)
            return p.returncode, out.read().decode('utf8', 'replace')

    def test_typing(self):
        with Daemon(prefix=PLAIN_PREFIX) as d:
            rc, out = self.probe(d, 'type')
            self.assertIn('text=工程', out)

    def test_stopped_server_does_not_freeze_the_application(self):
        with Daemon(prefix=PLAIN_PREFIX) as d:
            rc, out = self.probe(d, 'stop', d.p.pid)
            first = int(re.search(r'first_key_ms=(\d+)', out).group(1))
            later = int(re.search(r'later_keys_ms=(\d+)', out).group(1))
            self.assertLess(first, 6000)
            self.assertLess(later, 500)
            self.assertIn('text=工程', out, 'reconnects once the server is back')

    def test_killed_server(self):
        with Daemon(prefix=PLAIN_PREFIX) as d:
            rc, out = self.probe(d, 'kill', d.p.pid, env={'GCIN_IM_CLIENT_NO_AUTO_EXEC': '1'})
            self.assertEqual(rc, 0)
            self.assertIn('survived connected=0', out)

    def test_missing_server_leaves_one_process(self):
        # a client compiled for this prefix looks for <prefix>/bin/gcin
        binary = PLAIN_PREFIX + '/bin/gcin'
        os.rename(binary, binary + '.moved')
        try:
            for extra in ({}, {'XDG_SESSION_TYPE': 'wayland'}):
                with self.subTest(str(extra)):
                    d = Daemon(prefix=PLAIN_PREFIX)
                    d.top = tempfile.mkdtemp(prefix='gcin-')
                    d.home, d.runtime = d.top, d.top
                    rc, out = self.probe(d, 'open', env=extra)
                    self.assertEqual(rc, 0, out)
                    self.assertNotIn('copy-of-application', out)
                    self.assertIn('opened', out)
                    shutil.rmtree(d.top, ignore_errors=True)
        finally:
            os.rename(binary + '.moved', binary)



class HostileServer(GcinTest):
    """The client library runs inside applications, so a bad reply must only cost the connection."""

    def serve(self, path, r):
        s = socket.socket(socket.AF_UNIX)
        s.bind(path)
        s.listen(5)
        s.settimeout(1)
        stop = []

        def reply(c):
            k = r.random()
            if k < .15:
                c.sendall(bytes(r.randrange(256) for _ in range(r.randint(1, 64))))
            elif k < .45:
                n = r.choice([0, 1, 5, 100, 1000, 65536, 0x7fffffff, 0xffffffff, 0x80000000])
                body = bytes(r.randrange(256) for _ in range(r.choice([0, 1, 8, 50, 300])))
                c.sendall(struct.pack('<II', r.getrandbits(8), n) + body)
            elif k < .75:   # shaped like a preedit reply
                c.sendall(struct.pack('<i', r.choice([0, 1, 5, 200, 5000, -1, 0x7fffffff])) +
                          b'\xe5' * r.choice([0, 1, 5, 50]) +
                          struct.pack('<i', r.choice([0, 1, 10, 63, 64, 65, 1000, -1, 0x7fffffff])) +
                          bytes(r.choice([0, 8, 16, 800])) +
                          struct.pack('<ii', r.getrandbits(31), r.getrandbits(31)))
            elif k < .9:
                c.sendall(struct.pack('<II', 0, 3) + b'\xff\xfe\xfd')
            else:
                raise OSError

        def run():
            while not stop:
                try:
                    c, _ = s.accept()
                except OSError:
                    continue
                c.settimeout(0.2)
                try:
                    while not stop:
                        try:
                            if not c.recv(4096):
                                break
                        except socket.timeout:
                            pass
                        reply(c)
                except OSError:
                    pass
                c.close()
        t = threading.Thread(target=run, daemon=True)
        t.start()
        return s, stop, t

    def test_bad_replies(self):
        path = HELPERS + '/client_fuzz'
        self.assertTrue(os.path.exists(path))
        for i in range(scaled(8)):
            with self.subTest(seed=i):
                top = tempfile.mkdtemp(prefix='gcin-')
                run = top + '/run'
                os.makedirs(run + '/gcin', mode=0o700)
                os.chmod(run, 0o700)
                sock = '%s/gcin/socket-%s-gcin' % (run, DISPLAY if '.' in DISPLAY else DISPLAY + '.0')
                s, stop, t = self.serve(sock, random.Random(i))
                env = dict(os.environ, HOME=top, XDG_RUNTIME_DIR=run, XDG_SESSION_TYPE='wayland',
                           GCIN_IM_CLIENT_NO_AUTO_EXEC='1', LD_LIBRARY_PATH=ASAN_PREFIX + '/lib/gcin', **SAN_OPTIONS)
                try:
                    p = subprocess.run([path, '5'], env=env, capture_output=True, timeout=170)
                finally:
                    stop.append(1)
                    s.close()
                    t.join(2)
                rep = sanitizer_report(p.stderr.decode('utf8', 'replace'))
                self.assertIsNone(rep)
                self.assertEqual(p.returncode, 0)
                shutil.rmtree(top, ignore_errors=True)

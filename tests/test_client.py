"""The client library inside an application, with the server in trouble."""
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


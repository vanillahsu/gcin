"""Unusual environments."""
from harness import *

MARKER = '/tmp/gcin-test-injected'


class Home(Daemon):
    """A daemon whose home directory has an awkward name."""

    def __init__(self, name):
        super().__init__()
        self.base = '/tmp/' + name
        self.home = self.base + '/h'

    def __exit__(self, *a):
        super().__exit__(*a)
        shutil.rmtree(self.base, ignore_errors=True)


NAMES = ['gcin home', 'gcin;touch ${IFS}/tmp/gcin-test-injected;', 'gcin$(touch ${IFS}/tmp/gcin-test-injected)',
         'gcin`touch ${IFS}/tmp/gcin-test-injected`', 'gcin"q\'uote']


class Environment(GcinTest):
    def tearDown(self):
        if os.path.exists(MARKER):
            os.unlink(MARKER)

    def test_home_names_with_a_table_append(self):
        for name in NAMES:
            with self.subTest(name):
                with Home(name) as d:
                    with open(d.home + '/.gcin/cj.gtab.append', 'w', encoding='utf8') as f:
                        f.write('zzz 測試\n')
                    c = Client(d, timeout=15)
                    c.switch('1')
                    self.assertEqual(c.type('b '), '月')
                    self.assertTrue(os.path.exists(d.home + '/.gcin/cj.gtab.append.gtab'), 'gtab-merge did not run')
                    self.assertFalse(os.path.exists(MARKER), 'the shell ran part of the name')
                    self.assertClean(d)

    def test_home_names_with_tables_to_copy(self):
        for name in NAMES:
            with self.subTest(name):
                def setup(d):
                    os.unlink(d.home + '/.gcin/pho.tab2')
                d = Home(name)
                d.setup = setup
                with d:
                    c = Client(d, timeout=15)
                    c.switch('3')
                    c.type('ej/')
                    self.assertTrue(os.path.exists(d.home + '/.gcin/pho.tab2'))
                    self.assertFalse(os.path.exists(MARKER), 'the shell ran part of the name')
                    self.assertClean(d)

    def test_append_file_with_a_mistake_does_not_block(self):
        with Daemon() as d:
            with open(d.home + '/.gcin/cj.gtab.append', 'wb') as f:
                f.write('字字 測試\n'.encode())
            c = Client(d, timeout=10)
            c.switch('1')
            self.assertEqual(c.type('b '), '月')
            self.assertClean(d)

    def test_long_variables(self):
        long_value = 'x' * 5000
        for var in ('XMODIFIERS', 'LC_ALL', 'LANG', 'LC_CTYPE', 'GTK_IM_MODULE', 'GCIN_DESTROY_WINDOW'):
            with self.subTest(var):
                value = '@im=' + long_value if var == 'XMODIFIERS' else long_value
                with Daemon(env={var: value}) as d:
                    names = os.listdir(d.runtime + '/gcin')
                    d.sock = d.runtime + '/gcin/' + names[0]
                    c = Client(d)
                    self.assertEqual(c.type('ej/ t/6') + c.key(ENTER), '工程')
                    self.assertClean(d)

    def test_long_table_directory(self):
        d = Daemon(env={'GCIN_TABLE_DIR': 'x' * 5000})
        with d:
            text = open(d.log, errors='replace').read()
            self.assertIsNone(sanitizer_report(text))
            self.assertIn('GCIN_TABLE_DIR', text)

    def test_long_home(self):
        """HOME and GCIN_TABLE_DIR used to be limited to 80 characters."""
        d = Daemon()
        d.home = d.top + '/' + 'h' * 120 + '/' + 'o' * 120
        os.makedirs(d.home)
        with d:
            c = Client(d)
            self.assertEqual(c.type('ej/ t/6') + c.key(ENTER), '工程')
            c.switch('1')
            self.assertEqual(c.type('b '), '月')
            self.assertClean(d)
            # the tools find the user's files there too
            out = subprocess.run([ASAN_BUILD + '/tsd2a32', d.home + '/.gcin/tsin32', '-o', d.top + '/dump'], cwd=d.home,
                                 env=dict(d.env(), NO_GTK_INIT=''), capture_output=True, timeout=60)
            self.assertEqual(out.returncode, 0, out.stderr[-500:])
            self.assertIsNone(sanitizer_report(out.stderr.decode('utf8', 'replace')))
            self.assertGreater(os.path.getsize(d.top + '/dump'), 100000)

    def test_long_table_directory_that_fits(self):
        top = tempfile.mkdtemp(prefix='gcin-')
        tables = top + '/' + 't' * 150 + '/' + 'a' * 150
        shutil.copytree(ASAN_PREFIX + '/share/gcin/table', tables)
        try:
            with Daemon(env={'GCIN_TABLE_DIR': tables}) as d:
                c = Client(d)
                c.switch('1')
                self.assertEqual(c.type('b '), '月')
                self.assertClean(d)
        finally:
            shutil.rmtree(top, ignore_errors=True)

    def run_as_nobody(self, *cmd, env):
        self.needs('setpriv')
        if os.getuid() != 0:
            self.skipTest('needs root to become a user with no passwd entry')
        with tempfile.TemporaryFile() as out:
            p = subprocess.run(['setpriv', '--reuid=54321', '--regid=54321', '--clear-groups', 'env'] +
                               ['%s=%s' % kv for kv in env.items()] + ['timeout', '-s', 'KILL', '5'] + list(cmd),
                               stdout=out, stderr=out)
            out.seek(0)
            return p.returncode, out.read().decode('utf8', 'replace')

    def test_user_with_no_passwd_entry(self):
        home = tempfile.mkdtemp(prefix='gcin-nobody-')
        os.chmod(home, 0o777)
        try:
            for name in (PLAIN_PREFIX,):
                rc, text = self.run_as_nobody(name + '/bin/gcin', env={'DISPLAY': DISPLAY, 'HOME': home,
                                                                       'XDG_RUNTIME_DIR': '', 'NO_AT_BRIDGE': '1'})
                self.assertIn(rc, (137, -9), 'it should still be running when killed: ' + text[-200:])
        finally:
            shutil.rmtree(home, ignore_errors=True)

    def test_tcp_garbage(self):
        with Daemon(conf={'gcin-remote-client': '1'}) as d:
            port = None
            for p in range(9999, 10010):
                s = socket.socket()
                s.settimeout(0.5)
                try:
                    s.connect(('127.0.0.1', p))
                    port = p
                    break
                except OSError:
                    pass
                finally:
                    s.close()
            self.assertIsNotNone(port)
            v = Client(d)
            r = random.Random(1)
            for _ in range(scaled(500)):
                s = socket.socket()
                s.settimeout(0.2)
                try:
                    s.connect(('127.0.0.1', port))
                    s.sendall(bytes(r.randrange(256) for _ in range(r.choice([1, 10, 52, 60, 200, 4000]))))
                    try:
                        s.recv(64)
                    except OSError:
                        pass
                except OSError:
                    pass
                s.close()
                self.assertIsNone(d.p.poll(), d.problem())
            v.key(0xffe1)
            self.assertClean(d)

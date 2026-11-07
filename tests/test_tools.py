"""Table converters and other command line tools on bad input."""
import glob
import re
import sys
from harness import *


def binary_mutate(data, r):
    d = bytearray(data)
    k = r.randrange(4)
    if k == 0:
        for _ in range(r.randint(1, 30)):
            d[r.randrange(len(d))] = r.randrange(256)
    elif k == 1:
        for _ in range(4):
            p = r.randrange(min(len(d) - 4, 600))
            d[p:p + 4] = r.choice([b'\xff\xff\xff\xff', b'\0\0\0\0', b'\xff\xff\xff\x7f', b'\0\0\0\x80'])
    elif k == 2:
        d = d[:r.randrange(len(d))]
    else:
        p = r.randrange(len(d))
        d[p:p + 200] = bytes(r.randrange(256) for _ in range(200))
    return bytes(d)


def text_mutate(data, r):
    d = bytearray(data)
    k = r.randrange(6)
    if k == 0:
        for _ in range(r.randint(1, 40)):
            d[r.randrange(len(d))] = r.randrange(256)
    elif k == 1:
        p = r.randrange(len(d))
        d[p:p] = bytes([r.choice(b'a %\xe5\t')]) * r.choice([300, 2000, 70000])
    elif k == 2:
        lines = bytes(d).split(b'\n')
        i = r.randrange(len(lines))
        lines[i] += b' ' + '字'.encode() * r.choice([100, 1000, 20000])
        d = bytearray(b'\n'.join(lines))
    elif k == 3:
        lines = bytes(d).split(b'\n')
        d = bytearray(b'\n'.join(lines[:r.randrange(len(lines))]))
    elif k == 4:
        lines = bytes(d).split(b'\n')
        for _ in range(30):
            lines[r.randrange(len(lines))] = lines[r.randrange(len(lines))]
        d = bytearray(b'\n'.join(lines))
    else:
        lines = bytes(d).split(b'\n')
        i = r.randrange(min(len(lines), 40))
        lines[i] = re.sub(rb'\d+', lambda m: str(r.choice([0, -1, 99999999, 2147483647])).encode(), lines[i])
        d = bytearray(b'\n'.join(lines))
    return bytes(d)


class Tools(GcinTest):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix='gcin-tools-')
        self.table = ASAN_PREFIX + '/share/gcin/table/'
        os.makedirs(self.dir + '/.gcin/config')
        for f in os.listdir(self.table):
            if f.startswith(('pho', 'tsin', 's-tsin', 's-pho')):
                shutil.copy(self.table + f, self.dir + '/.gcin/')
        for f in os.listdir(SRC + '/data'):
            if f.endswith(('.kbmsrc', '.src', '.cin')) and os.path.getsize(SRC + '/data/' + f) < 100000:
                shutil.copy(SRC + '/data/' + f, self.dir)
        shutil.copy(self.table + 'pho.tab2', self.dir)
        for f in ('pin-juyin.src',):
            if not os.path.exists(self.dir + '/' + f):
                shutil.copy(SRC + '/data/' + f, self.dir)

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def fuzz(self, tool, make, count):
        path = ASAN_BUILD + '/' + tool
        self.assertTrue(os.path.exists(path), path)
        found = {}
        for i in range(scaled(count)):
            r = random.Random('%s%d' % (tool, i))
            args = make(r)
            rep, hung = run_tool(path, args, self.dir)
            if hung:
                rep = 'no result in 15 seconds'
            if rep:
                found.setdefault(rep, i)
        self.assertEqual(found, {}, tool)

    def source(self, name, limit=60000):
        path = SRC + '/data/' + name
        return open(path, 'rb').read()[:limit]

    def test_gcin2tab(self):
        base = self.source('cj5.cin')

        def make(r):
            open(self.dir + '/x.cin', 'wb').write(text_mutate(base, r))
            return ['x.cin']
        self.fuzz('gcin2tab', make, 40)

    def test_kbmcv(self):
        base = self.source('hsu.kbmsrc')

        def make(r):
            open(self.dir + '/x.kbmsrc', 'wb').write(text_mutate(base, r))
            return ['x.kbmsrc']
        self.fuzz('kbmcv', make, 40)

    def test_phoa2d(self):
        base = self.source('pho.tab2.src')

        def make(r):
            open(self.dir + '/x.tab2.src', 'wb').write(text_mutate(base, r))
            return ['x.tab2.src']
        self.fuzz('phoa2d', make, 40)

    def test_tsa2d32(self):
        base = self.source('en-american.src')

        def make(r):
            open(self.dir + '/x.src', 'wb').write(text_mutate(base, r))
            return ['x.src', 'out']
        self.fuzz('tsa2d32', make, 40)

    def test_pin_juyin(self):
        base = self.source('pin-juyin.src')

        def make(r):
            open(self.dir + '/x.src', 'wb').write(text_mutate(base, r))
            return ['x.src']
        self.fuzz('pin-juyin', make, 40)

    def test_tsd2a32(self):
        base = open(self.table + 'tsin32', 'rb').read()[:200000]

        def make(r):
            open(self.dir + '/t32', 'wb').write(binary_mutate(base, r))
            return ['t32', '-o', 'out']
        self.fuzz('tsd2a32', make, 40)

    def test_gtab_merge(self):
        base = open(self.table + 'symbols.gtab', 'rb').read()

        def make(r):
            good = r.random() < .5
            open(self.dir + '/a.gtab', 'wb').write(base if good else binary_mutate(base, r))
            lines = [r.choice([b'abc ' + '字'.encode() * r.choice([1, 5, 100, 600]),
                               bytes(r.randrange(1, 256) for _ in range(r.randint(1, 700))),
                               b'x' * r.choice([100, 600, 5000]) + b' y', '一 ab'.encode()]) for _ in range(r.randint(1, 30))]
            open(self.dir + '/a.append', 'wb').write(b'\n'.join(lines) + b'\n')
            return ['a.gtab', 'a.append', 'o.gtab']
        self.fuzz('gtab-merge', make, 30)

    def test_phrase_tools(self):
        base = open(self.table + 'symbols.gtab', 'rb').read()

        def make(r):
            open(self.dir + '/a.gtab', 'wb').write(binary_mutate(base, r))
            return ['a.gtab', 'o']
        self.fuzz('tsin2gtab-phrase', make, 80)

    def test_arguments(self):
        """Every installed tool with long, missing and hostile arguments."""
        long_name = 'a' * 5000
        open(self.dir + '/empty', 'w').close()
        open(self.dir + '/junk', 'wb').write(random.Random(1).randbytes(3000))
        skip = {'gcin', 'gcin-tools', 'ts-contribute', 'ts-contribute-en'}
        tools = [t for t in sorted(os.listdir(ASAN_BUILD)) if os.path.isfile(ASAN_BUILD + '/' + t) and
                 os.access(ASAN_BUILD + '/' + t, os.X_OK) and '.' not in t and t not in skip]
        cases = [[], ['-h'], [long_name], ['/nonexistent'], [self.dir], ['empty'], ['junk'], ['empty', 'empty'],
                 ['junk', 'junk', 'junk'], [long_name] * 3, ['-o'], ['-minus'], ['-android', long_name],
                 ['-text', long_name], ['-text', 'x', '-icon', long_name, '-duration', 'abc'], ['-text']]
        found = {}
        for t in tools:
            for a in cases:
                rep, _ = run_tool(ASAN_BUILD + '/' + t, a, self.dir, timeout=3)
                if rep:
                    found.setdefault('%s %s' % (t, rep), [x[:12] for x in a])
        self.assertEqual(found, {})

    def test_directory_input_ends(self):
        """A directory never reaches end of file; the tools must not spin on it."""
        os.makedirs(self.dir + '/d.src')
        os.makedirs(self.dir + '/d.cin')
        os.makedirs(self.dir + '/d.tab2.src')
        for tool, arg in (('tsa2d32', 'd.src'), ('gcin2tab', 'd.cin'), ('phoa2d', 'd.tab2.src'), ('gtab-db-gen', 'd.src')):
            rep, hung = run_tool(ASAN_BUILD + '/' + tool, [arg], self.dir, timeout=8)
            self.assertFalse(hung, tool)
            self.assertIsNone(rep, tool)

    def test_modules_load_outside_the_daemon(self):
        """gcin-tools loads every module for its settings buttons. The modules
        are linked with -z now, so a symbol only the daemon has fails the load."""
        modules = glob.glob(PLAIN_PREFIX + '/lib/gcin/*-module.so')
        self.assertTrue(modules, 'no modules installed')
        for m in modules:
            r = subprocess.run([sys.executable, '-c', 'import ctypes, sys; ctypes.CDLL(sys.argv[1])', m],
                               capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr.strip().split('\n')[-1])

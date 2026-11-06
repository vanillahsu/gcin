"""Damaged, oversized and missing user files."""
import re
from harness import *

BAD_VALUES = ['-1', '0', '1', '2', '99', '100000', '2147483647', '-2147483648', 'abc', '', 'x' * 300, '%s%n%s', '#zz', '\udce5' * 50]
RK = [ord(x) for x in 'abcdefg 1234,./']


def conf_keys():
    text = open(SRC + '/gcin-conf.h', encoding='utf8', errors='replace').read()
    # speech opens a dialog when ogg123 is missing, which blocks the daemon by design
    return sorted(k for k in set(re.findall(r'#define\s+\w+\s+"([\w-]+)"', text)) if not k.startswith('phonetic-speak'))


def mutate(data, r):
    lines = data.split(b'\n')
    kind = r.randrange(5)
    for _ in range(r.randint(1, 6)):
        i = r.randrange(len(lines))
        if kind == 0:
            lines[i] += b' ' + b'y' * r.choice([40, 130, 300, 1100, 5000])
        elif kind == 1:
            lines[i] = '字'.encode() * r.choice([20, 100, 400, 3000])
        elif kind == 2:
            lines[i] = bytes(r.randrange(1, 256) for _ in range(r.randint(1, 200)))
        elif kind == 3:
            lines[i] = b' '.join(lines[r.randrange(len(lines))] for _ in range(6))
        else:
            lines[i] = b'\t' * r.randint(1, 60)
    return b'\n'.join(lines)


class Files(GcinTest):
    def exercise(self, d, keys=120, seed=1):
        r = random.Random(seed)
        c = Client(d)
        for im in ('1', '6', '4', '1'):
            c.key(ord(im), CTRL | ALT)
            time.sleep(0.3)
            for k in RK:
                c.key(k)
        for _ in range(keys):
            c.key(*random_key(r))
        message(d, 'reload')
        c.key(ord('a'))

    def check(self, label, **kw):
        with self.subTest(label):
            with Daemon(**kw) as d:
                try:
                    self.exercise(d)
                except (OSError, EOFError) as e:
                    self.fail('%r %s' % (e, d.problem()))
                self.assertClean(d)

    def test_bad_settings(self):
        keys = conf_keys()
        for i in range(scaled(25)):
            r = random.Random('conf%d' % i)
            conf = {k: r.choice(BAD_VALUES) for k in r.sample(keys, 10)}
            self.check('settings %d %s' % (i, {k: v[:12] for k, v in conf.items()}), conf=conf)

    def test_single_bad_settings(self):
        for k, v in [('tsin-buffer-size', x) for x in ('abc', '0', '1', '-1', '100000')] + \
                    [('phonetic-keyboard2', x) for x in ('x', 'hsu', '', 'zo abc 0 0')] + \
                    [('gcin-sel-key-color', x) for x in ('x' * 300, 'lightgoldenrodyellow', '"><b>')]:
            self.check('%s=%s' % (k, v[:12]), conf={k: v})

    def test_damaged_tables(self):
        for name in ('gtab.list', 'symbol-table', 'phrase.table', 'phrase-ctrl.table'):
            for i in range(scaled(8)):
                def setup(d, name=name, i=i):
                    path = '%s/share/gcin/table/%s' % (d.prefix, name)
                    data = mutate(open(path, 'rb').read(), random.Random('%s%d' % (name, i)))
                    open('%s/.gcin/%s' % (d.home, name), 'wb').write(data)
                self.check('%s %d' % (name, i), setup=setup)

    def test_lines_that_fill_the_buffer(self):
        for name, sizes in (('symbol-table', (1022, 1023, 1024, 1025, 3000)), ('phrase.table', (510, 511, 512, 513)),
                            ('gtab.list', (254, 255, 256, 257))):
            for n in sizes:
                def setup(d, name=name, n=n):
                    data = open('%s/share/gcin/table/%s' % (d.prefix, name), 'rb').read()
                    open('%s/.gcin/%s' % (d.home, name), 'wb').write(data + b'\n' + b'a' * n + b'\n')
                self.check('%s %d' % (name, n), setup=setup)

    def test_empty_files(self):
        for name in ('gtab.list', 'symbol-table', 'phrase.table', 'phrase-ctrl.table'):
            def setup(d, name=name):
                open('%s/.gcin/%s' % (d.home, name), 'wb').close()
            self.check('empty ' + name, setup=setup)
        self.check('all methods disabled', gtab_list='!倉 1 cj.gtab cj.png\n')

    def test_directories_instead_of_files(self):
        for name in ('gtab.list', 'symbol-table', 'phrase.table', 'config/gcin-font-size'):
            def setup(d, name=name):
                p = '%s/.gcin/%s' % (d.home, name)
                if os.path.exists(p):
                    os.unlink(p)
                os.makedirs(p)
            self.check('directory ' + name, setup=setup)

    def test_icon_names(self):
        long_icon = 'y' * 118 + '.png'
        methods = ['倉 1 cj.gtab %s', '詞 6 !TSIN %s', '英 e !EN %s', '符 4 !SYMBOL_TABLE %s']
        for tray in ('0', '1', '2'):
            for label, icon in (('long', long_icon), ('none', ''), ('dash', '-'), ('28 characters', 'z' * 24 + '.png')):
                self.check('icon %s, tray style %s' % (label, tray), conf={'gcin-win32-icon': tray},
                           gtab_list='\n'.join(m % icon for m in methods) + '\n')

    def test_damaged_binary_tables(self):
        from test_tools import binary_mutate
        table = ASAN_PREFIX + '/share/gcin/table/'
        rk = [ord(x) for x in 'abcdefghijklmnopqrstuvwxyz1234567890 ,./;'] + [ENTER, 0xff08, ESC]
        for name, im, conf in (('cj.gtab', '1', {}), ('cj5.gtab', '2', {}), ('symbols.gtab', ',', {}), ('tsin32', '6', {}),
                               ('tsin32.idx', '6', {}), ('pho.tab2', '3', {}),
                               ('en-american', '6', {'en-pre-select': '1', 'gcin-eng-phrase-enabled': '1'}),
                               ('hsu.kbm', '6', {'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}),
                               ('pin-juyin.xlt', '6', {'phonetic-keyboard2': 'pinyin 1234567890 1 1'})):
            data = open(table + name, 'rb').read()
            for i in range(scaled(5)):
                def setup(d, name=name, i=i):
                    open('%s/.gcin/%s' % (d.home, name), 'wb').write(binary_mutate(data, random.Random('%s%d' % (name, i))))
                with self.subTest('%s %d' % (name, i)):
                    with Daemon(conf=conf, setup=setup) as d:
                        try:
                            c = Client(d, timeout=15)
                            c.switch(im)
                            for k in random.Random(i).choices(rk, k=100):
                                c.key(k)
                        except (OSError, EOFError):
                            pass   # refusing a damaged table is fine; the report below is not
                        self.assertIsNone(sanitizer_report(open(d.log, errors='replace').read()))

    def test_table_files_changed_while_running(self):
        def truncate(name, size):
            return lambda h: open('%s/.gcin/%s' % (h, name), 'r+b').truncate(size)
        for label, act, msg in (('tsin32 cut, reload', truncate('tsin32', 5000), 'reload tsin db'),
                                ('tsin32 cut', truncate('tsin32', 5000), None),
                                ('index cut, reload', truncate('tsin32.idx', 100), 'reload tsin db'),
                                ('pho.tab2 cut', truncate('pho.tab2', 2000), None)):
            with self.subTest(label):
                with Daemon() as d:
                    r = random.Random(label)
                    c = Client(d)
                    c.type('ej/ t/6 ')
                    act(d.home)
                    if msg:
                        message(d, msg)
                    for _ in range(scaled(200)):
                        c.key(*random_key(r))
                    self.assertClean(d)

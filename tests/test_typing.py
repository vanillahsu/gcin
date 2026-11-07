"""Text that must come out right, through the client protocol."""
from harness import *


class Typing(GcinTest):
    JIN, GONG, CHENG = 'rup ', 'ej/ ', 't/6'
    FULL = ('f', ALT | SHIFT)   # phrase.table: f is one symbol
    SIX = ('b', ALT | SHIFT)    # phrase.table: b is six characters

    def check(self, steps, expected):
        with Daemon() as d:
            c = Client(d)
            out = ''
            for st in steps:
                if isinstance(st, str):
                    out += c.type(st)
                elif isinstance(st, tuple):
                    out += c.key(*st)
                else:
                    out += c.key(st)
            out += c.key(ENTER)
            self.assertEqual(out, expected)
            self.assertClean(d)

    def test_phrase(self):
        self.check([self.JIN, self.GONG, self.CHENG], '今工程')

    def test_symbol_between(self):
        self.check([self.JIN, self.GONG, LEFT, self.FULL, END, self.CHENG], '今『工程')

    def test_long_phrase_between(self):
        self.check([self.JIN, self.GONG, LEFT, self.SIX, END, self.CHENG], '今股份有限公司工程')

    def test_symbol_at_end(self):
        self.check([self.JIN, self.GONG, self.FULL, self.CHENG, self.GONG], '今供『成功')

    def test_symbol_at_home(self):
        self.check([self.GONG, HOME_KEY, self.FULL, END, self.CHENG], '『工程')

    def test_cj(self):
        with Daemon() as d:
            c = Client(d)
            c.switch('1')
            self.assertEqual(c.type('b '), '月')
            c.type('a ')    # several candidates: a selection key picks one
            self.assertEqual(c.key('1'), '日')
            self.assertClean(d)

    def chewing(self, steps, conf=None):
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/chewing-module.so'):
            self.skipTest('built without libchewing')
        with Daemon(conf=dict(conf or {}, __chewing='1')) as d:
            c = Client(d)
            c.switch('[')
            # tsin types the same keys into the same text
            self.assertIn('libchewing', open('/proc/%d/maps' % d.p.pid).read(), 'chewing was not loaded')
            out = ''
            for st in steps:
                out += c.type(st) if isinstance(st, str) else c.key(st)
            self.assertClean(d)
            return out

    def test_chewing_phrase(self):
        self.assertEqual(self.chewing([self.GONG, self.CHENG, ENTER]), '工程')

    def test_chewing_commits_once(self):
        # a key libchewing leaves alone, after a commit, used to commit it again;
        # which character ㄍㄨㄥ gives depends on the libchewing version
        single = self.chewing([self.GONG, ENTER])
        self.assertEqual(len(single), 1, single)
        self.assertEqual(self.chewing([self.GONG, ENTER, 0xffe1, 0xffe1]), single)

    def test_chewing_backspace_deletes_then_passes(self):
        self.assertEqual(self.chewing([self.GONG, self.CHENG, 0xff08, ENTER]), self.chewing([self.GONG, ENTER]))

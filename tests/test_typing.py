"""Text that must come out right, through the client protocol."""
import json

from harness import *

DOWN, PAGE_UP, PAGE_DOWN, BACKSPACE = 0xff54, 0xff55, 0xff56, 0xff08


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

    def test_phrase_that_is_not_utf8(self):
        """A bad byte in the user's phrase.table used to stop the daemon."""
        def typed(line):
            def setup(d):
                p = d.home + '/.gcin/phrase.table'
                with open(p, 'rb') as f:
                    data = f.read()
                with open(p, 'wb') as f:
                    f.write(data.replace('f 『\n'.encode(), line))
            with Daemon(setup=setup) as d:
                c = Client(d)
                out = c.type(self.JIN) + c.key(*self.FULL) + c.type(self.GONG) + c.key(ENTER)
                self.assertIsNone(d.p.poll(), d.problem())
                self.assertClean(d)
                return out

        without = typed(b'')
        for bad in (b'\x80', b'\xe4\xb8', b'\xff\xfe', b'\xed\xa0\x80'):
            with self.subTest(bad=bad):
                self.assertEqual(typed(b'f ' + bad + b'x\n'), without)

    def test_cj(self):
        with Daemon() as d:
            c = Client(d)
            c.switch('1')
            self.assertEqual(c.type('b '), '月')
            c.type('a ')    # several candidates: a selection key picks one
            self.assertEqual(c.key('1'), '日')
            self.assertClean(d)

    def test_emoji(self):
        with Daemon() as d:
            c = Client(d)
            c.switch('/')
            out = c.type('smile ')
            if not out:
                out = c.key('1')
            self.assertEqual(out, '😀')
            out = c.type('tw ')
            if not out:
                out = c.key('1')
            self.assertEqual(out, '🇹🇼')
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

    def mcbopomofo(self, steps, conf=None):
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/mcbopomofo-module.so'):
            self.skipTest('built without GCIN_USE_MCBOPOMOFO')
        with Daemon(conf=dict(conf or {}, __mcbopomofo='1')) as d:
            c = Client(d)
            c.switch(';')
            self.assertIn('mcbopomofo-module', open('/proc/%d/maps' % d.p.pid).read(), 'McBopomofo was not loaded')
            out = ''
            for st in steps:
                if isinstance(st, str):
                    out += c.type(st)
                elif isinstance(st, tuple):
                    out += c.key(*st)
                else:
                    out += c.key(st)
            self.assertClean(d)
            return out

    def test_mcbopomofo_phrase(self):
        self.assertEqual(self.mcbopomofo([self.GONG, self.CHENG, ENTER]), '工程')

    def test_mcbopomofo_sentence(self):
        self.assertEqual(self.mcbopomofo([self.JIN, 'wu0 wu0 fu4cp3cl3', ENTER]), '今天天氣很好')

    def test_mcbopomofo_candidates(self):
        # Down shows the candidates; a selection key picks one, Enter commits
        first = self.mcbopomofo([self.GONG, ENTER])
        self.assertEqual(len(first), 1, first)
        self.assertEqual(self.mcbopomofo([self.GONG, DOWN, '1', ENTER]), first)
        second = self.mcbopomofo([self.GONG, DOWN, '2', ENTER])
        self.assertEqual(len(second), 1, second)
        self.assertNotEqual(second, first)
        # the next page, then back to the first
        self.assertEqual(self.mcbopomofo([self.GONG, DOWN, ' ', PAGE_UP, '2', ENTER]), second)
        # Esc leaves the candidates as they were
        self.assertEqual(self.mcbopomofo([self.GONG, DOWN, ESC, ENTER]), first)
        # Right (0xff53) moves the highlight, Enter takes the highlighted one and Enter commits
        self.assertEqual(self.mcbopomofo([self.GONG, DOWN, 0xff53, ENTER, ENTER]), second)

    def test_mcbopomofo_no_private_use_candidates(self):
        # data.txt has the Apple logo, U+F8FF, for ㄆㄧㄥˊ-ㄍㄨㄛˇ; no font has it
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/mcbopomofo-module.so'):
            self.skipTest('built without GCIN_USE_MCBOPOMOFO')
        with Daemon(conf={'__mcbopomofo': '1'}) as d:
            c = Client(d)
            c.switch(';')
            seen = set()
            for page in range(3):
                for k in '123456789':
                    c.type('qu/6eji3')
                    c.key(DOWN)
                    for _ in range(page):
                        c.key(PAGE_DOWN)
                    seen.add(c.type(k) + c.key(ENTER) + c.key(ESC) + c.key(ENTER))
            self.assertIn('蘋果', seen)
            self.assertFalse([t for t in seen if '\uf8ff' in t], seen)
            self.assertClean(d)

    def test_mcbopomofo_backspace_deletes_then_passes(self):
        self.assertEqual(self.mcbopomofo([self.GONG, self.CHENG, BACKSPACE, ENTER]), self.mcbopomofo([self.GONG, ENTER]))
        # with nothing being composed, the keys go to the application
        self.assertEqual(self.mcbopomofo([BACKSPACE, ENTER, 'a']), '')

    def test_mcbopomofo_commits_on_switch(self):
        # leaving the input method commits what is being composed
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/mcbopomofo-module.so'):
            self.skipTest('built without GCIN_USE_MCBOPOMOFO')
        with Daemon(conf={'__mcbopomofo': '1'}) as d:
            c = Client(d)
            c.switch(';')
            self.assertEqual(c.type(self.GONG + self.CHENG), '')
            self.assertEqual(c.key(ord('6'), CTRL | ALT), '工程')
            self.assertClean(d)

    def test_mcbopomofo_settings(self):
        # what gcin-tools' window writes
        conf = lambda **kw: {'mcbopomofo.json': json.dumps(kw)}
        self.assertEqual(self.mcbopomofo([self.GONG, (ENTER, CTRL)], conf(ctrl_enter='bpmf_reading')), 'ㄍㄨㄥ')
        self.assertEqual(self.mcbopomofo([self.GONG, self.CHENG, ESC, ENTER], conf(esc_clears_buffer=True)), '')
        self.assertEqual(self.mcbopomofo(['<', ENTER]), '，')
        self.assertEqual(self.mcbopomofo(['<', ENTER], conf(half_width_punctuation=True)), ',')

    def test_mcbopomofo_settings_are_read_again(self):
        # what gcin-tools saves takes effect at the next composition
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/mcbopomofo-module.so'):
            self.skipTest('built without GCIN_USE_MCBOPOMOFO')
        with Daemon(conf={'__mcbopomofo': '1'}) as d:
            c = Client(d)
            c.switch(';')
            self.assertEqual(c.type('<') + c.key(ENTER), '，')
            path = d.home + '/.gcin/config/mcbopomofo.json'
            with open(path, 'w') as f:
                f.write('{"half_width_punctuation": true}')
            t = time.time() + 1
            os.utime(path, (t, t))
            self.assertEqual(c.type('<') + c.key(ENTER), ',')
            self.assertClean(d)

    def guanyinma(self, steps, conf=None):
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/guanyinma-module.so'):
            self.skipTest('built without GCIN_USE_GUANYINMA')
        with Daemon(conf=dict(conf or {}, __guanyinma='1')) as d:
            c = Client(d)
            c.switch("'")
            self.assertIn('guanyinma-module', open('/proc/%d/maps' % d.p.pid).read(), 'Guanyinma was not loaded')
            out = ''
            for st in steps:
                if isinstance(st, str):
                    out += c.type(st)
                elif isinstance(st, tuple):
                    out += c.key(*st)
                else:
                    out += c.key(st)
            self.assertClean(d)
            return out

    def test_guanyinma_phrase(self):
        self.assertEqual(self.guanyinma([self.GONG, self.CHENG, ENTER]), '工程')

    def test_guanyinma_sentence(self):
        self.assertEqual(self.guanyinma([self.JIN, 'wu0 wu0 fu4cp3cl3', ENTER]), '今天天氣很好')

    def test_guanyinma_hsu(self):
        # 許氏: ㄍㄨㄥ is gxl and a space, ㄔㄥˊ is vld
        self.assertEqual(self.guanyinma(['gxl vld', ENTER], {'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}), '工程')

    def test_guanyinma_candidates(self):
        # Space after a whole reading shows the candidates; a selection key picks one
        first = self.guanyinma([self.GONG, ' ', '1', ENTER])
        self.assertEqual(len(first), 1, first)
        second = self.guanyinma([self.GONG, ' ', '2', ENTER])
        self.assertEqual(len(second), 1, second)
        self.assertNotEqual(second, first)
        # the next page, then back to the first
        self.assertEqual(self.guanyinma([self.GONG, ' ', PAGE_DOWN, PAGE_UP, '2', ENTER]), second)
        # the arrow moves the highlight, Enter takes the highlighted one and Enter commits
        self.assertEqual(self.guanyinma([self.GONG, ' ', DOWN, ENTER, ENTER]), second)

    def test_guanyinma_backspace_deletes_then_passes(self):
        # a whole reading at a time
        self.assertEqual(self.guanyinma([self.GONG, self.CHENG, BACKSPACE, ENTER]), self.guanyinma([self.GONG, ENTER]))
        # with nothing being composed, the keys go to the application
        self.assertEqual(self.guanyinma([BACKSPACE, ENTER, 'a']), '')

    def test_guanyinma_commits_on_switch(self):
        # leaving the input method commits what is being composed
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/guanyinma-module.so'):
            self.skipTest('built without GCIN_USE_GUANYINMA')
        with Daemon(conf={'__guanyinma': '1'}) as d:
            c = Client(d)
            c.switch("'")
            self.assertEqual(c.type(self.GONG + self.CHENG), '')
            self.assertEqual(c.key(ord('6'), CTRL | ALT), '工程')
            self.assertClean(d)

    def test_guanyinma_learns_into_the_home(self):
        # what it learns is kept in ~/.gcin/guanyinma, and the model is left as it was
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/guanyinma-module.so'):
            self.skipTest('built without GCIN_USE_GUANYINMA')
        model = ASAN_PREFIX + '/share/gcin/guanyinma/KeyKey.db'
        before = os.stat(model).st_mtime
        with Daemon(conf={'__guanyinma': '1'}) as d:
            c = Client(d)
            c.switch("'")
            self.assertEqual(c.type(self.GONG + ' 2'), '')
            c.key(ENTER)
            self.assertTrue(os.path.exists(d.home + '/.gcin/guanyinma/guanyinma-user.db'))
            self.assertClean(d)
        self.assertEqual(os.stat(model).st_mtime, before)

    def guanyinma_daemon(self, conf=None):
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/guanyinma-module.so'):
            self.skipTest('built without GCIN_USE_GUANYINMA')
        d = Daemon(conf=dict(conf or {}, __guanyinma='1'))
        return d

    def guanyinma_settings(self, d, text, later=1):
        """Writes what gcin-tools' window would, newer than what the session read."""
        path = d.home + '/.gcin/config/guanyinma.json'
        with open(path, 'w') as f:
            f.write(text)
        t = time.time() + later
        os.utime(path, (t, t))

    def test_guanyinma_traditional(self):
        # picking each character: a selection key commits it at once
        out = self.guanyinma([self.GONG, '2'], {'guanyinma.json': '{"method": "traditional"}'})
        self.assertEqual(len(out), 1, out)

    def test_guanyinma_learning(self):
        # ㄋㄧˇ is taken as 你; once 妳 has been picked it is taken as 妳, unless learning is off
        for conf, after in (({}, '妳'), ({'guanyinma.json': '{"learning": false}'}, '你')):
            with self.guanyinma_daemon(conf) as d:
                c = Client(d)
                c.switch("'")
                self.assertEqual(self.guanyinma_pick_ni(c), '妳')
                self.assertEqual(c.type(self.NI) + c.key(ENTER), after, conf)
                self.assertClean(d)

    NI = 'su3'

    def guanyinma_pick_ni(self, c):
        self.assertEqual(c.type(self.NI) + c.key(ENTER), '你')
        c.type(self.NI + ' ')
        return c.type('2') + c.key(ENTER)

    def test_guanyinma_settings_are_read_again(self):
        # what gcin-tools saves takes effect at the next composition
        with self.guanyinma_daemon() as d:
            c = Client(d)
            c.switch("'")
            self.assertEqual(c.type(self.GONG) + c.key(ENTER), '工')
            self.guanyinma_settings(d, '{"method": "traditional"}')
            self.assertEqual(len(c.type(self.GONG + '2')), 1)
            self.assertClean(d)

    def test_guanyinma_reset_learning(self):
        # gcin-tools leaves a mark, and the module drops what it learned
        with self.guanyinma_daemon() as d:
            c = Client(d)
            c.switch("'")
            self.assertEqual(self.guanyinma_pick_ni(c), '妳')
            self.assertEqual(c.type(self.NI) + c.key(ENTER), '妳')
            mark = d.home + '/.gcin/guanyinma/reset-learning'
            open(mark, 'w').close()
            self.assertEqual(c.type(self.NI) + c.key(ENTER), '你')
            self.assertFalse(os.path.exists(mark))
            self.assertClean(d)

    CHARS = '一二三四五六七八九十百千萬億兆京垓秭穰溝'

    def table(self, selkey, patch=None, phrase=True):
        """A daemon with a table of twenty candidates for the key a, on ctrl-alt-5."""
        cin = ('%ename many\n%cname many\n%selkey ' + selkey + '\n%keyname begin\na 日\nb 月\n%keyname end\n'
               '%chardef begin\n' + ''.join('a %s\n' % ch for ch in self.CHARS) + ('b 日月\n' if phrase else '') + '%chardef end\n')

        def setup(d):
            with open(d.home + '/.gcin/many.cin', 'w', encoding='utf8') as f:
                f.write(cin)
            run_tool(ASAN_BUILD + '/gcin2tab', ['many.cin'], d.home + '/.gcin')
            if patch:
                with open(d.home + '/.gcin/many.gtab', 'r+b') as f:
                    patch(f)

        with open(ASAN_PREFIX + '/share/gcin/table/gtab.list', encoding='utf8') as f:
            gtab_list = f.read() + 'many 5 many.gtab cj.png\n'
        return Daemon(gtab_list=gtab_list, setup=setup)

    def test_table_without_phrases(self):
        # gcin2tab writes no phrase section then
        with self.table('1234567890', phrase=False) as d:
            c = Client(d)
            c.switch('5')
            self.assertEqual(c.type('a') + c.key(ord('3')), self.CHARS[2])
            self.assertClean(d)

    def test_table_with_fifteen_selection_keys(self):
        # the keys after the twelfth are kept in selkey2
        sel = '1234567890!@#$%'
        with self.table(sel) as d:
            c = Client(d)
            c.switch('5')
            self.assertEqual(c.type('a') + c.key(ord(sel[-1])), self.CHARS[len(sel) - 1])
            self.assertClean(d)

    def test_gcin2tab_refuses_too_many_selection_keys(self):
        d = tempfile.mkdtemp(prefix='gcin-')
        with open(d + '/many.cin', 'w', encoding='utf8') as f:
            f.write('%ename many\n%cname many\n%selkey 1234567890!@#$%^\n%keyname begin\na 日\n%keyname end\n'
                    '%chardef begin\na 日\n%chardef end\n')
        self.assertEqual(run_tool(ASAN_BUILD + '/gcin2tab', ['many.cin'], d), (None, False))
        self.assertFalse(os.path.exists(d + '/many.gtab'))
        shutil.rmtree(d, ignore_errors=True)

    def test_table_with_a_bad_selection_count(self):
        # M_DUP_SEL follows version, flag, cname[32], selkey[12], space_style, KeyS and MaxPress
        for dup in (0, -1, 40, 1 << 30):
            def patch(f):
                f.seek(64)
                self.assertEqual(struct.unpack('<i', f.read(4))[0], 10)
                f.seek(64)
                f.write(struct.pack('<i', dup))
            with self.subTest(dup=dup), self.table('1234567890', patch) as d:
                c = Client(d)
                c.switch('5')
                out = c.type('a') + c.key(ord('1'))
                self.assertIsNone(d.p.poll(), d.problem())
                self.assertEqual(out, self.CHARS[0])
                self.assertClean(d)

    def anthy(self, keys, conf=None, between=None):
        """Romaji typed into Anthy and sent with Enter; with between, twice, calling it in between."""
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/anthy-module.so'):
            self.skipTest('built without anthy')
        files = {'anthy.conf': conf} if conf else {}
        with Daemon(conf=dict(files, __anthy='1')) as d:
            c = Client(d)
            c.switch('=')
            out = c.type(keys) + c.key(ENTER)
            if between:
                between(d)
                out += c.type(keys) + c.key(ENTER)
            self.assertClean(d)
            return out

    def test_anthy_default_punctuation(self):
        self.assertEqual(self.anthy('ka,.'), 'か、。')

    def test_anthy_comma_period(self):
        self.assertEqual(self.anthy('ka,.', '[anthy]\npunctuation=comma-period'), 'か，．')

    def test_anthy_comma_kuten(self):
        self.assertEqual(self.anthy('ka,.', '[anthy]\npunctuation=comma-kuten'), 'か，。')

    def test_anthy_katakana(self):
        self.assertEqual(self.anthy('kana', '[anthy]\nkana=katakana'), 'カナ')

    def test_anthy_settings_are_read_again(self):
        # what gcin-tools saves takes effect at the next conversion
        def save(d):
            path = d.home + '/.gcin/config/anthy.conf'
            with open(path, 'w') as f:
                f.write('[anthy]\npunctuation=comma-period\nkana=katakana\n')
            t = time.time() + 1
            os.utime(path, (t, t))
        self.assertEqual(self.anthy('ka,', between=save), 'か、カ，')

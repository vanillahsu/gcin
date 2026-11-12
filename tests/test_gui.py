"""Clicks on the daemon's windows and the tools, and the clipboard buffer."""
import configparser
import json

from harness import *

KILL = 'gcin-tools|ts-edit|ts-contribute|sim2trad|trad2sim|juyin-learn|tslearn|kasumi|error-dialog'
XENV = dict(os.environ, DISPLAY=DISPLAY)


def xdo(args, timeout=5):
    try:
        return subprocess.run('xdotool ' + args, shell=True, capture_output=True, text=True, timeout=timeout, env=XENV).stdout
    except subprocess.TimeoutExpired:
        return ''


def windows(pid):
    out = []
    for w in xdo('search --onlyvisible --pid %d ""' % pid).split():
        m = dict(x.split('=') for x in xdo('getwindowgeometry --shell ' + w).split() if '=' in x)
        try:
            out.append((w, int(m['X']), int(m['Y']), int(m['WIDTH']), int(m['HEIGHT'])))
        except (KeyError, ValueError):
            pass
    return out


def click(r, pid):
    ws = windows(pid)
    if ws:
        w, x, y, a, b = r.choice(ws)
        btn = r.choice([1, 1, 1, 1, 3, 2, 4, 5])
        xdo('mousemove %d %d click %d' % (x + r.randrange(max(a, 1)), y + r.randrange(max(b, 1)), btn))
        if btn == 3:
            xdo('key Escape')


class Gui(GcinTest):
    def setUp(self):
        self.needs('xdotool', 'openbox')
        if not NO_NETWORK:
            self.skipTest('random clicks may reach the phrase upload; run without network and set GCIN_TEST_NO_NETWORK=1')
        self.wm = subprocess.Popen(['openbox'], env=XENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1)

    def tearDown(self):
        self.wm.kill()
        self.wm.wait()
        subprocess.run(['pkill', '-f', KILL], capture_output=True)

    def test_daemon_windows(self):
        cases = list(IM_CASES) + [('keyboard window', '6', {'gcin-win-kbm': '1'}),
                                  ('status window', '6', {'gcin-status-win': '1', 'gcin-status-tray': '1'}),
                                  ('hidden row', '1', {'gtab-hide-row2': '1', 'gtab-in-row1': '1', 'gcin-status-tray': '0'}),
                                  ('gcb', '6', {'gcb-enabled': '1'})]
        for name, im, conf in cases:
            with self.subTest(name):
                with Daemon(conf=conf) as d:
                    r = random.Random(name)
                    c = Client(d)
                    c.switch(im)
                    for i in range(scaled(60)):
                        for _ in range(r.randint(0, 6)):
                            c.key(*random_key(r))
                        click(r, d.p.pid)
                        self.assertIsNone(d.p.poll(), d.problem())
                    self.assertClean(d)
                subprocess.run(['pkill', '-f', KILL], capture_output=True)

    def test_tools(self):
        for tool, args in (('gcin-tools', []), ('ts-edit', []), ('juyin-learn', []), ('sim2trad', [])):
            with self.subTest(tool):
                d = Daemon()
                d.top = tempfile.mkdtemp(prefix='gcin-')
                d.home, d.runtime = d.top + '/home', d.top + '/run'
                os.makedirs(d.home + '/.gcin/config')
                os.makedirs(d.runtime, mode=0o700)
                subprocess.run([ASAN_PREFIX + '/share/gcin/script/gcin-user-setup', ASAN_PREFIX + '/share/gcin/table', ASAN_PREFIX + '/bin'],
                               env=d.env(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                r = random.Random(tool)
                log = d.top + '/tool.log'
                for _ in range(3):
                    p = subprocess.Popen([ASAN_BUILD + '/' + tool] + args, cwd=d.home, env=d.env(), stdin=subprocess.DEVNULL,
                                         stdout=open(log, 'a'), stderr=subprocess.STDOUT)
                    time.sleep(2)
                    for _ in range(scaled(25)):
                        if p.poll() is not None:
                            break
                        click(r, p.pid)
                        if r.random() < .2:
                            xdo('key ' + r.choice(['a', 'Return', 'Tab', 'Escape', 'space', 'Down']))
                    p.kill()
                    p.wait()
                    subprocess.run(['pkill', '-f', KILL], capture_output=True)
                self.assertIsNone(sanitizer_report(open(log, errors='replace').read()))
                shutil.rmtree(d.top, ignore_errors=True)


def fake_program(bindir, name, log):
    """A program on PATH that records how it was started."""
    with open(bindir + '/' + name, 'w') as f:
        f.write('#!/bin/sh\necho "$0 $*" >> \'%s\'\n' % log)
    os.chmod(bindir + '/' + name, 0o755)


def wait_for(cond, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return True
        time.sleep(.2)
    return False


class Spawn(GcinTest):
    """gcin starts other programs with argument lists, not through a shell."""

    def setUp(self):
        self.top = tempfile.mkdtemp(prefix='gcin-spawn ')   # a space a shell would split on
        self.home, self.bin, self.log = self.top + '/home', self.top + '/bin', self.top + '/started'
        os.makedirs(self.home)
        os.makedirs(self.bin)
        for name in ('gedit', 'kasumi'):
            fake_program(self.bin, name, self.log)

    def tearDown(self):
        subprocess.run(['pkill', '-f', KILL], capture_output=True)
        shutil.rmtree(self.top, ignore_errors=True)

    def started(self):
        if not os.path.exists(self.log):
            return ''
        with open(self.log) as f:
            return f.read()

    def test_tools_buttons(self):
        self.needs('gdb')
        env = dict(os.environ, HOME=self.home, DISPLAY=DISPLAY, NO_AT_BRIDGE='1', LC_ALL='zh_TW.UTF-8',
                   PATH=self.bin + ':' + os.environ['PATH'], GCIN_IM_CLIENT_NO_AUTO_EXEC='1',
                   LD_LIBRARY_PATH=ASAN_PREFIX + '/lib/gcin', **SAN_OPTIONS)
        # the buttons' callbacks, called once the window is up
        calls = ['cb_alt_shift', 'cb_symbol_table', 'cb_ts_import_sys', 'cb_ts_contribute', 'cb_juying_learn']
        cmd = ['gdb', '-q', '-batch', '-ex', 'set breakpoint pending on', '-ex', 'break gtk_main', '-ex', 'run']
        for c in calls:
            cmd += ['-ex', 'call (void)%s()' % c]
        cmd += ['--args', ASAN_BUILD + '/gcin-tools']
        # to a file: the programs it starts hold on to its output
        with open(self.top + '/gdb.log', 'w') as f:
            subprocess.run(cmd, cwd=self.home, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, timeout=180)
        with open(self.top + '/gdb.log', errors='replace') as f:
            out = f.read()
        # gcin-tools copies the tables into a new home through gcin-user-setup
        self.assertTrue(os.path.exists(self.home + '/.gcin/pho.tab2'), out[-3000:])
        self.assertTrue(wait_for(lambda: self.started().count('gedit') == 2), out[-3000:])
        self.assertIn('gedit %s/.gcin/phrase.table\n' % self.home, self.started())
        self.assertIn('gedit %s/.gcin/symbol-table\n' % self.home, self.started())
        # tsd2a32 dumps the user's and the system's phrases, tsa2d32 rebuilds tsin32 from them
        self.assertTrue(os.path.getsize(self.home + '/.gcin/tmpfile') > 0, out[-3000:])
        for prog in ('ts-contribute', 'juyin-learn'):
            self.assertTrue(wait_for(lambda: subprocess.run(['pgrep', '-f', ASAN_PREFIX + '/bin/' + prog],
                                                            capture_output=True).returncode == 0), prog)
        self.assertIsNone(sanitizer_report(out), out[-3000:])

    def setup_window(self, module, cname, conf_name, conf_text, source, load=json.load):
        """Opens a module's window in gcin-tools and clicks OK; what it wrote back."""
        if not os.path.exists(ASAN_PREFIX + '/lib/gcin/%s-module.so' % module):
            self.skipTest('built without ' + module)
        self.needs('gdb')
        os.makedirs(self.home + '/.gcin/config')
        with open(ASAN_PREFIX + '/share/gcin/table/gtab.list', encoding='utf8') as f:
            gtab_list = f.read().replace('!' + cname, cname)
        with open(self.home + '/.gcin/gtab.list', 'w', encoding='utf8') as f:
            f.write(gtab_list)
        conf = self.home + '/.gcin/config/' + conf_name
        with open(conf, 'w') as f:
            f.write(conf_text)
        env = dict(os.environ, HOME=self.home, DISPLAY=DISPLAY, NO_AT_BRIDGE='1', LC_ALL='zh_TW.UTF-8',
                   GCIN_IM_CLIENT_NO_AUTO_EXEC='1', LD_LIBRARY_PATH=ASAN_PREFIX + '/lib/gcin', **SAN_OPTIONS)
        cmd = ['gdb', '-q', '-batch', '-ex', 'set breakpoint pending on', '-ex', 'break gtk_main', '-ex', 'run',
               '-ex', 'call (void)module_setup_window_create()',
               '-ex', "call (void)'%s'::cb_ok(0, 0)" % source,
               '--args', ASAN_BUILD + '/gcin-tools']
        with open(self.top + '/gdb.log', 'w') as f:
            subprocess.run(cmd, cwd=self.home, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, timeout=180)
        with open(self.top + '/gdb.log', errors='replace') as f:
            out = f.read()
        self.assertIsNone(sanitizer_report(out), out[-3000:])
        with open(conf) as f:
            return load(f), out[-3000:]

    def test_guanyinma_setup_window(self):
        # gcin-tools has a button for 好打注音's window, which writes back what it showed
        saved, out = self.setup_window('guanyinma', '好打注音', 'guanyinma.json',
                                       '{"method": "traditional", "learning": false, "max_completed_syllables": 15}',
                                       'gcin-setup-guanyinma.cpp')
        self.assertEqual(saved, {'method': 'traditional', 'learning': False, 'space_opens_candidates': True,
                                 'candidate_cursor_at_end': False, 'selection_returns_to_end': False,
                                 'clear_composing_with_escape': False, 'max_completed_syllables': 15}, out)

    def test_mcbopomofo_setup_window(self):
        saved, out = self.setup_window('mcbopomofo', '小麥注音', 'mcbopomofo.json',
                                       '{"choose_candidate_using_space": false, "half_width_punctuation": true,'
                                       ' "ctrl_enter": "hanyu_pinyin"}',
                                       'gcin-setup-mcbopomofo.cpp')
        self.assertEqual(saved, {'choose_candidate_using_space': False, 'select_phrase_after_cursor': False,
                                 'move_cursor_after_selection': False, 'esc_clears_buffer': False,
                                 'keep_invalid_syllable': False, 'put_lowercase_to_buffer': False,
                                 'half_width_punctuation': True, 'repeated_punctuation_selects': False,
                                 'ctrl_enter': 'hanyu_pinyin'}, out)

    def test_anthy_setup_window(self):
        def load(f):
            p = configparser.ConfigParser()
            p.read_file(f)
            return dict(p['anthy'])
        saved, out = self.setup_window('anthy', '日本anthy', 'anthy.conf',
                                       '[anthy]\npunctuation=comma-kuten\nkana=katakana\n',
                                       'gcin-setup-anthy.cpp', load)
        self.assertEqual(saved, {'punctuation': 'comma-kuten', 'kana': 'katakana'}, out)

    def test_anthy_dictionary_tool(self):
        if 'anthy' not in [c[0] for c in IM_CASES]:
            self.skipTest('built without anthy')
        with Daemon(conf={'__anthy': '1'}, env={'PATH': self.bin + ':' + os.environ['PATH']}) as d:
            c = Client(d)
            c.switch('=')
            # the keys work while there is something to convert
            c.type('ka')
            c.key(0xffc8)   # F11
            c.type('ka')
            c.key(0xffc9)   # F12
            self.assertTrue(wait_for(lambda: self.started().count('kasumi') == 2), d.problem())
            self.assertIn('kasumi \n', self.started())
            self.assertIn('kasumi -a\n', self.started())
            self.assertClean(d)


class Gcb(GcinTest):
    def clip(self, text, sel):
        f = tempfile.NamedTemporaryFile('w', delete=False)
        f.write(text)
        f.close()
        subprocess.Popen(['xclip', '-selection', sel, '-i', f.name], env=XENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1.2)
        os.unlink(f.name)

    def read(self, sel):
        return subprocess.run(['xclip', '-selection', sel, '-o'], env=XENV, capture_output=True, text=True, timeout=5).stdout

    def test_copy_and_paste_back(self):
        self.needs('xdotool', 'openbox', 'xclip')
        wm = subprocess.Popen(['openbox'], env=XENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1)
        try:
            with Daemon(conf={'gcb-enabled': '1', 'gcb-position': '4', 'gcb-button-n': '3', 'gcb-history-n': '10'}) as d:
                time.sleep(6)   # the daemon starts gcb a few seconds in
                w = [x for x in windows(d.p.pid) if xdo('getwindowname ' + x[0]).strip() == 'gcb main']
                self.assertTrue(w, 'no gcb window')
                w = w[0][0]

                def press(fx, button):
                    m = dict(x.split('=') for x in xdo('getwindowgeometry --shell ' + w).split() if '=' in x)
                    xdo('mousemove %d %d click %d' % (int(m['X']) + int(int(m['WIDTH']) * fx), int(m['Y']) + int(m['HEIGHT']) // 2, button))
                    time.sleep(0.6)
                self.clip('AAA-first', 'clipboard')
                self.assertEqual(self.read('primary'), 'AAA-first')
                self.clip('zz-primary', 'primary')
                self.assertEqual(self.read('clipboard'), 'zz-primary')
                press(.5, 3)
                self.clip('BBB-second', 'clipboard')
                press(.15, 1)
                self.assertEqual(self.read('clipboard'), 'zz-primary')
                press(.5, 1)
                self.assertEqual(self.read('clipboard'), 'BBB-second')
                self.assertEqual(self.read('primary'), 'BBB-second')
                self.assertClean(d)
        finally:
            wm.kill()
            wm.wait()
            subprocess.run(['pkill', 'xclip'], capture_output=True)

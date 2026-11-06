"""Clicks on the daemon's windows and the tools, and the clipboard buffer."""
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

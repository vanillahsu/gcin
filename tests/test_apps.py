"""Real applications typing through each kind of input method module."""
import glob
from harness import *

KEYS = ['e', 'j', 'slash', 'space', 't', 'slash', '6', 'Return']


class Apps(GcinTest):
    @classmethod
    def setUpClass(cls):
        cls.wm = None
        if shutil.which('openbox'):
            cls.wm = subprocess.Popen(['openbox'], env=dict(os.environ, DISPLAY=DISPLAY), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(1)

    @classmethod
    def tearDownClass(cls):
        if cls.wm:
            cls.wm.kill()
            cls.wm.wait()

    def drive(self, cmd, env, keys=KEYS, without_server=False):
        self.needs('xdotool', 'openbox')
        with Daemon(prefix=PLAIN_PREFIX) as d:
            log = d.top + '/app.log'
            open(log, 'w').close()
            e = dict(d.env(), QTAPP_LOG=log, LD_LIBRARY_PATH=PLAIN_PREFIX + '/lib/gcin', **env)
            for k in SAN_OPTIONS:
                e.pop(k, None)
            app = subprocess.Popen(cmd, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                time.sleep(3)
                x = dict(os.environ, DISPLAY=DISPLAY)
                w = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^gcinqt$'], env=x, capture_output=True, text=True).stdout.split()
                self.assertTrue(w, 'no application window')
                subprocess.run(['xdotool', 'windowactivate', '--sync', w[-1]], env=x, capture_output=True, timeout=10)
                time.sleep(0.4)
                if without_server:
                    d.p.kill()
                    d.p.wait()
                    time.sleep(0.3)
                for k in keys:
                    subprocess.run(['xdotool', 'key', '--clearmodifiers', k], env=x, timeout=10)
                    time.sleep(0.1)
                time.sleep(0.5)
                self.assertIsNone(app.poll(), 'the application died')
                if not without_server:
                    self.assertIsNone(d.p.poll(), 'the daemon died')
                lines = [l for l in open(log, encoding='utf8', errors='replace') if l.startswith('LINE')]
                self.assertTrue(lines, 'nothing was typed')
                return lines[-1].split(' ', 1)[1].strip()
            finally:
                app.kill()
                app.wait()

    def gtk(self, ver):
        binary = HELPERS + '/gtk%d_app' % ver
        module = '%s/lib/gtk-%d.0/immodules/im-gcin.so' % (PLAIN_PREFIX, ver)
        query = glob.glob('/usr/lib/*/libgtk-%d-0*/gtk-query-immodules-%d.0' % (ver, ver)) + \
            glob.glob('/usr/lib/*/libgtk%d.0-0/gtk-query-immodules-%d.0' % (ver, ver)) + \
            glob.glob('/usr/lib/*/libgtk%d.0-0*/gtk-query-immodules-%d.0' % (ver, ver))
        if not (os.path.exists(binary) and os.path.exists(module) and query):
            self.skipTest('GTK %d module not built' % ver)
        cache = tempfile.mktemp(prefix='gcin-immodules-')
        with open(cache, 'w') as f:
            subprocess.run([query[0], module], stdout=f, stderr=subprocess.DEVNULL)
        try:
            self.assertEqual(self.drive([binary], {'GTK_IM_MODULE': 'gcin', 'GTK_IM_MODULE_FILE': cache}), '工程')
        finally:
            os.unlink(cache)

    def test_gtk4(self):
        binary = HELPERS + '/gtk4_app'
        modules = glob.glob(PLAIN_PREFIX + '/lib/gtk-4.0/*/immodules/libim-gcin.so')
        if not (os.path.exists(binary) and modules):
            self.skipTest('GTK 4 module not built')
        env = {'GTK_IM_MODULE': 'gcin', 'GTK_PATH': PLAIN_PREFIX + '/lib/gtk-4.0', 'GSK_RENDERER': 'cairo'}
        self.assertEqual(self.drive([binary], env), '工程')
        self.assertEqual(self.drive([binary], env, ['a', 'b', 'c'], without_server=True), 'abc')

    def qt(self, ver):
        binary = HELPERS + '/qt%d_app' % ver
        plugins = '%s/qt%d' % (PLAIN_PREFIX, ver)
        if not (os.path.exists(binary) and glob.glob(plugins + '/platforminputcontexts/*')):
            self.skipTest('Qt%d module not built' % ver)
        self.assertEqual(self.drive([binary], {'QT_QPA_PLATFORM': 'xcb', 'QT_IM_MODULE': 'gcin', 'QT_PLUGIN_PATH': plugins}), '工程')

    def test_gtk3(self):
        self.gtk(3)

    def test_gtk2(self):
        self.gtk(2)

    def test_qt6(self):
        self.qt(6)

    def test_qt5(self):
        self.qt(5)

    def test_xim_root(self):
        self.assertEqual(self.drive([HELPERS + '/xim_client', 'root'], {}, ['ctrl+space'] + KEYS), '工程')

    def test_xim_over_the_spot(self):
        self.assertEqual(self.drive([HELPERS + '/xim_client', 'over'], {}, ['ctrl+space'] + KEYS), '工程')

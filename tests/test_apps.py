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

    def gtk_env(self, ver):
        """The environment for gtk%d_app with the gcin module; the caller removes GTK_IM_MODULE_FILE."""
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
        self.addCleanup(os.unlink, cache)
        return {'GTK_IM_MODULE': 'gcin', 'GTK_IM_MODULE_FILE': cache, 'GDK_BACKEND': 'x11'}

    def gtk(self, ver):
        self.assertEqual(self.drive([HELPERS + '/gtk%d_app' % ver], self.gtk_env(ver)), '工程')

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

    def gtk_password(self, ver):
        env = dict(self.gtk_env(ver), GTKAPP_PASSWORD='1')
        self.assertEqual(self.drive([HELPERS + '/gtk%d_app' % ver], env, ['a', 'b', 'c']), 'abc')

    def test_gtk3_password_skips_the_input_method(self):
        self.gtk_password(3)

    def test_gtk2_password_skips_the_input_method(self):
        self.gtk_password(2)

    def test_gtk3_popup_follows_the_scale_factor(self):
        cmd = [HELPERS + '/gtk3_app']
        env = self.gtk_env(3)
        x1, y1 = self.popup_offset(cmd, dict(env, GDK_SCALE='1'))
        x2, y2 = self.popup_offset(cmd, dict(env, GDK_SCALE='2'))
        self.assertLess(abs(x2 - 2 * x1), 4, (x1, y1, x2, y2))
        self.assertLess(abs(y2 - 2 * y1), 4, (x1, y1, x2, y2))

    def test_gtk3_on_wayland_outside_a_wayland_session(self):
        env = dict(self.gtk_env(3), GDK_BACKEND='wayland')
        self.on_wayland([HELPERS + '/gtk3_app'], env, 'backend=wayland', 'GTK has no Wayland backend here')

    def test_qt6(self):
        self.qt(6)

    def test_qt5(self):
        self.qt(5)

    def qt_env(self, ver, **env):
        plugins = '%s/qt%d' % (PLAIN_PREFIX, ver)
        if not (os.path.exists('%s/qt%d_app' % (HELPERS, ver)) and glob.glob(plugins + '/platforminputcontexts/*')):
            self.skipTest('Qt%d module not built' % ver)
        return dict({'QT_IM_MODULE': 'gcin', 'QT_PLUGIN_PATH': plugins}, **env)

    def password(self, ver):
        env = self.qt_env(ver, QT_QPA_PLATFORM='xcb', QTAPP_PASSWORD='1')
        self.assertEqual(self.drive(['%s/qt%d_app' % (HELPERS, ver)], env, ['a', 'b', 'c']), 'abc')

    def test_qt6_password_skips_the_input_method(self):
        self.password(6)

    def test_qt5_password_skips_the_input_method(self):
        self.password(5)

    def popup_offset(self, cmd, env):
        """Where the candidate window opens, relative to the application window."""
        self.needs('xdotool', 'openbox', 'xwininfo')
        x = dict(os.environ, DISPLAY=DISPLAY)

        def origin(win):
            i = subprocess.run(['xwininfo', '-id', win], env=x, capture_output=True, text=True).stdout
            if 'IsViewable' not in i:
                return None
            return tuple(int(n) for n in re.findall(r'Absolute upper-left [XY]:\s+(-?\d+)', i))

        with Daemon(prefix=PLAIN_PREFIX) as d:
            e = dict(d.env(), LD_LIBRARY_PATH=PLAIN_PREFIX + '/lib/gcin', QTAPP_LOG=d.top + '/app.log', **env)
            for k in SAN_OPTIONS:
                e.pop(k, None)
            app = subprocess.Popen(cmd, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                time.sleep(3)
                w = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^gcinqt$'], env=x, capture_output=True, text=True).stdout.split()
                self.assertTrue(w, 'no application window')
                subprocess.run(['xdotool', 'windowactivate', '--sync', w[-1]], env=x, capture_output=True, timeout=10)
                time.sleep(0.4)
                for k in ['e', 'j', 'slash', 'space', 'Down']:
                    subprocess.run(['xdotool', 'key', '--clearmodifiers', k], env=x, timeout=10)
                    time.sleep(0.1)
                time.sleep(0.5)
                tree = subprocess.run(['xwininfo', '-root', '-tree'], env=x, capture_output=True, text=True).stdout
                popups = [origin(m) for m in re.findall(r'(0x[0-9a-f]+) "gcin":', tree)]
                popups = [p for p in popups if p]
                self.assertTrue(popups, 'no candidate window')
                base = origin(w[-1])
                return popups[0][0] - base[0], popups[0][1] - base[1]
            finally:
                app.kill()
                app.wait()

    def popup_scaled(self, ver):
        cmd = ['%s/qt%d_app' % (HELPERS, ver)]
        x1, y1 = self.popup_offset(cmd, self.qt_env(ver, QT_QPA_PLATFORM='xcb', QT_SCALE_FACTOR='1'))
        x2, y2 = self.popup_offset(cmd, self.qt_env(ver, QT_QPA_PLATFORM='xcb', QT_SCALE_FACTOR='2'))
        self.assertLess(abs(x2 - 2 * x1), 4, (x1, y1, x2, y2))
        self.assertLess(abs(y2 - 2 * y1), 4, (x1, y1, x2, y2))

    def test_qt6_popup_follows_the_device_pixel_ratio(self):
        self.popup_scaled(6)

    def test_qt5_popup_follows_the_device_pixel_ratio(self):
        self.popup_scaled(5)

    def on_wayland(self, cmd, env, started, no_backend):
        # GTK_IM_MODULE and QT_IM_MODULE apply to every application, and sessions
        # started from a tty do not say XDG_SESSION_TYPE=wayland
        self.needs('weston')
        with Daemon(prefix=PLAIN_PREFIX) as d:
            base = d.env()
            log = d.top + '/app.log'
            comp = subprocess.Popen(['weston', '--backend=headless-backend.so', '--socket=gcin-test-wl', '--no-config'],
                                    env=base, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                time.sleep(2)
                self.assertIsNone(comp.poll(), 'the compositor died')
                for session in (None, 'tty'):
                    open(log, 'w').close()
                    e = dict(base, QTAPP_LOG=log, LD_LIBRARY_PATH=PLAIN_PREFIX + '/lib/gcin', WAYLAND_DISPLAY='gcin-test-wl', **env)
                    for k in SAN_OPTIONS:
                        e.pop(k, None)
                    if session:
                        e['XDG_SESSION_TYPE'] = session
                    app = subprocess.Popen(cmd, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    try:
                        time.sleep(2)
                        self.assertIsNone(app.poll(), 'the application died with XDG_SESSION_TYPE=%s' % session)
                        if started not in open(log, encoding='utf8').read():
                            self.skipTest(no_backend)
                    finally:
                        app.kill()
                        app.wait()
            finally:
                comp.kill()
                comp.wait()

    def wayland_outside_a_session(self, ver):
        self.on_wayland(['%s/qt%d_app' % (HELPERS, ver)], self.qt_env(ver, QT_QPA_PLATFORM='wayland'),
                        'platform=wayland', 'Qt has no Wayland platform here')

    def test_qt6_on_wayland_outside_a_wayland_session(self):
        self.wayland_outside_a_session(6)

    def test_qt5_on_wayland_outside_a_wayland_session(self):
        self.wayland_outside_a_session(5)

    def test_xim_root(self):
        self.assertEqual(self.drive([HELPERS + '/xim_client', 'root'], {}, ['ctrl+space'] + KEYS), '工程')

    def test_xim_over_the_spot(self):
        self.assertEqual(self.drive([HELPERS + '/xim_client', 'over'], {}, ['ctrl+space'] + KEYS), '工程')

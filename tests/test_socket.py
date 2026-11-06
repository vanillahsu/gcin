"""Where the socket lives, and who else could get at it."""
import pwd
import stat
from harness import *

USER = pwd.getpwuid(os.getuid()).pw_name
TMP_DIR = '/tmp/gcin-' + USER
NAME = 'socket-%s-gcin' % (DISPLAY if '.' in DISPLAY else DISPLAY + '.0')


class Socket(GcinTest):
    def start(self, env=None, setup=None):
        d = Daemon(prefix=PLAIN_PREFIX, env=env or {}, setup=setup)
        return d

    def answers(self, d, path):
        for _ in range(100):
            if os.path.exists(path):
                break
            time.sleep(0.05)
        self.assertTrue(stat.S_ISSOCK(os.lstat(path).st_mode), path)
        d.sock = path
        c = Client(d)
        self.assertEqual(c.type('ej/ t/6') + c.key(ENTER), '工程')

    def test_runtime_directory(self):
        with self.start() as d:
            self.assertEqual(stat.S_IMODE(os.lstat(d.runtime + '/gcin').st_mode), 0o700)
            self.answers(d, '%s/gcin/%s' % (d.runtime, NAME))

    def test_runtime_directory_others_can_write(self):
        self.needs_container()

        def setup(d):
            os.chmod(d.runtime, 0o777)
        shutil.rmtree(TMP_DIR, ignore_errors=True)
        with self.start(setup=setup) as d:
            self.answers(d, '%s/%s' % (TMP_DIR, NAME))

    def test_no_runtime_directory(self):
        self.needs_container()
        shutil.rmtree(TMP_DIR, ignore_errors=True)
        with self.start(env={'XDG_RUNTIME_DIR': ''}) as d:
            self.assertEqual(stat.S_IMODE(os.lstat(TMP_DIR).st_mode), 0o700)
            self.answers(d, '%s/%s' % (TMP_DIR, NAME))

    def needs_container(self):
        if not CONTAINER:
            self.skipTest('changes /tmp/gcin-<user>; set GCIN_TEST_CONTAINER=1')

    def hostile(self, make):
        self.needs_container()
        shutil.rmtree(TMP_DIR, ignore_errors=True)
        if os.path.islink(TMP_DIR):
            os.unlink(TMP_DIR)
        make()
        try:
            with self.start(env={'XDG_RUNTIME_DIR': ''}) as d:
                self.answers(d, '%s/.gcin/run/%s' % (d.home, NAME))
                self.assertEqual(stat.S_IMODE(os.lstat(d.home + '/.gcin/run').st_mode), 0o700)
        finally:
            if os.path.islink(TMP_DIR):
                os.unlink(TMP_DIR)
            else:
                shutil.rmtree(TMP_DIR, ignore_errors=True)

    def test_tmp_directory_others_can_write(self):
        def make():
            os.mkdir(TMP_DIR)
            os.chmod(TMP_DIR, 0o777)
        self.hostile(make)

    def test_tmp_directory_is_a_symlink(self):
        target = tempfile.mkdtemp(prefix='gcin-target-')
        self.hostile(lambda: os.symlink(target, TMP_DIR))
        self.assertEqual(os.listdir(target), [])
        shutil.rmtree(target)

    def test_slash_in_names(self):
        with self.start(env={'XMODIFIERS': '@im=a/../b'}) as d:
            self.assertTrue(any(n.endswith('-a_') for n in os.listdir(d.runtime + '/gcin')))

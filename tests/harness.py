"""Shared pieces of the gcin test suite. tests/run.sh sets the environment."""
import os
import random
import re
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import unittest

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASAN_BUILD = os.environ.get('GCIN_TEST_ASAN_BUILD', '')
ASAN_PREFIX = os.environ.get('GCIN_TEST_ASAN_PREFIX', '')
PLAIN_BUILD = os.environ.get('GCIN_TEST_PLAIN_BUILD', '')
PLAIN_PREFIX = os.environ.get('GCIN_TEST_PLAIN_PREFIX', '')
HELPERS = os.environ.get('GCIN_TEST_HELPERS', '')
DISPLAY = os.environ.get('DISPLAY', ':99')
SCALE = float(os.environ.get('GCIN_TEST_SCALE', '1'))
# may click every button, including the one that uploads phrases
NO_NETWORK = os.environ.get('GCIN_TEST_NO_NETWORK') == '1'
# may change things outside its own directories, such as /tmp/gcin-<user>
CONTAINER = os.environ.get('GCIN_TEST_CONTAINER') == '1'

SHIFT, CTRL, ALT = 1, 4, 8
PRESS, RELEASE, FOCUS_IN, FOCUS_OUT, RESET, GET_PREEDIT, MESSAGE = 1, 2, 4, 8, 0x80, 0x40, 0x200
LEFT, HOME_KEY, END, ENTER, ESC = 0xff51, 0xff50, 0xff57, 0xff0d, 0xff1b
SPECIAL = [0xff51, 0xff52, 0xff53, 0xff54, 0xff50, 0xff57, 0xff0d, 0xff1b, 0xff08,
           0xffff, 0xff09, 0xff55, 0xff56, 0xffe1, 0xffe3, 0xffe5, 0xff8d, 0xffb1]
ASCII_KEYS = [ord(c) for c in "abcdefghijklmnopqrstuvwxyz0123456789 ,./;'-=[]\\`"]
SAN_OPTIONS = {
    'ASAN_OPTIONS': 'detect_leaks=0:detect_odr_violation=0:abort_on_error=0:exitcode=99',
    'UBSAN_OPTIONS': 'print_stacktrace=0:halt_on_error=0',
}

# Daemon input methods reachable with ctrl-alt-<key>; 6 is the default.
IM_CASES = [
    ('tsin', '6', {}),
    ('tsin hsu', '6', {'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}),
    ('tsin pinyin', '6', {'phonetic-keyboard2': 'pinyin 1234567890 1 1'}),
    ('tsin edit mode', '6', {'tsin-buffer-editing-mode': '1', 'tsin-use-pho-near': '1'}),
    ('tsin en preselect', '6', {'en-pre-select': '1', 'gcin-eng-phrase-enabled': '1'}),
    ('pho', '3', {}),
    ('pho hsu', '3', {'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}),
    ('cj', '1', {}),
    ('cj phrase', '1', {'gtab-auto-select-by_phrase': '1'}),
    ('cj5 preselect', '2', {'gtab-pre-select': '1', 'gtab-phrase-pre-select': '1'}),
    ('dayi', '7', {}),
    ('array30', '8', {}),
    ('symbols', ',', {}),
    ('symbol table', '4', {}),
    ('intcode', '0', {}),
    ('anthy', '=', {'__anthy': '1'}),
    ('EN', 'e', {}),
]
# only when libchewing was found
if os.path.exists(ASAN_PREFIX + '/lib/gcin/chewing-module.so'):
    IM_CASES += [
        ('chewing', '[', {'__chewing': '1'}),
        ('chewing hsu', '[', {'__chewing': '1', 'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}),
    ]
# only when built with GCIN_MCBOPOMOFO_SOURCE
if os.path.exists(ASAN_PREFIX + '/lib/gcin/mcbopomofo-module.so'):
    IM_CASES += [
        ('mcbopomofo', ';', {'__mcbopomofo': '1'}),
        ('mcbopomofo hsu', ';', {'__mcbopomofo': '1', 'phonetic-keyboard2': 'hsu asdfghjkl 1 1'}),
    ]
# only when librime was found
if os.path.exists(ASAN_PREFIX + '/lib/gcin/rime-module.so'):
    IM_CASES += [('rime', "'", {'__rime': '1'})]


def scaled(n):
    return max(1, int(n * SCALE))


def req(no, key=0, state=0, win=0x200001):
    return struct.pack('<IIIIhhII24s', no, win, 0, 1, 10, 10, key, state, b'')


def sanitizer_report(text):
    """The first sanitizer finding in a log, or None."""
    m = re.search(r'ERROR: AddressSanitizer: ([\w-]+)', text)
    if m:
        frames = re.findall(r'#\d+ 0x[0-9a-f]+ in (\S+) \S*?([\w.-]+:\d+)', text)
        return 'ASan %s: %s' % (m.group(1), ' < '.join('%s %s' % f for f in frames[:4]))
    found = sorted(set(re.findall(r'([\w.-]+:\d+):\d+: runtime error: ([^\n]{0,70})', text)))
    if found:
        return 'UBSan ' + '; '.join('%s: %s' % f for f in found[:8])
    return None


class Daemon:
    """A daemon in its own home and runtime directory."""

    def __init__(self, conf=None, prefix=None, gtab_list=None, setup=None, env=None, nofile=None):
        self.prefix = prefix or ASAN_PREFIX
        self.top = tempfile.mkdtemp(prefix='gcin-')
        self.home = self.top + '/home'
        self.runtime = self.top + '/run'
        self.conf, self.gtab_list, self.setup, self.extra_env, self.nofile = conf or {}, gtab_list, setup, env or {}, nofile
        self.log = self.top + '/daemon.log'
        self.sock = '%s/gcin/socket-%s-gcin' % (self.runtime, DISPLAY if '.' in DISPLAY else DISPLAY + '.0')

    def env(self):
        env = dict(os.environ, HOME=self.home, DISPLAY=DISPLAY, NO_AT_BRIDGE='1',
                   XDG_RUNTIME_DIR=self.runtime, LC_ALL='zh_TW.UTF-8', XMODIFIERS='@im=gcin',
                   GCIN_ERR_COREDUMP='1', **SAN_OPTIONS)
        env['GCIN_IM_CLIENT_NO_AUTO_EXEC'] = '1'   # no stray daemons from tools
        # under ASan, dlopen does not see the daemon's RUNPATH
        env['LD_LIBRARY_PATH'] = self.prefix + '/lib/gcin'
        env.pop('XDG_SESSION_TYPE', None)
        env.pop('WAYLAND_DISPLAY', None)
        env.update(self.extra_env)
        return env

    def __enter__(self):
        if CONTAINER:   # a daemon left by an earlier failure would hold the XIM server name
            subprocess.run(['pkill', '-x', 'gcin'], capture_output=True)
        os.makedirs(self.home + '/.gcin/config')
        os.makedirs(self.runtime, mode=0o700)
        subprocess.run([self.prefix + '/share/gcin/script/gcin-user-setup',
                        self.prefix + '/share/gcin/table', self.prefix + '/bin'],
                       env=dict(self.env(), LC_ALL='C'), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        table = self.prefix + '/share/gcin/table/gtab.list'
        conf = dict(self.conf)
        if conf.pop('__anthy', None):
            self.gtab_list = open(table, encoding='utf8').read().replace('!日本anthy', '日本anthy')
        if conf.pop('__chewing', None):
            self.gtab_list = (self.gtab_list or open(table, encoding='utf8').read()).replace('!新酷音', '新酷音')
        if conf.pop('__mcbopomofo', None):
            self.gtab_list = (self.gtab_list or open(table, encoding='utf8').read()).replace('!小麥注音', '小麥注音')
        if conf.pop('__rime', None):
            self.gtab_list = (self.gtab_list or open(table, encoding='utf8').read()).replace('!Rime', 'Rime')
        if self.gtab_list is not None:
            with open(self.home + '/.gcin/gtab.list', 'w', encoding='utf8') as f:
                f.write(self.gtab_list)
        conf.setdefault('gcin-init-im-enabled', '1')
        for k, v in conf.items():
            with open('%s/.gcin/config/%s' % (self.home, k), 'w', errors='surrogateescape') as f:
                f.write(v + '\n')
        if self.setup:
            self.setup(self)

        def limit():
            if self.nofile:
                import resource
                resource.setrlimit(resource.RLIMIT_NOFILE, (self.nofile, self.nofile))
        self.p = subprocess.Popen([self.prefix + '/bin/gcin'], env=self.env(), cwd=self.home, preexec_fn=limit,
                                  stdout=open(self.log, 'w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        for _ in range(200):
            if os.path.exists(self.sock) or self.p.poll() is not None:
                break
            time.sleep(0.05)
        time.sleep(0.5)
        return self

    def __exit__(self, *a):
        if self.p.poll() is None:
            self.p.kill()
        self.p.wait()
        subprocess.run(['pkill', '-f', 'error-dialog'], capture_output=True)
        if not a[0]:
            shutil.rmtree(self.top, ignore_errors=True)

    def problem(self):
        """What went wrong so far, or None."""
        time.sleep(0.1)
        text = open(self.log, errors='replace').read()
        rep = sanitizer_report(text)
        if rep:
            return rep
        if self.p.poll() is not None:
            lines = [x for x in text.splitlines() if x.strip()]
            return 'exited with %s: %s' % (self.p.returncode, lines[-1][:120] if lines else '')
        return None


class Client:
    """The daemon's socket protocol, as the client library speaks it."""

    def __init__(self, daemon, win=0x200001, timeout=25):
        self.win = win
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(timeout)
        self.s.connect(daemon.sock)
        self.s.sendall(req(FOCUS_IN, win=win))

    def recvn(self, n):
        b = b''
        while len(b) < n:
            d = self.s.recv(n - len(b))
            if not d:
                raise EOFError
            b += d
        return b

    def key(self, k, state=0):
        if isinstance(k, str):
            k = ord(k)
        self.s.sendall(req(PRESS, k, state, win=self.win))
        flag, n = struct.unpack('<II', self.recvn(8))
        return self.recvn(n).rstrip(b'\0').decode('utf8', 'replace') if n else ''

    def type(self, keys):
        return ''.join(self.key(c) for c in keys)

    def focus(self):
        self.s.sendall(req(FOCUS_IN, win=self.win))

    def release(self, k, state=0):
        if isinstance(k, str):
            k = ord(k)
        self.s.sendall(req(RELEASE, k, state, win=self.win))
        flag, n = struct.unpack('<II', self.recvn(8))
        return self.recvn(n).rstrip(b'\0').decode('utf8', 'replace') if n else ''

    def preedit(self):
        """the text being composed"""
        self.s.sendall(req(GET_PREEDIT, win=self.win))
        n, = struct.unpack('<i', self.recvn(4))
        text = self.recvn(n).rstrip(b'\0').decode('utf8', 'replace')
        a, = struct.unpack('<i', self.recvn(4))
        if a > 0:
            self.recvn(a * 8)
        self.recvn(8)
        return text

    def switch(self, im):
        if im != '6':
            self.key(ord(im), CTRL | ALT)
            time.sleep(0.4)


def message(daemon, text):
    c = Client(daemon)
    data = text.encode() + b'\0'
    c.s.sendall(req(MESSAGE) + struct.pack('<h', len(data)) + data)
    time.sleep(0.5)
    c.s.close()


def random_key(r):
    """Mostly plain typing, with shifted keys, shortcuts and special keys."""
    x = r.random()
    if x < .62:
        return r.choice(ASCII_KEYS), 0
    if x < .76:
        return r.choice(SPECIAL), 0
    if x < .84:
        return r.choice(ASCII_KEYS), SHIFT
    if x < .88:
        return ord(r.choice('abcdefghijklmnopqrstuvwxyz0123456789')), ALT | SHIFT
    if x < .92:
        return ord(r.choice('123456789eu')), CTRL
    return r.choice(ASCII_KEYS), 0


def foreign_key(r):
    """What other keyboard layouts and damaged clients send."""
    x = r.random()
    state = r.choice([0, 0, 0, SHIFT, CTRL, ALT, r.getrandbits(16)])
    if x < .35:
        return r.randrange(0x80, 0x100), state
    if x < .45:
        return r.randrange(0x100, 0x3000), state
    if x < .55:
        return 0x1000000 + r.randrange(0x80, 0x20000), state
    if x < .72:
        return 0xfe00 + r.randrange(0x200), state
    if x < .80:
        return r.getrandbits(32), state
    return r.choice(ASCII_KEYS), state


class GcinTest(unittest.TestCase):
    def assertClean(self, daemon, context=''):
        problem = daemon.problem()
        if problem:
            self.fail('%s %s' % (context, problem))

    def needs(self, *tools):
        for t in tools:
            if not shutil.which(t):
                self.skipTest(t + ' is not installed')


def run_tool(path, args, cwd, timeout=15, stdin=b''):
    """Runs a build tool; returns (finding or None, timed out)."""
    env = dict(os.environ, HOME=cwd, DISPLAY=DISPLAY, NO_GTK_INIT='', GCIN_NO_RELOAD='',
               GCIN_IM_CLIENT_NO_AUTO_EXEC='1', **SAN_OPTIONS)
    try:
        p = subprocess.run([path] + args, cwd=cwd, env=env, capture_output=True, timeout=timeout, input=stdin)
    except subprocess.TimeoutExpired:
        return None, True
    text = p.stderr.decode('utf8', 'replace')
    rep = sanitizer_report(text)
    if not rep and p.returncode in (-11, -6, -7, -8):
        rep = 'signal %d' % -p.returncode
    return rep, False

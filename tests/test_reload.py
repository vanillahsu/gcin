"""Settings are reloaded under whatever the daemon is doing."""
from harness import *

RK = [ord(x) for x in 'abcdefghijklmnopqrstuvwxyz0123456789 ,./;'] + [ENTER, 0xff08, ESC]


class Reload(GcinTest):
    def test_each_input_method(self):
        for name, im, conf in IM_CASES:
            with self.subTest(name):
                with Daemon(conf=conf) as d:
                    r = random.Random(name)
                    c = Client(d)
                    c.switch(im)
                    for _ in range(4):
                        for k in r.choices(RK, k=30):
                            c.key(k)
                        message(d, 'reload')
                    for k in r.choices(RK, k=60):
                        c.key(k)
                    self.assertClean(d)

    def test_before_any_client(self):
        with Daemon() as d:
            message(d, 'reload')
            message(d, 'reload kbm')
            c = Client(d)
            self.assertEqual(c.type('ej/ t/6') + c.key(ENTER), '工程')
            self.assertClean(d)

    def test_list_shrinks_under_current_method(self):
        with Daemon() as d:
            c = Client(d)
            c.switch('1')
            c.type('abc ')
            with open(d.home + '/.gcin/gtab.list', 'w', encoding='utf8') as f:
                f.write('詞音 6 !TSIN tsin.png\n注音 3 !PHO juyin.png\n')
            message(d, 'reload')
            r = random.Random(1)
            for k in r.choices(RK, k=200):
                c.key(k)
            self.assertClean(d)

    def test_list_reordered_under_tsin(self):
        with Daemon() as d:
            c = Client(d)
            lines = open(d.prefix + '/share/gcin/table/gtab.list', encoding='utf8').read().splitlines()
            lines.reverse()
            with open(d.home + '/.gcin/gtab.list', 'w', encoding='utf8') as f:
                f.write('\n'.join(lines) + '\n')
            message(d, 'reload')
            self.assertEqual(c.type('ej/ t/6') + c.key(ENTER), '工程')
            self.assertClean(d)

    def test_two_clients_on_tables(self):
        with Daemon() as d:
            a = Client(d)
            a.switch('1')
            a.key(ord('a'))
            b = Client(d, win=0x300001)
            b.switch('2')
            b.key(ord('a'))
            message(d, 'reload')
            r = random.Random(4)
            a.focus()
            for k in r.choices(RK, k=100):
                a.key(k)
            b.focus()
            for k in r.choices(RK, k=100):
                b.key(k)
            self.assertClean(d)

    def test_two_clients_on_modules(self):
        with Daemon(conf={'__anthy': '1'}) as d:
            a = Client(d)
            a.switch('=')
            a.key(ord('a'))
            b = Client(d, win=0x300001)
            b.switch('0')
            b.key(ord('a'))
            message(d, 'reload')
            r = random.Random(5)
            a.focus()
            for k in r.choices(RK, k=100):
                a.key(k)
            b.focus()
            for k in r.choices(RK, k=100):
                b.key(k)
            self.assertClean(d)

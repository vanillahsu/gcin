"""Random keys in every input method."""
from harness import *


class Keys(GcinTest):
    def run_keys(self, source, count):
        for name, im, conf in IM_CASES:
            with self.subTest(name):
                with Daemon(conf=conf) as d:
                    r = random.Random(name)
                    last = []
                    try:
                        c = Client(d)
                        c.switch(im)
                        for i in range(count):
                            k, st = source(r)
                            last = (last + [(hex(k), st)])[-4:]
                            c.key(k, st)
                            if i % 25 == 0:
                                c.preedit()
                            if i % 40 == 7:
                                c.s.sendall(req(FOCUS_OUT))
                                c.focus()
                    except OSError as e:
                        self.fail('%r last keys %s %s' % (e, last, d.problem()))
                    except EOFError:
                        self.fail('connection lost, last keys %s %s' % (last, d.problem()))
                    self.assertClean(d, str(last))

    def test_typing(self):
        self.run_keys(random_key, scaled(400))

    def test_foreign_keys(self):
        self.run_keys(foreign_key, scaled(300))

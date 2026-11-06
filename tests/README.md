# Tests

`tests/run.sh` builds gcin twice under `/tmp/gcin-test`: with ASan and UBSan for the
daemon and tools, and without them for applications that load the input method modules.
It then starts its own Xvfb and runs the Python tests. A test fails on a wrong result,
on any sanitizer report and when the daemon exits.

    tests/run.sh                                  # everything
    tests/run.sh test_typing                      # one module
    tests/run.sh test_typing.Typing.test_phrase   # one test
    GCIN_TEST_SCALE=5 tests/run.sh test_keys      # more random input

The easiest way to get the dependencies is the container, which has no network:

    tests/docker-run.sh                           # Debian 13
    tests/docker-run.sh -b debian:12 test_apps
    tests/docker-run.sh -p linux/amd64

| Module | Covers |
|---|---|
| `test_typing` | text that must come out right |
| `test_protocol` | misbehaving clients on the daemon's socket |
| `test_keys` | random keys in every input method, including other keyboard layouts |
| `test_files` | damaged, oversized, empty and missing user files; bad settings; damaged binary tables |
| `test_reload` | settings reloaded while typing, and input method lists that change |
| `test_tools` | table converters and command line tools on bad input |
| `test_client` | the client library when the server stops, dies, is not installed or sends bad replies |
| `test_env` | unusual environments: shell characters in `HOME`, no passwd entry, long variables, TCP |
| `test_socket` | where the socket lives, and hostile directories |
| `test_xim` | damaged packets on the XIM transport (needs python3-xlib) |
| `test_apps` | real GTK, Qt and XIM applications typing through the modules |
| `test_gui` | clicks on the daemon and tool windows; gcb copy and paste back |

`tests/check-build-options.sh` builds every optional feature turned off, with both
build systems.

Two groups of tests only run when told they are safe:

- `GCIN_TEST_NO_NETWORK=1`: `test_gui` clicks at random, which can reach the button
  that uploads phrases.
- `GCIN_TEST_CONTAINER=1`: `test_socket` removes and recreates `/tmp/gcin-<user>`.

The container sets both. Random tests use fixed seeds, so a failure repeats. They do not
cover the system tray's appearance or a real Wayland desktop.

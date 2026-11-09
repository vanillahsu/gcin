#!/bin/bash
# Builds gcin twice and runs the test suite.
#   tests/run.sh                 everything
#   tests/run.sh test_typing     one module; also test_typing.Typing.test_phrase
# GCIN_TEST_DIR    where to build (default /tmp/gcin-test)
# GCIN_TEST_SCALE  multiplies the random test counts (default 1)
set -u
SRC=$(cd "$(dirname "$0")/.." && pwd)
DIR=${GCIN_TEST_DIR:-/tmp/gcin-test}
JOBS=$(nproc 2>/dev/null || echo 4)
mkdir -p "$DIR"

SAN="-g -O1 -fsanitize=address,undefined -fno-sanitize=alignment,shift -fno-omit-frame-pointer -fno-sanitize-recover=address"
SANLD="-fsanitize=address,undefined"

# McBopomofo is built when its source tree is there, as in the test image
MCB=()
if [ -f /opt/fcitx5-mcbopomofo/src/KeyHandler.cpp ]; then
  MCB=(-DGCIN_USE_MCBOPOMOFO=ON -DGCIN_MCBOPOMOFO_SOURCE=/opt/fcitx5-mcbopomofo)
fi
# and Guanyinma, whose crates the image has fetched
if [ -f /opt/keykey/Source/Guanyinma/Cargo.toml ]; then
  MCB+=(-DGCIN_USE_GUANYINMA=ON -DGCIN_GUANYINMA_SOURCE=/opt/keykey "-DGCIN_CARGO_ARGS=--locked;--offline")
fi

echo "== sanitizer build"
cmake -S "$SRC" -B "$DIR/asan" ${MCB[@]+"${MCB[@]}"} -DCMAKE_BUILD_TYPE=None -DGCIN_HARDENING=OFF -DGCIN_USE_QT5=OFF -DGCIN_USE_QT6=OFF \
  -DCMAKE_INSTALL_PREFIX="$DIR/asan-install" -DCMAKE_INSTALL_LIBDIR=lib \
  "-DCMAKE_C_FLAGS=$SAN" "-DCMAKE_CXX_FLAGS=$SAN" "-DCMAKE_EXE_LINKER_FLAGS=$SANLD" \
  "-DCMAKE_SHARED_LINKER_FLAGS=$SANLD" "-DCMAKE_MODULE_LINKER_FLAGS=$SANLD" > "$DIR/asan.log" 2>&1 || { tail -20 "$DIR/asan.log"; exit 2; }
ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0 cmake --build "$DIR/asan" -j"$JOBS" >> "$DIR/asan.log" 2>&1 || { grep -E 'error|Error ' "$DIR/asan.log" | head -20; exit 2; }
ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0 cmake --install "$DIR/asan" > /dev/null 2>&1

echo "== plain build, for applications that load the modules"
PLAIN=$DIR/plain-install
cmake -S "$SRC" -B "$DIR/plain" ${MCB[@]+"${MCB[@]}"} -DCMAKE_INSTALL_PREFIX="$PLAIN" -DCMAKE_INSTALL_LIBDIR=lib \
  -DGCIN_QT5_IM_DIR="$PLAIN/qt5/platforminputcontexts" -DGCIN_QT6_IM_DIR="$PLAIN/qt6/platforminputcontexts" > "$DIR/plain.log" 2>&1 || { tail -20 "$DIR/plain.log"; exit 2; }
cmake --build "$DIR/plain" -j"$JOBS" >> "$DIR/plain.log" 2>&1 || { grep -E 'error|Error ' "$DIR/plain.log" | head -20; exit 2; }
cmake --install "$DIR/plain" > /dev/null 2>&1

echo "== helpers"
H=$DIR/helpers
mkdir -p "$H"
LIB=$PLAIN/lib/gcin
gcc -std=gnu99 -w -I"$SRC/im-client" -o "$H/client_probe" "$SRC/tests/helpers/client_probe.c" -L"$LIB" -lgcin-im-client -lX11 -Wl,-rpath,"$LIB" || exit 2
gcc -std=gnu99 -g -w -fsanitize=address,undefined -I"$SRC/im-client" -include X11/Xlib.h -o "$H/client_fuzz" "$SRC/tests/helpers/client_fuzz.c" \
  -L"$DIR/asan-install/lib/gcin" -lgcin-im-client -lX11 -Wl,-rpath,"$DIR/asan-install/lib/gcin" || exit 2
gcc -std=gnu99 -w -o "$H/xim_client" "$SRC/tests/helpers/xim_client.c" -lX11 || exit 2
for v in 3 2; do
  if pkg-config --exists gtk+-$v.0; then
    gcc -w -o "$H/gtk${v}_app" "$SRC/tests/helpers/gtk_app.c" $(pkg-config --cflags --libs gtk+-$v.0)
  fi
done
if pkg-config --exists gtk4; then
  gcc -w -o "$H/gtk4_app" "$SRC/tests/helpers/gtk4_app.c" $(pkg-config --cflags --libs gtk4)
fi
for v in 6 5; do
  P="Qt${v}Widgets Qt${v}Gui Qt${v}Core"
  if pkg-config --exists $P; then
    g++ -std=gnu++17 -fPIC -w $(pkg-config --cflags $P) "$SRC/tests/helpers/qt_app.cpp" -o "$H/qt${v}_app" $(pkg-config --libs $P)
  fi
done

N=$((90 + $$ % 200))
while [ -e /tmp/.X$N-lock ]; do N=$((N + 1)); done
Xvfb :$N -screen 0 1280x800x24 > /dev/null 2>&1 &
XVFB=$!
trap 'kill $XVFB 2> /dev/null' EXIT
sleep 2

export DISPLAY=:$N
export GCIN_TEST_ASAN_BUILD=$DIR/asan GCIN_TEST_ASAN_PREFIX=$DIR/asan-install
export GCIN_TEST_PLAIN_BUILD=$DIR/plain GCIN_TEST_PLAIN_PREFIX=$PLAIN
export GCIN_TEST_HELPERS=$H
export PYTHONDONTWRITEBYTECODE=1 PYTHONWARNINGS=ignore
cd "$SRC/tests" || exit 2
echo "== tests"
if [ $# -gt 0 ]; then
  python3 -m unittest -v "$@"
else
  python3 -m unittest discover -v -s . -p 'test_*.py'
fi

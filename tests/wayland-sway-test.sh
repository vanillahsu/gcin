#!/bin/bash
# Runs an end-to-end typing test for gcin-wayland inside headless Sway
# (wlroots) with XWayland, foot (text-input-v3), and wtype.
#   tests/wayland-sway-test.sh [-b debian:13]
set -eu

BASE=debian:13
while getopts "b:" o; do
  case $o in
    b) BASE=$OPTARG ;;
    *) exit 2 ;;
  esac
done

SRC=$(cd "$(dirname "$0")/.." && pwd)
BASE_IMAGE=gcin-test:$(echo "$BASE" | tr ':/' '-')
SWAY_IMAGE=gcin-test-sway:$(echo "$BASE" | tr ':/' '-')

docker build -q --build-arg BASE="$BASE" -t "$BASE_IMAGE" -f "$SRC/tests/Dockerfile" "$SRC/tests" > /dev/null
docker build -q -t "$SWAY_IMAGE" - <<EOF > /dev/null
FROM $BASE_IMAGE
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
      sway xwayland foot wtype dbus-x11 \
    && rm -rf /var/lib/apt/lists/*
EOF

exec docker run --rm --network none -v "$SRC:/src:ro" "$SWAY_IMAGE" sh -c '
set -eu
cmake -S /src -B /tmp/build -DCMAKE_INSTALL_PREFIX=/tmp/prefix -DGCIN_USE_WAYLAND=ON >/dev/null
cmake --build /tmp/build -j >/dev/null 2>&1
cmake --install /tmp/build >/dev/null

export XDG_RUNTIME_DIR=/tmp/wlrun
export HOME=/tmp/home
mkdir -p "$XDG_RUNTIME_DIR" "$HOME/.gcin/config"
chmod 700 "$XDG_RUNTIME_DIR"
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman
export XDG_SESSION_TYPE=wayland
export LANG=C.UTF-8

cat > /tmp/sway.conf <<CONF
xwayland enable
default_border none
CONF

sway -c /tmp/sway.conf >/tmp/sway.log 2>&1 &
SPID=$!
sleep 2

WL_SOCK=$(ls "$XDG_RUNTIME_DIR" | grep "^wayland-" | grep -v lock | head -n1)
if [ -z "$WL_SOCK" ]; then
  echo "ERROR: Sway failed to start" >&2
  cat /tmp/sway.log >&2
  exit 1
fi
export WAYLAND_DISPLAY="$WL_SOCK"
export DISPLAY=:0
export LD_LIBRARY_PATH=/tmp/prefix/lib/gcin
export GCIN_IM_CLIENT_NO_AUTO_EXEC=1

/tmp/prefix/bin/gcin >/tmp/gcin.log 2>&1 &
GPID=$!
sleep 1

/tmp/prefix/bin/gcin-wayland --version | grep -q "^gcin-wayland " || { echo "ERROR: --version failed" >&2; exit 1; }

/tmp/prefix/bin/gcin-wayland >/tmp/gcin-wl.log 2>&1 &
GWPID=$!
sleep 1

foot -e sh -c "stty -echo raw; dd of=/tmp/out.txt bs=1 count=200" >/tmp/foot.log 2>&1 &
FPID=$!
sleep 2

wtype -d 50 "abc"
sleep 0.3
wtype -M ctrl -k space -m ctrl
sleep 0.5
wtype -d 50 "ej/ t/6"
sleep 0.5
wtype -k Return
sleep 0.5
wtype -k Return
sleep 0.5

# Trigger popup hot-reload and vertical layout while gcin-wayland is running
printf "1\n" > "$HOME/.gcin/config/gtab-vertical-select"
printf "Sans\n" > "$HOME/.gcin/config/gcin-font-name"
printf "16\n" > "$HOME/.gcin/config/gcin-font-size-tsin-presel"
printf "1\n" > "$HOME/.gcin/config/gcin-win-color-use"
printf "#202020\n" > "$HOME/.gcin/config/gcin-win-color-bg"
printf "#eeeeee\n" > "$HOME/.gcin/config/gcin-win-color-fg"
sleep 1.1

# Open candidate popup with vertical layout and select candidate 1
wtype -d 50 "ej/ "
sleep 0.3
wtype -k Down
sleep 0.3
wtype -k 1
sleep 0.3
wtype -k Return
sleep 0.3
wtype -k Return
sleep 1

kill -0 "$GWPID" 2>/dev/null || { echo "ERROR: gcin-wayland exited unexpectedly" >&2; cat /tmp/gcin-wl.log >&2; exit 1; }
kill -0 "$GPID" 2>/dev/null || { echo "ERROR: gcin exited unexpectedly" >&2; cat /tmp/gcin.log >&2; exit 1; }

PREFIX="616263e5b7a5e7a88b0d"
ACTUAL=$(od -An -tx1 /tmp/out.txt | tr -d " \n")

kill "$GWPID" "$GPID" "$FPID" "$SPID" 2>/dev/null || true
wait 2>/dev/null || true

if [ -s /tmp/gcin-wl.log ]; then
  echo "ERROR: gcin-wayland logged unexpected output:" >&2
  cat /tmp/gcin-wl.log >&2
  exit 1
fi

case "$ACTUAL" in
  "$PREFIX"*)
    ;;
  *)
    echo "FAIL: expected output starting with hex $PREFIX (abc工程\\r), got $ACTUAL" >&2
    cat /tmp/out.txt >&2 || true
    exit 1
    ;;
esac

if [ "${#ACTUAL}" -le "${#PREFIX}" ]; then
  echo "FAIL: vertical candidate selection produced no extra output (got $ACTUAL)" >&2
  exit 1
fi

echo "OK: gcin-wayland end-to-end test passed (abc工程 + vertical hot-reload selection)"
'

#!/bin/bash
# Builds every optional feature turned off, with both build systems.
set -u
SRC=$(cd "$(dirname "$0")/.." && pwd)
DIR=${GCIN_TEST_DIR:-/tmp/gcin-options}
JOBS=$(nproc 2>/dev/null || echo 4)
FAILED=0

report() {
  if [ "$2" = 0 ]; then
    echo "ok    $1"
  else
    echo "FAIL  $1"
    grep -E 'error:|undefined reference|\*\*\*' "$3" | cut -c1-120 | sort -u | head -8
    FAILED=1
  fi
}

for o in "" -DGCIN_USE_XIM=OFF -DGCIN_USE_TRAY=OFF -DGCIN_USE_GCB=OFF "-DGCIN_USE_TRAY=OFF -DGCIN_USE_GCB=OFF" \
    -DGCIN_USE_I18N=ON -DGCIN_USE_ANTHY=OFF -DGCIN_USE_CHEWING=OFF -DGCIN_USE_INDICATOR=OFF -DGCIN_USE_GTK2_IM=OFF -DGCIN_USE_GTK3_IM=OFF -DGCIN_USE_GTK4_IM=OFF \
    -DGCIN_USE_QT5=OFF -DGCIN_USE_QT6=OFF -DGCIN_HARDENING=OFF -DGCIN_DEBUG=ON; do
  rm -rf "$DIR/c"
  { cmake -S "$SRC" -B "$DIR/c" $o && cmake --build "$DIR/c" -j"$JOBS"; } > "$DIR.log" 2>&1
  report "cmake $o" $? "$DIR.log"
done

for o in "" --use_xim=N --use_tray=N --use_gcb=N "--use_tray=N --use_gcb=N" --use_i18n=Y --use_anthy=N --use_chewing=N --use_qt5=N \
    --use_qt6=N --use_gtk3=N --use_gtk4=N --use_uigtk3=N --use_hardening=N; do
  rm -rf "$DIR/s"
  mkdir -p "$DIR"
  cp -a "$SRC" "$DIR/s"
  { cd "$DIR/s" && ./configure --prefix=/usr $o && make -j"$JOBS"; } > "$DIR.log" 2>&1
  report "configure $o" $? "$DIR.log"
done
# McBopomofo and Guanyinma are only built when asked for, and then must build; these only configure
expect() {
  rm -rf "$DIR/m"
  cmake -S "$SRC" -B "$DIR/m" "${@:3}" > "$DIR.log" 2>&1
  local rc=$?
  if { [ "$1" = fails ] && [ $rc != 0 ]; } || { [ "$1" = works ] && [ $rc = 0 ]; }; then
    if grep -q -- "$2" "$DIR.log"; then
      echo "ok    cmake ${*:3}"
      return
    fi
  fi
  echo "FAIL  cmake ${*:3}: expected it to $1 with '$2'"
  tail -5 "$DIR.log"
  FAILED=1
}
expect fails "needs GCIN_MCBOPOMOFO_SOURCE" -DGCIN_USE_MCBOPOMOFO=ON
expect fails "is not a fcitx5-mcbopomofo source tree" -DGCIN_USE_MCBOPOMOFO=ON -DGCIN_MCBOPOMOFO_SOURCE=/nonexistent
expect works "GCIN_USE_MCBOPOMOFO is OFF" -DGCIN_MCBOPOMOFO_SOURCE=/nonexistent
expect works "mcbopomofo=OFF" 
if [ -f /opt/fcitx5-mcbopomofo/src/KeyHandler.cpp ]; then
  expect works "mcbopomofo=ON" -DGCIN_USE_MCBOPOMOFO=ON -DGCIN_MCBOPOMOFO_SOURCE=/opt/fcitx5-mcbopomofo
fi
expect fails "needs GCIN_GUANYINMA_SOURCE" -DGCIN_USE_GUANYINMA=ON
expect fails "is not a chichi77 KeyKey source tree" -DGCIN_USE_GUANYINMA=ON -DGCIN_GUANYINMA_SOURCE=/nonexistent
expect works "GCIN_USE_GUANYINMA is OFF" -DGCIN_GUANYINMA_SOURCE=/nonexistent
expect works "guanyinma=OFF" 
if [ -f /opt/keykey/Source/Guanyinma/Cargo.toml ]; then
  expect works "guanyinma=ON" -DGCIN_USE_GUANYINMA=ON -DGCIN_GUANYINMA_SOURCE=/opt/keykey "-DGCIN_CARGO_ARGS=--locked;--offline"
fi

exit $FAILED

#!/bin/bash
# Builds Debian packages (.deb) in a clean Docker container.
#   scripts/build-deb.sh [-b debian:12] [-p linux/arm64] [-e] [-o dist/bookworm-arm64]
# Options:
#   -b BASE      Docker base image (default: debian:12)
#   -p PLATFORM  Docker platform (default: native)
#   -e           Also build optional gcin-mcbopomofo and gcin-guanyinma packages
#   -o OUTDIR    Output directory for .deb files (default: dist/<base>-<arch>)
set -eu

BASE=debian:12
PLATFORM=()
EXTRAS=0
OUTDIR=""

while getopts "b:p:eo:" o; do
  case $o in
    b) BASE=$OPTARG ;;
    p) PLATFORM=(--platform "$OPTARG") ;;
    e) EXTRAS=1 ;;
    o) OUTDIR=$OPTARG ;;
    *) exit 2 ;;
  esac
done

SRC=$(cd "$(dirname "$0")/.." && pwd)
if [ -z "$OUTDIR" ]; then
  TAG=$(echo "$BASE" | tr ':/' '-')
  OUTDIR="$SRC/dist/$TAG"
fi
mkdir -p "$OUTDIR"
OUTDIR=$(cd "$OUTDIR" && pwd)

docker run --rm ${PLATFORM[@]+"${PLATFORM[@]}"} \
  -e EXTRAS="$EXTRAS" \
  -v "$SRC:/src:ro" \
  -v "$OUTDIR:/out" \
  "$BASE" sh -c '
set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
PKGS="debhelper dpkg-dev build-essential cmake pkgconf gettext git ca-certificates curl
  libgtk2.0-dev libgtk-3-dev libgtk-4-dev libxtst-dev libx11-dev
  libanthy-dev libchewing3-dev libayatana-appindicator3-dev
  qtbase5-dev qtbase5-private-dev qt6-base-dev qt6-base-private-dev
  libwayland-dev libwayland-bin libxkbcommon-dev libpango1.0-dev"

if [ "$EXTRAS" = "1" ]; then
  PKGS="$PKGS libicu-dev libjson-c-dev libfmt-dev libsqlite3-dev"
fi
apt-get install -y -qq --no-install-recommends $PKGS >/dev/null

if [ "$EXTRAS" = "1" ]; then
  curl --proto "=https" --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal >/dev/null 2>&1
  export PATH="$HOME/.cargo/bin:$PATH"

  git clone -q https://github.com/openvanilla/fcitx5-mcbopomofo.git /opt/fcitx5-mcbopomofo
  git -C /opt/fcitx5-mcbopomofo checkout -q faa4972

  git init -q /opt/keykey
  cd /opt/keykey
  git remote add origin https://github.com/polobread/KeyKey.git
  git sparse-checkout set --no-cone /LICENSE.txt /LICENSING.md /Source/Guanyinma/ /Source/Shared/Cangjie*.h \
    /Source/Distributions/Takao/CookedDatabase/KeyKey.db
  git fetch -q --depth 1 --filter=blob:none origin 0f99c2ff90a64701af6e257bf68107c51fac12fc
  git checkout -q FETCH_HEAD

  export DEB_BUILD_PROFILES="mcbopomofo guanyinma"
  export GCIN_MCBOPOMOFO_SOURCE=/opt/fcitx5-mcbopomofo
  export GCIN_GUANYINMA_SOURCE=/opt/keykey
fi

cp -a /src /tmp/gcin-pkg
rm -rf /tmp/gcin-pkg/dist /tmp/gcin-pkg/.git
cp -a /tmp/gcin-pkg/debian-pkg /tmp/gcin-pkg/debian
cd /tmp/gcin-pkg
dpkg-buildpackage -b -us -uc -j$(nproc) > /tmp/deb.log 2>&1 || { tail -n 100 /tmp/deb.log; exit 1; }
rm -f /out/*.deb
cp /tmp/*.deb /out/
rm -f /out/*-dbgsym_*.deb

echo "=== Checking for duplicate files across all debs ==="
for d in /out/*.deb; do
  dpkg-deb -c "$d" | awk "\$1 ~ /^-/ {print \$6}"
done | sort | uniq -d > /tmp/dups.txt
if [ -s /tmp/dups.txt ]; then
  echo "ERROR: duplicate files found:"
  cat /tmp/dups.txt
  exit 1
fi
(cd /out && sha256sum *.deb > SHA256SUMS)
ls -lh /out/
'

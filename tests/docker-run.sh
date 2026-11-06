#!/bin/bash
# Runs the suite in a container with no network, because the clicking tests can
# reach the button that uploads phrases.
#   tests/docker-run.sh [-b debian:12] [-p linux/amd64] [test names...]
set -eu
BASE=debian:13
PLATFORM=()
while getopts "b:p:" o; do
  case $o in
    b) BASE=$OPTARG ;;
    p) PLATFORM=(--platform "$OPTARG") ;;
    *) exit 2 ;;
  esac
done
shift $((OPTIND - 1))
SRC=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=gcin-test:$(echo "$BASE" | tr ':/' '-')
docker build -q ${PLATFORM[@]+"${PLATFORM[@]}"} --build-arg BASE="$BASE" -t "$IMAGE" -f "$SRC/tests/Dockerfile" "$SRC/tests" > /dev/null
exec docker run --rm --network none ${PLATFORM[@]+"${PLATFORM[@]}"} -e GCIN_TEST_SCALE="${GCIN_TEST_SCALE:-1}" -v "$SRC:/src:ro" "$IMAGE" /src/tests/run.sh "$@"

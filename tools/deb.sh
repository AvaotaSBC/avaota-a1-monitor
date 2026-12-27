#!/bin/sh
set -eu

cd "$(dirname "$0")/.."
arch=${1:-arm64}
mkdir -p dist
work=$(mktemp -d "$PWD/dist/.build.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work/avaota-a1-monitor"
cp -a Makefile README.md docs src tests tools debian "$work/avaota-a1-monitor/"
(cd "$work/avaota-a1-monitor" && dpkg-buildpackage -b -us -uc -a"$arch")
mv "$work"/avaota-a1-monitor_*_"$arch".deb dist/
(cd dist && sha256sum avaota-a1-monitor_*.deb > SHA256SUMS)

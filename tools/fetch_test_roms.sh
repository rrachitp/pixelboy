#!/usr/bin/env bash
# Downloads the public test ROM suites used by the accuracy tests. ROMs are never committed.
set -euo pipefail
dest="${1:-test-roms}"
gbtr_rev="c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15"
mts="mts-20240926-1737-443f6e1"
mts_sha256="5cf50314cd3d42ec8f423b0a71b9ab6dbfad2386d8d88f03687af1b5b5baba71"

mkdir -p "$dest"
cd "$dest"
if [ ! -d gb-test-roms ]; then
  git init -q gb-test-roms
  git -C gb-test-roms fetch -q --depth 1 https://github.com/retrio/gb-test-roms.git "$gbtr_rev"
  git -C gb-test-roms checkout -q FETCH_HEAD
fi
if [ ! -d mooneye ]; then
  curl -fsSL -o mts.zip "https://gekkio.fi/files/mooneye-test-suite/$mts/$mts.zip"
  echo "$mts_sha256  mts.zip" | sha256sum -c -
  unzip -q mts.zip
  mv "$mts" mooneye
  rm mts.zip
fi
echo "Test ROMs ready in $(pwd)"

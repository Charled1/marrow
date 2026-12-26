#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Downloads the Blood version this project is tested with into the given folder and checks its SHA-256.
set -euo pipefail
VERSION=0.0.24
case "$(uname -s)" in
    Linux) FILE=blood-$VERSION-linux-x86_64.tar.gz SUM=e17a873659d8efbc8b772a50fdfda5d4caa34918f03d69b7bbc519028aceda94 ;;
    MINGW* | MSYS*) FILE=blood-$VERSION-windows-x86_64.zip SUM=4ccd1918b849cb54553112a2b00e8241a4e9b2b5f195dd6adef20937a86e1ab2 ;;
    *) echo "no tested Blood build for $(uname -s)" >&2; exit 1 ;;
esac
mkdir -p "$1"; cd "$1"
curl -fsSL --retry 3 -o "$FILE" "https://github.com/anomalyco/blood/releases/download/v$VERSION/$FILE"
echo "$SUM *$FILE" | sha256sum -c -
case "$FILE" in *.zip) unzip -qo "$FILE" ;; *) tar xzf "$FILE" ;; esac
rm "$FILE"
# Some archives hold one top folder; the caller wants `bin` directly inside.
[ -d bin ] || { inner=$(dirname "$(find . -maxdepth 3 -type d -name bin | head -1)"); mv "$inner"/* .; }
bin/blood --version

#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail

deps=${1:?Provide an absolute dependency directory}
qt="$deps/Qt"
mkdir -p "$deps/bin" "$qt"
archives=$(mktemp -d)
trap 'rm -rf "$archives"' EXIT

download() {
    local url=$1 checksum=$2 file=$3
    curl --fail --location --retry 3 "$url" -o "$file"
    printf '%s  %s\n' "$checksum" "$file" | shasum -a 256 --check
}

if [[ ! -x "$deps/bin/ccache" ]]; then
    download https://github.com/ccache/ccache/releases/download/v4.14.4/ccache-4.14.4-darwin.tar.gz \
        de1429cbcd37d761c5b01153aa99f6f7df7b9a6796d0bd6661bea72782954c72 "$archives/ccache.tar.gz"
    tar -xf "$archives/ccache.tar.gz" -C "$archives"
    install -m 755 "$(find "$archives" -type f -name ccache -print -quit)" "$deps/bin/ccache"
fi

if [[ ! -f "$deps/harfbuzz-12.3.0/src/hb-ft.h" ]]; then
    download https://github.com/harfbuzz/harfbuzz/releases/download/12.3.0/harfbuzz-12.3.0.tar.xz \
        8660ebd3c27d9407fc8433b5d172bafba5f0317cb0bb4339f28e5370c93d42b7 "$archives/harfbuzz.tar.xz"
    tar -xf "$archives/harfbuzz.tar.xz" -C "$deps"
fi

if [[ ! -f "$qt/.complete" ]]; then
    python3 -m venv "$archives/venv"
    "$archives/venv/bin/python" -m pip --disable-pip-version-check install 'aqtinstall==3.3.0'
    aqt="$archives/venv/bin/aqt"
    modules=(qt5compat qtimageformats qtlottie qtnetworkauth qtquick3d qtshadertools)
    "$aqt" install-qt mac desktop 6.11.2 clang_64 --outputdir "$qt" --modules "${modules[@]}"
    "$aqt" install-qt mac ios 6.11.2 ios --outputdir "$qt" --modules "${modules[@]}"
    "$aqt" install-src all_os 6.11.2 --outputdir "$qt" --archives \
        qtbase qtdeclarative qtsvg qttools qttranslations "${modules[@]}"
    test -f "$qt/6.11.2/macos/lib/cmake/Qt6/Qt6Config.cmake"
    test -f "$qt/6.11.2/ios/lib/cmake/Qt6/qt.toolchain.cmake"
    test -f "$qt/6.11.2/Src/qtbase/.tag"
    touch "$qt/.complete"
fi

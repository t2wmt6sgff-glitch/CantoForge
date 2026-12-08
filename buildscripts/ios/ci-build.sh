#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail

deps=${1:?Provide an absolute dependency directory}
mode=${2:-ipa}
export QT_IOS_DIR="$deps/Qt/6.11.2/ios"
export QT_HOST_DIR="$deps/Qt/6.11.2/macos"
export MUSE_IOS_EXPECTED_BUNDLE_ID=com.jmx.cantoforge.miditest
export MUSE_IOS_EXPECTED_DISPLAY_NAME='CantoForge MIDI'
export CCACHE_DIR=${CCACHE_DIR:-"$deps/ccache"}
export CCACHE_MAXSIZE=3G
export CCACHE_COMPILERCHECK=content
# PCH uses time macros and compiler state that cannot be compared byte by byte.
export CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime

cd "$(dirname "$0")/../.."
mkdir -p build/ios-ci
xcodebuild -version | tee build/ios-ci/toolchain.log
xcrun --sdk iphoneos --show-sdk-version | tee -a build/ios-ci/toolchain.log
cmake --version | tee -a build/ios-ci/toolchain.log
ninja --version | tee -a build/ios-ci/toolchain.log
"$deps/bin/ccache" --version | tee -a build/ios-ci/toolchain.log

cmake --preset ios-device \
    "-DMUE_HARFBUZZ_SOURCE_DIR=$deps/harfbuzz-12.3.0" \
    "-DMUE_QT_SOURCE_DIR=$deps/Qt/6.11.2/Src" \
    -DMUE_BUILD_IMPEXP_MNX_MODULE=OFF \
    -DMUE_IOS_INCLUDE_RELEASE_NOTICES=ON \
    "-DMUE_IOS_BUNDLE_IDENTIFIER=$MUSE_IOS_EXPECTED_BUNDLE_ID" \
    "-DMUE_IOS_DISPLAY_NAME=$MUSE_IOS_EXPECTED_DISPLAY_NAME" \
    "-DMUE_IOS_BUNDLE_VERSION=${MUSE_IOS_BUNDLE_VERSION:-25}" \
    -DMUE_IOS_MIDI_DIAGNOSTICS=ON \
    "-DCMAKE_C_COMPILER_LAUNCHER=$deps/bin/ccache" \
    "-DCMAKE_CXX_COMPILER_LAUNCHER=$deps/bin/ccache" \
    "-DCMAKE_OBJCXX_COMPILER_LAUNCHER=$deps/bin/ccache" \
    2>&1 | tee build/ios-ci/configure.log

jobs=${MUSE_IOS_BUILD_JOBS:-3}
cmake --build build/ios-device --parallel "$jobs" --target muse_midi \
    2>&1 | tee build/ios-ci/midi.log

if [[ "$mode" == probe ]]; then
    exit 0
fi
cmake --build --preset ios-device --parallel "$jobs" \
    2>&1 | tee build/ios-ci/build.log
buildscripts/ios/package.sh

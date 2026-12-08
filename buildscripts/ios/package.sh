#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
studio_root=$(cd "$(dirname "$0")/../.." && pwd)
build_dir=${1:-"$studio_root/build/ios-device"}
app="$build_dir/src/app/mscore.app"
expected_id=${MUSE_IOS_EXPECTED_BUNDLE_ID:-com.jmx.cantoforge}
expected_name=${MUSE_IOS_EXPECTED_DISPLAY_NAME:-CantoForge}
if [[ ! -f "$app/mscore" ]]; then
    echo "Build MuseScoreStudio first: missing $app/mscore" >&2
    exit 1
fi
bundle_id=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$app/Info.plist")
display_name=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleDisplayName' "$app/Info.plist")
if [[ "$bundle_id" != "$expected_id" || "$display_name" != "$expected_name" ]]; then
    echo 'Rebuild the app with the CantoForge configuration before packaging.' >&2
    exit 1
fi
if [[ $(xcrun lipo -archs "$app/mscore") != arm64 ]] \
    || ! xcrun vtool -show-build "$app/mscore" | awk '$1 == "platform" && $2 == "IOS" { ios = 1 } END { exit !ios }'; then
    echo 'Expected an ARM64 iPhoneOS device executable.' >&2
    exit 1
fi

package_dir="$build_dir/ipa"
mkdir -p "$package_dir"
staging=$(mktemp -d "$package_dir/.staging.XXXXXX")
trap 'rm -rf "$staging"' EXIT
mkdir -p "$staging/Payload"
# Keep an unsigned deliverable for the user's signing/sideloading tool.
# Always start from an empty payload so removed resources cannot survive rebuilds.
ditto --norsrc --noextattr --noacl "$app" "$staging/Payload/mscore.app"
# Apple Silicon binaries can carry a linker-generated ad-hoc signature.
# Remove it from the staged copy before delivering the unsigned IPA.
staged_app="$staging/Payload/mscore.app"
if codesign --display "$staged_app/mscore" >/dev/null 2>&1; then
    codesign --remove-signature "$staged_app/mscore"
fi
rm -rf "$staged_app/_CodeSignature"
rm -f "$staged_app/embedded.mobileprovision"

ipa="$package_dir/CantoForge-iPad-unsigned.ipa"
ditto --norsrc --noextattr --noacl -c -k --keepParent "$staging/Payload" "$staging/unsigned.ipa"
mv -f "$staging/unsigned.ipa" "$ipa"
(cd "$package_dir" && shasum -a 256 "${ipa##*/}" > SHA256SUMS && shasum -a 256 -c SHA256SUMS)
echo "Unsigned IPA: $ipa"

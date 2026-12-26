#!/bin/bash
# Generate NDK stubs from the frozen AOSP interface dumps matching the device (effect v4).
set -euo pipefail
OUT=$(realpath -m "$1"); W=$(mktemp -d)
fetch() { git clone -q --depth 1 --filter=blob:none --sparse -b "$2" "$1" "$3"; git -C "$3" sparse-checkout set "${@:4}"; }
fetch https://github.com/LineageOS/android_hardware_interfaces lineage-24.0 "$W/hi" audio/aidl common/aidl common/fmq/aidl media
U=https://android.googlesource.com/platform/system/hardware/interfaces
REF=""
for r in android-17.0.0_r1 android17-release android16-qpr2-release android16-release; do
  if [ -n "$(git ls-remote $U "refs/heads/$r" "refs/tags/$r")" ]; then REF=$r; break; fi
done
echo "system/hardware/interfaces ref: $REF"
fetch $U "$REF" "$W/shi" media
AIDL="$ANDROID_HOME/build-tools/35.0.0/aidl"
[ -x "$AIDL" ] || { yes | "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" "build-tools;35.0.0" >/dev/null || true; }
PKGS="android.hardware.audio.effect:4 android.hardware.audio.common:5 android.hardware.common:2
 android.hardware.common.fmq:1 android.media.audio.common.types:5 android.media.audio.eraser.types:2"
dir_of() {
  d=$(find "$W" -type d -path "*aidl_api/${1%:*}/${1#*:}" | head -1)
  [ -n "$d" ] || { echo "error: missing interface $1; have:" >&2; find "$W" -path "*aidl_api/android.media*" -maxdepth 7 >&2; exit 1; }
  echo "$d"
}
INC=()
for p in $PKGS; do d=$(dir_of "$p"); INC+=("-I$d"); done
for p in $PKGS; do
  d=$(dir_of "$p")
  (cd "$d" && "$AIDL" --lang=ndk --structured --stability=vintf --min_sdk_version=34 \
    --version="${p#*:}" --hash="$(cat .hash)" "${INC[@]}" -h "$OUT/include" -o "$OUT/src" \
    $(find "$d" -name '*.aidl'))
done

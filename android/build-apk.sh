#!/usr/bin/env bash
# Builds android/build/rottr-debug.apk from the arm64-v8a libraries that
# android/setup-proot.sh produces in android/project/out/build/android-arm64.
#
# The app is SDL3's SDLActivity (org.libsdl.app) plus libmain.so, the recompiled
# game whose SDL_main() the activity calls. No game data is put in the APK.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
native=${ROTTR_NATIVE_BUILD:-$here/project/out/build/android-arm64}
sdk=${ANDROID_SDK_ROOT:-/opt/android-sdk}
bt=$sdk/build-tools/36.0.0
# minSdk 28, targetSdk 36, compiled against the highest installed platform.
min_sdk=28
target_sdk=36
platform=$(ls -d "$sdk"/platforms/android-* 2>/dev/null | sort -V | tail -n 1)
jar=$platform/android.jar
compile_sdk=$(basename "$platform" | sed 's/^android-//; s/\..*$//')
out=$here/build
apk=$out/rottr-debug.apk
# The SDK's aapt2/zipalign are x86_64 binaries; on an arm64 host use the
# distro builds (Ubuntu's android-sdk-build-tools). d8/apksigner are Java
# wrappers and run anywhere.
aapt2=${AAPT2:-$(command -v aapt2 || echo "$bt/aapt2")}
zipalign=${ZIPALIGN:-$(command -v zipalign || echo "$bt/zipalign")}

for tool in "$aapt2" "$bt/d8" "$zipalign" "$bt/apksigner" "$jar"; do
  if [ ! -e "$tool" ]; then
    echo "missing $tool (set ANDROID_SDK_ROOT)" >&2
    exit 1
  fi
done
# The distro aapt2 (2.19) cannot read the compact resource table of API 35+
# android.jar, so manifest and resource linking use the newest platform it can
# parse. javac and d8 still compile against the target platform above.
link_jar=$jar
for candidate in $(ls -d "$sdk"/platforms/android-* 2>/dev/null | sort -Vr); do
  if "$aapt2" dump resources "$candidate/android.jar" > /dev/null 2>&1; then
    link_jar=$candidate/android.jar
    break
  fi
done
if [ "$link_jar" != "$jar" ]; then
  echo "note: aapt2 cannot read $jar, linking against $link_jar" >&2
fi
if [ ! -f "$native/libmain.so" ]; then
  echo "missing $native/libmain.so; run android/setup-proot.sh first" >&2
  exit 1
fi

# Stable signing, never a silent debug key: the same keystore from repository
# secrets signs every run and versionCode always increases, so a new APK
# updates in place and keeps the private imported game, saves and settings.
# The keystore and its passwords are never in git and never printed.
for var in ROTTR_XBOX_KEYSTORE_BASE64 ROTTR_XBOX_KEYSTORE_PASSWORD ROTTR_XBOX_KEY_PASSWORD; do
  if [ -z "${!var:-}" ]; then
    echo "missing $var: stable signing secrets are required, refusing to debug-sign" >&2
    exit 1
  fi
done
version_code=${ROTTR_VERSION_CODE:-}
case "$version_code" in
  ''|*[!0-9]*) echo "ROTTR_VERSION_CODE must be a number (CI sets it from the run)" >&2; exit 1 ;;
esac
version_name=${ROTTR_VERSION_NAME:-0.3}
echo "stable signing: versionCode=$version_code versionName=$version_name"

rm -rf "$out"
mkdir -p "$out/classes" "$out/dex" "$out/apk/lib/arm64-v8a"

# 1. Manifest and resources (background image, launcher icon) -> base APK.
"$aapt2" compile --dir "$here/src/main/res" -o "$out/res.zip"
"$aapt2" link -o "$out/base.apk" -I "$link_jar" \
  --manifest "$here/src/main/AndroidManifest.xml" \
  --min-sdk-version "$min_sdk" --target-sdk-version "$target_sdk" \
  --compile-sdk-version-code "$compile_sdk" \
  --version-code "$version_code" --version-name "$version_name" \
  "$out/res.zip"

# 2. Java (SDL3's activity) -> classes -> dex.
find "$here/src/main/java" -name '*.java' > "$out/sources.txt"
javac -nowarn -encoding UTF-8 -source 17 -target 17 -classpath "$jar" \
  -d "$out/classes" @"$out/sources.txt" 2> "$out/javac.log" || { cat "$out/javac.log" >&2; exit 1; }
find "$out/classes" -name '*.class' > "$out/classes.txt"
"$bt/d8" --lib "$jar" --min-api "$min_sdk" --output "$out/dex" @"$out/classes.txt"

# 3. Manifest/resources, native libraries and dex into the APK.
(cd "$out/apk" && unzip -q -o "$out/base.apk")
cp "$native"/lib*.so "$out/apk/lib/arm64-v8a/"
cp "$out/dex/classes.dex" "$out/apk/"
# Android 11+ rejects APKs whose resources.arsc is compressed (-124).
# Store the resource table first, then compress the remaining APK entries.
(
  cd "$out/apk"
  zip -q -X -0 "$out/unsigned.apk" resources.arsc
  zip -q -X -r "$out/unsigned.apk" . -x resources.arsc
)

# 4. Align and sign with the stable key from repository secrets.
ks=$(mktemp)
trap 'rm -f "$ks"' EXIT
printf '%s' "$ROTTR_XBOX_KEYSTORE_BASE64" | base64 -d > "$ks"
test -s "$ks" || { echo "stable keystore secret did not decode" >&2; exit 1; }
"$zipalign" -f 4 "$out/unsigned.apk" "$out/aligned.apk"
"$zipalign" -c -v 4 "$out/aligned.apk"
if ! unzip -lv "$out/aligned.apk" | awk '
  $NF == "resources.arsc" {
    found = 1
    if ($2 != "Stored") bad = 1
  }
  END { exit !(found && !bad) }
'; then
  echo "resources.arsc must be present and stored uncompressed" >&2
  exit 1
fi
"$bt/apksigner" sign --ks "$ks" --ks-key-alias rottr-xbox \
  --ks-pass env:ROTTR_XBOX_KEYSTORE_PASSWORD --key-pass env:ROTTR_XBOX_KEY_PASSWORD \
  --out "$apk" "$out/aligned.apk"
"$bt/apksigner" verify --print-certs "$apk" > "$out/signature.txt"

echo "$apk"
ls -l "$apk"
echo "native libraries:"
ls -l "$out/apk/lib/arm64-v8a/" | tail -n +2

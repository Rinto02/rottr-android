#!/usr/bin/env bash
# Builds android/build/rottr-debug.apk from the arm64-v8a libraries that
# android/setup-proot.sh produces in ~/rottr-rex/out/build/android-arm64.
#
# The app is SDL3's SDLActivity (org.libsdl.app) plus libmain.so, the recompiled
# game whose SDL_main() the activity calls. No game data is put in the APK.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
native=${ROTTR_NATIVE_BUILD:-$HOME/rottr-rex/out/build/android-arm64}
sdk=${ANDROID_SDK_ROOT:-/opt/android-sdk}
bt=$sdk/build-tools/34.0.0
jar=$sdk/platforms/android-34/android.jar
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
if [ ! -f "$native/libmain.so" ]; then
  echo "missing $native/libmain.so; run android/setup-proot.sh first" >&2
  exit 1
fi

rm -rf "$out"
mkdir -p "$out/classes" "$out/dex" "$out/apk/lib/arm64-v8a"

# 1. Manifest and resources (none) -> base APK.
"$aapt2" link -o "$out/base.apk" -I "$jar" \
  --manifest "$here/src/main/AndroidManifest.xml" \
  --min-sdk-version 28 --target-sdk-version 34 \
  --version-code 1 --version-name 0.1

# 2. Java (SDL3's activity) -> classes -> dex.
find "$here/src/main/java" -name '*.java' > "$out/sources.txt"
javac -nowarn -encoding UTF-8 -source 17 -target 17 -classpath "$jar" \
  -d "$out/classes" @"$out/sources.txt" 2> "$out/javac.log"
find "$out/classes" -name '*.class' > "$out/classes.txt"
"$bt/d8" --lib "$jar" --min-api 28 --output "$out/dex" @"$out/classes.txt"

# 3. Manifest/resources, native libraries and dex into the APK.
(cd "$out/apk" && unzip -q -o "$out/base.apk")
cp "$native"/lib*.so "$out/apk/lib/arm64-v8a/"
cp "$out/dex/classes.dex" "$out/apk/"
(cd "$out/apk" && zip -q -X -r "$out/unsigned.apk" .)

# 4. Align and sign with the standard Android debug key.
ks=$HOME/.android/debug.keystore
if [ ! -f "$ks" ]; then
  mkdir -p "$(dirname "$ks")"
  keytool -genkeypair -keystore "$ks" -storepass android -keypass android \
    -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
    -keyalg RSA -keysize 2048 -validity 10000 > /dev/null
fi
"$zipalign" -f 4 "$out/unsigned.apk" "$out/aligned.apk"
"$bt/apksigner" sign --ks "$ks" --ks-key-alias androiddebugkey \
  --ks-pass pass:android --key-pass pass:android \
  --out "$apk" "$out/aligned.apk"
"$bt/apksigner" verify --print-certs "$apk" > "$out/signature.txt"

echo "$apk"
ls -l "$apk"
echo "native libraries:"
ls -l "$out/apk/lib/arm64-v8a/" | tail -n +2

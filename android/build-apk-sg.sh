#!/usr/bin/env bash
# Builds android/build-sg/rottr-sg-debug.apk (ShiftGlue, applicationId
# com.rottr.android.sg, version 0.4-sg) so it installs beside the ReXGlue APK.
# Native libraries come from the project-sg CMake build; SDL's Java sources
# come from the pinned ShiftGlue SDK's SDL3 tree (SDL_JAVA_DIR) so the glue
# matches the native SDL, ROTTR engine packaging. No game data in the APK.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
native=${ROTTR_SG_NATIVE_BUILD:-$here/project-sg/out/build/android-arm64}
sdk=${ANDROID_SDK_ROOT:-/opt/android-sdk}
ndk=${NDK_ROOT:-/opt/android-ndk-r29}
bt=$sdk/build-tools/36.0.0
min_sdk=33
target_sdk=36
platform=$(ls -d "$sdk"/platforms/android-* 2>/dev/null | sort -V | tail -n 1)
jar=$platform/android.jar
compile_sdk=$(basename "$platform" | sed 's/^android-//; s/\..*$//')
out=$here/build-sg
apk=$out/rottr-sg-debug.apk
aapt2=${AAPT2:-$(command -v aapt2 || echo "$bt/aapt2")}
zipalign=${ZIPALIGN:-$(command -v zipalign || echo "$bt/zipalign")}

for tool in "$aapt2" "$bt/d8" "$zipalign" "$bt/apksigner" "$jar"; do
  if [ ! -e "$tool" ]; then
    echo "missing $tool (set ANDROID_SDK_ROOT)" >&2
    exit 1
  fi
done
link_jar=$jar
for candidate in $(ls -d "$sdk"/platforms/android-* 2>/dev/null | sort -Vr); do
  if "$aapt2" dump resources "$candidate/android.jar" > /dev/null 2>&1; then
    link_jar=$candidate/android.jar
    break
  fi
done

# Native libraries: host, runtime, GPU plugin, adrenotools hooks (required
# by the SDK's custom-driver loader), and the shared libc++.
libs=(libmain.so librexruntime.so librexgpu-fh1.so
      libhook_impl.so libmain_hook.so libfile_redirect_hook.so libgsl_alloc_hook.so)
libcxx=$ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so
if [ ! -f "$libcxx" ]; then
  echo "missing $libcxx (set NDK_ROOT)" >&2
  exit 1
fi

rm -rf "$out"
mkdir -p "$out/classes" "$out/dex" "$out/apk/lib/arm64-v8a"

for lib in "${libs[@]}"; do
  found=$(find "$native" -name "$lib" -type f | head -n 1)
  if [ -z "$found" ]; then
    echo "missing $lib under $native; build android/project-sg first" >&2
    find "$native" -name 'lib*.so' | sort >&2 || true
    exit 1
  fi
  cp "$found" "$out/apk/lib/arm64-v8a/$lib"
done
cp "$libcxx" "$out/apk/lib/arm64-v8a/libc++_shared.so"

# Manifest: separate applicationId/version/label; Java package stays
# com.rottr.android, so the one relative activity name is made absolute.
sed -e 's/package="com.rottr.android"/package="com.rottr.android.sg"/' \
    -e 's/android:name=".ControlsEditorActivity"/android:name="com.rottr.android.ControlsEditorActivity"/' \
    -e 's/ROTTR Recompiled/ROTTR SG/g' \
    "$here/src/main/AndroidManifest.xml" > "$out/AndroidManifest.xml"
grep -q 'package="com.rottr.android.sg"' "$out/AndroidManifest.xml"

"$aapt2" compile --dir "$here/src/main/res" -o "$out/res.zip"
assets_arg=""
[ -d "$here/src/main/assets" ] && assets_arg="-A $here/src/main/assets"
"$aapt2" link -o "$out/base.apk" -I "$link_jar" \
  --manifest "$out/AndroidManifest.xml" \
  --min-sdk-version "$min_sdk" --target-sdk-version "$target_sdk" \
  --compile-sdk-version-code "$compile_sdk" \
  --version-code 5 --version-name 0.4.1-sg \
  $assets_arg \
  "$out/res.zip"

# Java: ROTTR launcher/activity + SDL3 glue from the SDK tree when provided.
find "$here/src/main/java/com" -name '*.java' > "$out/sources.txt"
if [ -n "${SDL_JAVA_DIR:-}" ] && [ -d "$SDL_JAVA_DIR" ]; then
  find "$SDL_JAVA_DIR" -name '*.java' >> "$out/sources.txt"
  echo "SDL Java sources: $SDL_JAVA_DIR"
else
  find "$here/src/main/java/org" -name '*.java' >> "$out/sources.txt"
  echo "SDL Java sources: bundled (SDL_JAVA_DIR not set)"
fi
javac -nowarn -encoding UTF-8 -source 17 -target 17 -classpath "$jar" \
  -d "$out/classes" @"$out/sources.txt" 2> "$out/javac.log" || {
    cat "$out/javac.log" >&2
    exit 1
  }
find "$out/classes" -name '*.class' > "$out/classes.txt"
"$bt/d8" --lib "$jar" --min-api "$min_sdk" --output "$out/dex" @"$out/classes.txt"

(cd "$out/apk" && unzip -q -o "$out/base.apk")
cp "$out/dex/classes.dex" "$out/apk/"
(
  cd "$out/apk"
  zip -q -X -0 "$out/unsigned.apk" resources.arsc
  zip -q -X -r "$out/unsigned.apk" . -x resources.arsc
)

ks=$HOME/.android/debug.keystore
if [ ! -f "$ks" ]; then
  mkdir -p "$(dirname "$ks")"
  keytool -genkeypair -keystore "$ks" -storepass android -keypass android \
    -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
    -keyalg RSA -keysize 2048 -validity 10000 > /dev/null
fi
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
"$bt/apksigner" sign --ks "$ks" --ks-key-alias androiddebugkey \
  --ks-pass pass:android --key-pass pass:android \
  --out "$apk" "$out/aligned.apk"
"$bt/apksigner" verify --print-certs "$apk" > "$out/signature.txt"

echo "$apk"
ls -l "$apk"
echo "native libraries:"
ls -l "$out/apk/lib/arm64-v8a/" | tail -n +2

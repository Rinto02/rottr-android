#!/data/data/com.termux/files/usr/bin/bash
# build_host.sh - configure + build + test the host suite on Termux.
# The sdcardfs repo can't hold executables, so the clang wrapper lives in $HOME
# and the build dir is under $HOME too. Sources stay in the repo.
set -e
# REPO can be overridden; default to the known checkout.
REPO="${REPO:-/storage/emulated/0/Download/rottr-android}"
P=/data/data/com.termux/files/usr
BUILD="$HOME/rottr-build/host"

cp "$REPO/tools/termux-clang.sh" "$HOME/clang"
cp "$REPO/tools/termux-clang.sh" "$HOME/clang++"
chmod +x "$HOME/clang" "$HOME/clang++"

cmake -S "$REPO" -B "$BUILD" -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_COMPILER="$HOME/clang" -DCMAKE_CXX_COMPILER="$HOME/clang++"
cmake --build "$BUILD" --parallel 2
ctest --test-dir "$BUILD" --output-on-failure
echo "OK: $BUILD"
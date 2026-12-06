#!/data/data/com.termux/files/usr/bin/bash
# Termux clang wrapper: the clang symlink resolves its install prefix to /bin,
# which breaks resource-dir / sysroot detection. Pin them explicitly.
# Dispatches to clang or clang++ based on how it was invoked (argv[0]).
P=/data/data/com.termux/files/usr
name=$(basename "$0")
case "$name" in
  *++|*cpp*) real="$P/bin/clang++-21" ; extra=(-isystem "$P/include/c++/v1") ;;
  *)         real="$P/bin/clang-21" ; extra=() ;;
esac
exec "$real" \
  --sysroot="$P" \
  -resource-dir="$P/lib/clang/21" \
  -isystem "$P/include/aarch64-linux-android" \
  "${extra[@]}" \
  "$@"
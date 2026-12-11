#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
if [[ -d /opt/homebrew/opt/openssl@3/lib/pkgconfig ]]; then
  export PKG_CONFIG_PATH="/opt/homebrew/opt/openssl@3/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
fi
command -v pkg-config >/dev/null || { echo '需要 pkg-config 和 OpenSSL 3 开发文件'; exit 1; }
pkg-config --atleast-version=3.0 openssl
BUILD="$HERE/../build/lesson-03-practice"
mkdir -p "$BUILD"
CHOICE="${1:-all}"
case "$CHOICE" in
  all) FILES=(01_store_utxo 02_find_utxo 03_spend_and_convert 04_gates_and_practice) ;;
  01|1) FILES=(01_store_utxo) ;;
  02|2) FILES=(02_find_utxo) ;;
  03|3) FILES=(03_spend_and_convert) ;;
  04|4) FILES=(04_gates_and_practice) ;;
  *) echo '用法：bash run.sh [all|01|02|03|04]'; exit 2 ;;
esac
for NAME in "${FILES[@]}"; do
  echo "------------------------------------------------------------"
  echo "编译运行：$NAME.cpp"
  echo "------------------------------------------------------------"
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 ${EXTRA_CXXFLAGS:-} \
    $(pkg-config --cflags openssl) "$HERE/$NAME.cpp" -o "$BUILD/$NAME" \
    $(pkg-config --libs openssl)
  "$BUILD/$NAME"
  echo ""
done

#!/usr/bin/env bash
# ./build.sh            前端 + Release → build/win-release/Fathom.exe
# ./build.sh web        只构建前端并生成内嵌资源（build/generated）
# ./build.sh exe        只编译 C++（使用已生成的前端资源）
# ./build.sh debug      前端 + Debug（带符号）
# ./build.sh test       编译并运行核心逻辑单测
# ./build.sh dev        启动 Fathom.exe（固定端口 7878、令牌 dev）+ Vite 开发服务器
# ./build.sh linux      前端 + Linux 原生 Release → build/linux-release/fathom
# ./build.sh linux-test Linux 原生编译并运行核心单测
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$HOME/.local/opt/node:$HOME/.local/bin:$PATH"
LLVM_MINGW="${LLVM_MINGW:-$(ls -d "$HOME"/.local/opt/llvm-mingw* 2>/dev/null | head -1)}"

configure() {  # $1 = release|debug
  local type=$([ "$1" = debug ] && echo Debug || echo Release)
  if [ ! -f "build/win-$1/CMakeCache.txt" ]; then
    cmake -S . -B "build/win-$1" -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/llvm-mingw.cmake \
      -DLLVM_MINGW="$LLVM_MINGW" -DCMAKE_BUILD_TYPE="$type" >/dev/null
  fi
}

web() {
  (cd web && { [ -d node_modules ] || npm ci; } && npm run build && node scripts/embed.mjs)
}

exe() {  # $1 = release|debug
  configure "$1"
  cmake --build "build/win-$1" --target Fathom
  ls -l "build/win-$1/Fathom.exe"
  echo "DLL 依赖："
  "$LLVM_MINGW/bin/llvm-readobj" --coff-imports "build/win-$1/Fathom.exe" | awk '/Name: .*\.dll/{print "  " $2}' | sort -u
}

linux() {
  [ -f build/linux-release/CMakeCache.txt ] || cmake -S . -B build/linux-release -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build/linux-release --target "$1"
}

mode="${1:-release}"
case "$mode" in
  web) web ;;
  exe) exe release ;;
  release|debug) web; exe "$mode" ;;
  test)
    configure release
    cmake --build build/win-release --target test_core
    build/win-release/test_core.exe
    ;;
  dev)
    exe debug
    build/win-debug/Fathom.exe --port 7878 --token dev --no-browser --idle-exit 0 &
    (cd web && npm run dev)
    ;;
  linux) web; linux fathom; ls -l build/linux-release/fathom ;;
  linux-test) linux test_core; build/linux-release/test_core ;;
  *) echo "usage: $0 [release|web|exe|debug|test|dev|linux|linux-test]"; exit 2 ;;
esac

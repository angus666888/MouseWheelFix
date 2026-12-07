#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SDK_DIR="${MACKERNELSDK:-$ROOT_DIR/MacKernelSDK}"

if [[ ! -d "$SDK_DIR/Headers" ]]; then
    echo "========================================================================"
    echo "Error: MacKernelSDK not found at: $SDK_DIR"
    echo "请在编译前补上 MacKernelSDK (BSD-3-Clause)："
    echo ""
    echo "  git clone https://github.com/acidanthera/MacKernelSDK.git \"$SDK_DIR\""
    echo ""
    echo "或通过环境变量指定已有路径："
    echo "  MACKERNELSDK=/path/to/MacKernelSDK ./scripts/build_kext.sh"
    echo "========================================================================"
    exit 1
fi

echo "==> Running host C++17 verification tests..."
make -C "$ROOT_DIR" test

echo "==> Building MouseWheelFix.kext (Release, x86_64)..."
xcodebuild \
    -project "$ROOT_DIR/MouseWheelFix.xcodeproj" \
    -scheme MouseWheelFix \
    -configuration Release \
    -arch x86_64 \
    MACKERNELSDK="$SDK_DIR" \
    -derivedDataPath "$ROOT_DIR/build/DerivedData" \
    CODE_SIGNING_ALLOWED=NO \
    build

mkdir -p "$ROOT_DIR/build/Release"
rm -rf "$ROOT_DIR/build/Release/MouseWheelFix.kext"
cp -R "$ROOT_DIR/build/DerivedData/Build/Products/Release/MouseWheelFix.kext" "$ROOT_DIR/build/Release/"
echo "==> Done! Output: $ROOT_DIR/build/Release/MouseWheelFix.kext"

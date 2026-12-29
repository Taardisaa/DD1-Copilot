#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
xcrun clang -mmacosx-version-min=14.0 -fobjc-arc -framework Cocoa -framework ScreenCaptureKit -framework CoreGraphics platform/macos/window.m -o build/dd1-window

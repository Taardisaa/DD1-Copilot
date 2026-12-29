#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/decoder
cp -R platform/macos/decoder/. build/decoder/
cd build/decoder
archive=ddsavelib-0.1.1.crate
if [ ! -f "$archive" ]; then
  curl -fsSL --retry 2 "https://static.crates.io/crates/ddsavelib/$archive" -o "$archive.tmp"
  mv "$archive.tmp" "$archive"
fi
echo "73e5a6ecb770900139c494d5b647b7d56e81411d0ffaa66d779ead3218676608  $archive" | LC_ALL=C shasum -a 256 -c -
mkdir -p lib
tar -xzf "$archive" --strip-components 1 -C lib
# These two features have been stabilized since 0.1.1 was published.
sed -i '' '/^#!\[feature(try_reserve)\]/d; /^#!\[feature(or_patterns)\]/d' lib/src/lib.rs
cargo build --locked --release
cp target/release/ddread ../ddread

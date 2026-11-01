#!/bin/sh
set -eu
python3 scripts/fetch_sqlite.py
# Run from the VerseShelf project directory. Zig 0.14.1, native macOS arm64.
ZIG=${ZIG:-zig}
mkdir -p work/inkview-610/include build work/zig-cache work/zig-global-cache
export ZIG_LOCAL_CACHE_DIR="$PWD/work/zig-cache"
export ZIG_GLOBAL_CACHE_DIR="$PWD/work/zig-global-cache"
for f in inkview.h hwconfig.h; do
    curl -L --fail "https://raw.githubusercontent.com/koreader/pocketbook-inkview/master/610/$f" -o "work/inkview-610/include/$f"
done
curl -L --fail https://raw.githubusercontent.com/koreader/pocketbook-inkview/master/610/libinkview.so -o work/inkview-610/libinkview.so
printf '%s\n' \
'b17f76e43af8133e7536f72aec4c7a94284c517f4361842ef2f3c5d8a8801555  work/inkview-610/include/inkview.h' \
'8714d7d2c94c0474ad5502bc19baff2da9201a7e902a6daa645b0e7e8124594c  work/inkview-610/include/hwconfig.h' \
'10ce7cc4c9ac9ae50b00f695cda1c5543bbb6b0a07381e145ebbafd6171c0d04  work/inkview-610/libinkview.so' | shasum -a 256 -c -
mac_sdk=$(xcrun --show-sdk-path)
# The InkView header includes zlib.h but this app uses no zlib types or functions.
cp "$mac_sdk/usr/include/zlib.h" "$mac_sdk/usr/include/zconf.h" work/inkview-610/include/
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -Iwork/inkview-610/include -Isrc -c src/main.c -o build/main-arm.o
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -Ivendor -Isrc -c src/library.c -o build/library-arm.o
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -Isrc -c src/koreader.c -o build/koreader-arm.o
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -c vendor/sqlite3.c -o build/sqlite-arm.o
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -Wall -Wextra -Werror -Isrc -c src/metadata.c -o build/metadata-arm.o
# Pass the DSO directly: Zig 0.14.1 panics for this named -L/-l lookup.
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 build/main-arm.o build/library-arm.o build/koreader-arm.o build/metadata-arm.o build/sqlite-arm.o work/inkview-610/libinkview.so -lm -Wl,--allow-shlib-undefined -o build/VerseShelf-unstripped.app
"$ZIG" objcopy --strip-all build/VerseShelf-unstripped.app build/VerseShelf.app
file build/VerseShelf.app
shasum -a 256 build/VerseShelf.app

# Separate session is required: InkView tasks are identified by process group.
"$ZIG" cc -target arm-linux-gnueabi.2.19 -mcpu=cortex_a8 -Os -Wall -Wextra -Werror integration/koreader-session.c -o build/koreader-session
file build/koreader-session
shasum -a 256 build/koreader-session

#!/bin/sh
set -eu
sdk=${SDK:-/sdk/SDK-B288}
if [ ! -d "$sdk" ]; then echo "SDK directory missing: $sdk" >&2; exit 1; fi
# SDK revisions place the compiler in different directories. Use the supplied softfp toolchain.
cc=$(find "$sdk" -name 'arm-obreey-linux-gnueabi-gcc' | head -n 1)
if [ -z "$cc" ]; then echo "B288 softfp compiler not found" >&2; exit 1; fi
root="$sdk/usr/arm-obreey-linux-gnueabi/sysroot"
if [ ! -f "$root/usr/local/include/inkview.h" ]; then echo "6.5 SDK layout expected" >&2; exit 1; fi
# Official SDK relocation step; run inside the disposable/writable SDK checkout.
if [ -f "$sdk/bin/update_path.sh" ]; then (cd "$sdk" && bash bin/update_path.sh); fi
make arm SDK="$sdk" CC_ARM="$cc"
readelf_tool=$(dirname "$cc")/arm-obreey-linux-gnueabi-readelf
"$readelf_tool" -h -l -A build/VerseShelf.app > build/elf-report.txt
"$readelf_tool" -d -V build/VerseShelf.app >> build/elf-report.txt
cat build/elf-report.txt

SDK ?= /sdk/SDK-B288
CC_ARM = $(SDK)/usr/bin/arm-obreey-linux-gnueabi-gcc
SYSROOT = $(SDK)/usr/arm-obreey-linux-gnueabi/sysroot
CPPFLAGS_ARM = -I$(SYSROOT)/usr/local/include -Ivendor -Isrc
CFLAGS_ARM = -std=gnu99 -Os -Wall -Wextra -marm -march=armv7-a -mfloat-abi=softfp -mfpu=neon
SQLFLAGS = -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION
.PHONY: arm test clean deps
arm: build/VerseShelf.app
build:
	mkdir -p build
build/VerseShelf.app: src/main.c src/personal.h src/shelf_layout.h src/library.c src/library.h src/koreader.c src/koreader.h src/metadata.c src/metadata.h vendor/sqlite3.c | build
	$(CC_ARM) --sysroot=$(SYSROOT) $(CPPFLAGS_ARM) $(CFLAGS_ARM) $(SQLFLAGS) src/main.c src/library.c src/koreader.c src/metadata.c vendor/sqlite3.c -L$(SYSROOT)/usr/local/lib -Wl,-rpath-link,$(SYSROOT)/usr/lib -Wl,-rpath-link,$(SYSROOT)/lib -linkview -lm -o $@
	file $@
build/sqlite3-host.o: vendor/sqlite3.c vendor/sqlite3.h | build
	$(CC) -O1 $(SQLFLAGS) -c vendor/sqlite3.c -o $@
test: build/sqlite3-host.o | build
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Isrc tests/shelf_layout_test.c -o build/shelf_layout_test
	./build/shelf_layout_test
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Isrc -Ivendor tests/personal_test.c build/sqlite3-host.o -lm -o build/personal_test
	./build/personal_test
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Isrc -Ivendor src/library.c tests/model_test.c build/sqlite3-host.o -lm -o build/model_test
	./build/model_test
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Isrc -Ivendor src/library.c src/koreader.c tests/koreader_test.c build/sqlite3-host.o -lm -o build/koreader_test
	./build/koreader_test
clean:
	$(RM) -r build

LUA ?= lua
.PHONY: bridge-test
bridge-test:
	$(LUA) tests/koreader_bridge_test.lua koreader/verseshelf.koplugin/main.lua

# Download-once, pinned source dependency. Targets work with macOS make 3.81.
deps: vendor/sqlite3.c vendor/sqlite3.h
vendor/sqlite3.c: scripts/fetch_sqlite.py
	python3 scripts/fetch_sqlite.py
vendor/sqlite3.h: vendor/sqlite3.c
	test -f $@

.PHONY: sleep-test
sleep-test:
	$(LUA) tests/sleep_test.lua koreader/verseshelf.koplugin/verseshelf_sleep.lua

.PHONY: metadata-test
metadata-test: build/sqlite3-host.o | build
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Isrc -Ivendor src/library.c src/metadata.c tests/metadata_test.c build/sqlite3-host.o -lm -o build/metadata_test
	./build/metadata_test
	python3 tests/metadata_test.py
	$(LUA) tests/metadata_bridge_test.lua koreader/verseshelf.koplugin/verseshelf_metadata.lua

.PHONY: panels-test
panels-test:
	$(LUA) tests/panels_test.lua koreader/verseshelf.koplugin/verseshelf_panels.lua

.PHONY: linkback-test
linkback-test:
	$(LUA) tests/linkback_test.lua koreader/verseshelf.koplugin/verseshelf_linkback.lua

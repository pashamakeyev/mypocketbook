#!/bin/sh
# VerseShelf boot bridge v2: preserve stock bookshelf, start KOReader once per boot.
verse_stock=/ebrmain/bin/bookshelf.app
verse_root=/mnt/ext1/system/verseshelf
verse_reader=/mnt/ext1/applications/koreader.app
verse_session=/mnt/ext1/system/verseshelf/koreader-session
# Do not recurse through the user override; always execute the firmware's own path.
[ -x "$verse_stock" ] || exit 127
if [ ! -e "$verse_root/disable-autostart" ] && [ -x "$verse_reader" ] && [ -x "$verse_session" ] && mkdir /tmp/verseshelf-autostart.once 2>/dev/null; then
    (
        sleep 8
        [ -e "$verse_root/disable-autostart" ] && exit 0
        [ -x "$verse_reader" ] || exit 0
        {
            echo "VerseShelf boot v2: starting KOReader in an isolated session"
            "$verse_session"
            verse_result=$?
            echo "VerseShelf boot: KOReader exited ($verse_result)"
        } >>"$verse_root/autostart.log" 2>&1
    ) </dev/null >/dev/null 2>&1 &
fi
exec "$verse_stock" "$@"

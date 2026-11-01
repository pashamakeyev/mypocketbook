#!/bin/sh
# VerseShelf boot bridge recovery utility. Only disables our own marked wrapper.
verse_root=/mnt/ext1/system/verseshelf
verse_hook=/mnt/ext1/system/bin/bookshelf.app
: >"$verse_root/disable-autostart"
if [ -f "$verse_hook" ] && grep -q '^# VerseShelf boot bridge v[0-9]:' "$verse_hook"; then
    mv "$verse_hook" "$verse_root/bookshelf.app.disabled"
fi
exit 0

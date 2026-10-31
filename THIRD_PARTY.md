# Third-party dependencies

- SQLite 3.45.1 amalgamation: public domain, https://sqlite.org/copyright.html. Downloaded from the official SQLite archive by scripts/fetch_sqlite.py; archive SHA-256 is pinned in that script. Generated source is not committed.
- PocketBook InkView SDK: headers and link library are not redistributed. The build downloads the KOReader-hosted 6.10 SDK files and verifies their hashes. SDK files retain their own license terms.
- KOReader: required on the reader; not bundled or patched. The companion plugin uses its installed modules. See https://github.com/koreader/koreader.
- Firmware schema field names were checked against PocketBook database and nikljuel/better-stats queries. No Better Stats application code is included.

Own application and bridge code: MIT (LICENSE).

# Third-party dependencies

- SQLite 3.45.1 amalgamation: public domain, https://sqlite.org/copyright.html. Downloaded from the official SQLite archive by scripts/fetch_sqlite.py; archive SHA-256 is pinned in that script. Generated source is not committed.
- PocketBook InkView SDK: headers and link library are not redistributed. The build downloads the KOReader-hosted 6.10 SDK files and verifies their hashes. SDK files retain their own license terms.
- KOReader: required on the reader; not bundled or patched. The companion plugin uses its installed modules. See https://github.com/koreader/koreader.
- Firmware schema field names were checked against PocketBook database and nikljuel/better-stats queries. No Better Stats application code is included.

Own application and bridge code: MIT (LICENSE).

## Optional components for VerseShelf 0.6.0

The application license does not cover these separate works.

- [yaknigi 0.9.11](https://github.com/ioannde/kindle-yaknigi-client/releases/tag/v0.9.11) is a separate unofficial KOReader plugin (GPLv3). Download it from the author. It is not bundled in either VerseShelf archive.
- Russian dictionary by [Russian Wiktionary contributors](https://ru.wiktionary.org/), converted by [Vuizur](https://github.com/Vuizur/ruwiktionary-htmldump-parser). The optional dictionary pack retains the unmodified [StarDict files](https://raw.githubusercontent.com/Vuizur/ruwiktionary-htmldump-parser/master/Russian-Russian-dict.tar.gz) from the 2022 distribution under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). See each Wiktionary page history for contributors.
- [English–Russian FreeDict + WikDict](https://download.wikdict.com/dictionaries/stardict/wikdict-en-ru.zip), 2026-11-26, published by Karl Bartel, [WikDict](https://www.wikdict.com/) and [FreeDict](https://freedict.org/). Based on [Wiktionary contributors](https://www.wiktionary.org/) via [DBnary](https://kaiko.getalp.org/about-dbnary/). The modified dictionary is distributed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). VerseShelf changes the display name and adds a synonym index for inflected English words. Entries and the original index are unchanged.
- Additional English word forms from [LemmInflect 0.2.4](https://pypi.org/project/lemminflect/0.2.4/), MIT. The archive includes the MIT notice in wikdict-en-ru/LemmInflect-LICENSE.txt. The [wheel](https://files.pythonhosted.org/packages/20/17/964b84ed61601bc9b3e8fdf76d0d3ff81af850e5ab3f2cf6d520f754c555/lemminflect-0.2.4-py3-none-any.whl) is used only for the lookup table.

To rebuild the optional pack, pass the three linked downloads to `python3 scripts/package_dictionaries.py Russian-Russian-dict.tar.gz wikdict-en-ru.zip lemminflect-0.2.4-py3-none-any.whl`. The script verifies the original input hashes. Newer upstream editions may differ.

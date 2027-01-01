"""Build the optional offline StarDict pack from three verified downloads.

Usage: python3 scripts/package_dictionaries.py ru.tar.gz en.zip lemminflect.whl
The wheel is a data source only. No downloaded code is executed.
"""
import csv
import gzip
import hashlib
import re
import struct
import sys
import tarfile
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "VerseShelf-dictionaries.zip"
PREFIX = "applications/koreader/data/dict/"
DIGESTS = (
    "1a20fc20966863217620d49ca79ec57fd16e9394e5293f71ab25cd6933278ce5",
    "ebebdec333cff276d5b779fdd688d9f0e019610a0c143af0d618ceecdc2cd2d6",
    "d307475e294b235331aa22067f7de4fd3af2764ccc2db6abd81d5e5b0f39f31a",
)


def synonyms(index, table):
    keys = {}
    offset = count = 0
    while offset < len(index):
        end = index.index(0, offset)
        keys[index[offset:end].decode()] = count
        count += 1
        offset = end + 9  # NUL followed by 32-bit offset and size
    if offset != len(index) or count != 64622:
        raise ValueError("Unexpected WikDict index")
    pairs = set()
    for form, _, words in csv.reader(gzip.decompress(table).decode().splitlines()):
        if re.fullmatch("[a-z]+", form):
            for word in words.split("/"):
                if word != form and word in keys:
                    pairs.add((form, keys[word]))
    return b"".join(form.encode() + b"\0" + struct.pack(">I", n)
                    for form, n in sorted(pairs)), len(pairs)


def build(ru, en, wheel):
    for path, expected in zip((ru, en, wheel), DIGESTS):
        if hashlib.sha256(Path(path).read_bytes()).hexdigest() != expected:
            raise ValueError(f"Unexpected input checksum: {path}")
    files = {}
    with tarfile.open(ru, "r:gz") as archive:
        for ext in ("ifo", "idx", "dict.dz", "syn"):
            name = "Russian-Russian-dict/Russian-Russian dictionary." + ext
            files[name] = archive.extractfile(name).read()
    base = "wikdict-en-ru/stardict."
    with ZipFile(en) as archive, ZipFile(wheel) as lem:
        for ext in ("idx", "dict"):
            files[base + ext] = archive.read(base + ext)
        files[base + "syn"], count = synonyms(
            files[base + "idx"], lem.read("lemminflect/resources/lemma_lu.csv.gz"))
        info = archive.read(base + "ifo").decode().splitlines()
        info[2] = "bookname=Англо-русский WikDict (en-ru)"
        info.insert(5, f"synwordcount={count}")
        info[-1] += "<br>Additional inflection index from LemmInflect 0.2.4 (MIT)."
        files[base + "ifo"] = ("\n".join(info) + "\n").encode()
        files["wikdict-en-ru/LemmInflect-LICENSE.txt"] = lem.read(
            "lemminflect-0.2.4.dist-info/licenses/LICENSE")
    files["VerseShelf-sources.txt"] = (ROOT / "THIRD_PARTY.md").read_bytes()
    OUT.parent.mkdir(exist_ok=True)
    with ZipFile(OUT, "w") as archive:
        for name, data in files.items():
            entry = ZipInfo(PREFIX + name)
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, data, ZIP_DEFLATED, compresslevel=6)
    with ZipFile(OUT) as archive:
        if archive.testzip() is not None:
            raise ValueError("Corrupt dictionary archive")
    print(OUT.name, count, "English inflection mappings")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    build(*sys.argv[1:])

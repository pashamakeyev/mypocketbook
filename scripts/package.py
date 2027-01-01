"""Build a reproducible installation archive from an explicit allowlist."""
from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
from shutil import copyfile
import os

root = Path(__file__).resolve().parents[1]
dist = root / 'dist'
dist.mkdir(exist_ok=True)
version = (root / 'VERSION').read_text().strip()
plugin = 'verseshelf.koplugin'
modules = ['_meta', 'main', 'verseshelf_linkback', 'verseshelf_metadata',
           'verseshelf_panels', 'verseshelf_sleep']
app = (root / 'build/VerseShelf.app').read_bytes()
if app[:5] != b'\x7fELF\x01' or app[18:20] != b'\x28\x00' or version.encode() not in app:
    raise SystemExit('Build VerseShelf for ARM with the current VERSION first')
payload = {'applications/VerseShelf.app': app,
           'HOME-INSTALL.txt': (f'VerseShelf {version}\n'
               'Сохраните прежние файлы. Распакуйте в корень накопителя PocketBook.\n'
               'Безопасно извлеките книгу и перезапустите KOReader.\n'
               'Для короткого Home установите «Нет» в настройках PocketBook.\n').encode()}
for module in modules:
    name = module + '.lua'
    payload[f'applications/koreader/plugins/{plugin}/{name}'] = (root/'koreader'/plugin/name).read_bytes()
tmp = root/'build/VerseShelf-install.zip'
with ZipFile(tmp,'w') as z:
    for name,data in payload.items():
        entry = ZipInfo(name, (2026,1,1,0,0,0))
        entry.external_attr = (0o100755 if name.endswith('.app') else 0o100644) << 16
        z.writestr(entry,data,compress_type=ZIP_DEFLATED,compresslevel=9)
with ZipFile(tmp) as z:
    assert z.testzip() is None and {n:z.read(n) for n in z.namelist()} == payload
os.replace(tmp,dist/tmp.name)
copyfile(root/'build/VerseShelf.app',dist/'VerseShelf.app')
names = ['KOReader-autostart.zip','VerseShelf-install.zip','VerseShelf.app','koreader-session']
(dist/'SHA256SUMS').write_text(''.join(f'{sha256((dist/n).read_bytes()).hexdigest()}  {n}\n' for n in names))
print(f'VerseShelf {version} packaged and verified')

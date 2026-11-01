from pathlib import Path
import tempfile,subprocess,os,time
source=(Path(__file__).resolve().parents[1]/'integration/bookshelf.app').read_text()
with tempfile.TemporaryDirectory(prefix='verseshelf-boot-test-') as d:
 root=Path(d);stock=root/'ebrmain/bin/bookshelf.app';reader=root/'mnt/ext1/applications/koreader.app';state=root/'mnt/ext1/system/verseshelf'
 for p in [stock.parent,reader.parent,state,root/'tmp']:p.mkdir(parents=True,exist_ok=True)
 stock.write_text('#!/bin/sh\nprintf "%s\\n" "$@" >>"'+str(root/'stock.calls')+'"\n');stock.chmod(0o755)
 reader.write_text('#!/bin/sh\necho ko >>"'+str(root/'reader.calls')+'"\nexit 7\n');reader.chmod(0o755)
 session=state/'koreader-session';session.write_text(reader.read_text());session.chmod(0o755)
 proxy=root/'proxy.sh';proxy.write_text(source.replace('/ebrmain/',str(root)+'/ebrmain/').replace('/mnt/ext1/',str(root)+'/mnt/ext1/').replace('/tmp/verseshelf-',str(root)+'/tmp/verseshelf-').replace('sleep 8','sleep 0.1').replace('exec "$verse_stock"','exec sh "$verse_stock"').replace('            "$verse_session"','            sh "$verse_session"'))
 subprocess.run(['sh',str(proxy),'argument with spaces','second'],check=True)
 subprocess.run(['sh',str(proxy),'repeat'],check=True)
 time.sleep(0.4)
 assert (root/'stock.calls').read_text().splitlines()==['argument with spaces','second','repeat']
 assert (root/'reader.calls').read_text().splitlines()==['ko']
 assert '(7)' in (state/'autostart.log').read_text()
 (state/'disable-autostart').touch()
 subprocess.run(['sh',str(proxy),'disabled'],check=True);time.sleep(0.2)
 assert (root/'reader.calls').read_text().splitlines()==['ko']
 assert (root/'stock.calls').read_text().splitlines()[-1]=='disabled'
print('Boot bridge tests passed: stock launcher preserved, args intact, once per boot, disable flag, KOReader failure isolated')

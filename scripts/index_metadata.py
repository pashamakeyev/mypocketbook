#!/usr/bin/env python3
"""Read EPUB/FB2 metadata over USB. Writes only VerseShelf's private snapshot."""
from pathlib import Path
import argparse, math, os, posixpath, sqlite3, zipfile
import xml.etree.ElementTree as ET
LIMIT=2*1024*1024

def name(e): return e.tag.rsplit('}',1)[-1]
def clean(s): return ' '.join((s or '').split())
def number(s):
    try:
        n=float(s)
        return n if math.isfinite(n) and n>=0 else -1
    except (TypeError,ValueError): return -1

def xml(data):
    if len(data)>LIMIT or b'<!DOCTYPE' in data.upper() or b'<!ENTITY' in data.upper():raise ValueError('Unsupported XML declaration or size')
    return ET.fromstring(data)

def read_epub(path):
    with zipfile.ZipFile(path) as z:
        if len(z.infolist())>20000:raise ValueError('Too many ZIP entries')
        def load(n):
            info=z.getinfo(n)
            if info.file_size>LIMIT or info.compress_size>LIMIT:raise ValueError('Metadata too large')
            with z.open(info) as f:return xml(f.read(LIMIT+1))
        container=load('META-INF/container.xml')
        roots=[e.attrib.get('full-path','') for e in container.iter() if name(e)=='rootfile']
        if not roots:raise ValueError('No rootfile')
        opf=roots[0]
        if opf.startswith('/') or '..' in opf.split('/'):raise ValueError('Invalid package path')
        package=load(opf);meta=next((e for e in package if name(e)=='metadata'),None)
        if meta is None:return [],'',-1
        authors=[clean(''.join(e.itertext())) for e in meta if name(e)=='creator']
        legacy={};collections=[];refines={}
        for e in meta:
            if name(e)!='meta':continue
            if e.get('name'):legacy[e.get('name')]=e.get('content','')
            prop=e.get('property','');text=clean(''.join(e.itertext()))
            if prop=='belongs-to-collection':collections.append((e.get('id',''),text))
            if e.get('refines','').startswith('#'):refines.setdefault(e.get('refines')[1:],{})[prop]=text
        if clean(legacy.get('calibre:series')):return authors,clean(legacy['calibre:series']),number(legacy.get('calibre:series_index'))
        for key,title in collections:
            props=refines.get(key,{})
            if props.get('collection-type')=='series':return authors,title,number(props.get('group-position'))
        return authors,'',-1

def read_fb2(path):
    # Only the header is needed; don't load base64 images or body into memory.
    with open(path,'rb') as f:data=f.read(LIMIT)
    if b'<!DOCTYPE' in data.upper() or b'<!ENTITY' in data.upper():raise ValueError('Unsupported XML declaration')
    import io
    for event,e in ET.iterparse(io.BytesIO(data),events=('end',)):
        if name(e)!='title-info':continue
        authors=[]
        for a in e:
            if name(a)=='author':
                fields={name(x):clean(''.join(x.itertext())) for x in a}
                author=' '.join(fields.get(k,'') for k in ['first-name','middle-name','last-name']).strip()
                authors.append(clean(author) or fields.get('nickname',''))
        seq=next((x for x in e if name(x)=='sequence' and clean(x.get('name'))),None)
        return authors,clean(seq.get('name')) if seq is not None else '',number(seq.get('number')) if seq is not None else -1
    return [],'',-1

def read_metadata(path):
    authors,series,index=read_epub(path) if str(path).lower().endswith('.epub') else read_fb2(path)
    return '\n'.join(dict.fromkeys(a for a in authors if a)),series,index

def bounded(s,n):return s.encode('utf-8')[:n].decode('utf-8','ignore')
def row(path,local):
    authors,series,index=read_metadata(local);st=local.stat()
    return '\t'.join([path.encode().hex(),str(int(st.st_mtime)),str(st.st_size),bounded(authors,1023).encode().hex(),bounded(series,511).encode().hex(),format(index,'.12g')])+'\n'

def index_volume(volume):
    # Folder scan includes never-opened and not-yet-indexed books; never writes book files.
    found=[];count=0;series_count=0;errors=0
    for folder in ['Books','Downloads','Dropbox PocketBook']:
        root=volume/folder
        if not root.exists():continue
        for parent,dirs,files in os.walk(root,followlinks=False):
            dirs[:]=[d for d in dirs if not d.startswith('.')]
            for file in files:
                local=Path(parent)/file
                if file.startswith('.') or local.suffix.lower() not in ['.epub','.fb2'] or local.is_symlink():continue
                if count>=1000:break
                try:
                    text=row('/mnt/ext1/'+local.relative_to(volume).as_posix(),local)
                    found.append(text);count+=1
                    if text.split('\t')[4]:series_count+=1
                except (OSError,ValueError,ET.ParseError,zipfile.BadZipFile,KeyError,RuntimeError):errors+=1
    return 'VSM1\n'+''.join(found),count,series_count,errors

def main():
    parser=argparse.ArgumentParser();parser.add_argument('volume',type=Path);parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
    text,count,series_count,errors=index_volume(args.volume)
    args.output.parent.mkdir(parents=True,exist_ok=True);tmp=args.output.with_name(args.output.name+'.tmp');tmp.write_text(text,encoding='utf-8');tmp.replace(args.output)
    print(f'Indexed {count} books; series present in {series_count}; unreadable/unsupported: {errors}')
if __name__=='__main__':main()

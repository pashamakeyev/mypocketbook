import importlib.util, tempfile, unittest, zipfile
from pathlib import Path
spec=importlib.util.spec_from_file_location('indexer',Path(__file__).resolve().parents[1]/'scripts/index_metadata.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
class MetadataTest(unittest.TestCase):
    def epub(self,root,metadata,opf='OPS/package.opf'):
        p=root/'book.epub'
        with zipfile.ZipFile(p,'w',zipfile.ZIP_DEFLATED) as z:
            z.writestr('META-INF/container.xml',f'<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="{opf}"/></rootfiles></container>')
            z.writestr(opf,'<package xmlns="http://www.idpf.org/2007/opf" xmlns:dc="http://purl.org/dc/elements/1.1/"><metadata>'+metadata+'</metadata></package>')
        return p
    def test_calibre_entities_and_coauthors(self):
        with tempfile.TemporaryDirectory() as d:
            p=self.epub(Path(d),'<dc:creator>Анна &amp; Иван</dc:creator><dc:creator>Другой автор</dc:creator><meta content="Цикл &amp; мир" name="calibre:series"/><meta name="calibre:series_index" content="1.5"/>')
            self.assertEqual(m.read_metadata(p),('Анна & Иван\nДругой автор','Цикл & мир',1.5))
    def test_epub3_refines_and_ignore_nonseries(self):
        with tempfile.TemporaryDirectory() as d:
            p=self.epub(Path(d),'<meta property="belongs-to-collection" id="a">Anthology</meta><meta refines="#a" property="collection-type">set</meta><meta property="belongs-to-collection" id="b">Настоящая серия</meta><meta refines="#b" property="collection-type">series</meta><meta property="group-position" refines="#b">10</meta>')
            self.assertEqual(m.read_metadata(p)[1:],('Настоящая серия',10))
    def test_missing_series_is_not_guessed(self):
        with tempfile.TemporaryDirectory() as d:
            p=self.epub(Path(d),'<dc:title>Хроники 2</dc:title><dc:creator>Автор</dc:creator>')
            self.assertEqual(m.read_metadata(p),('Автор','',-1))
    def test_fb2_encoding_sequence_not_publishinfo(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'book.fb2'
            p.write_bytes(('<?xml version="1.0" encoding="windows-1251"?><FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0"><description><title-info><author><first-name>Иван</first-name><last-name>Автор</last-name></author><sequence number="2" name="Цикл"/></title-info><publish-info><sequence name="Издательская серия"/></publish-info></description><body><section><p>Text</p></section></body></FictionBook>').encode('cp1251'))
            self.assertEqual(m.read_metadata(p),('Иван Автор','Цикл',2))
    def test_metadata_only_fb2_large_body(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'book.fb2';p.write_bytes(b'<FictionBook><description><title-info><sequence name="S" number="0"/></title-info></description><body>'+b'x'*(m.LIMIT+10))
            self.assertEqual(m.read_metadata(p)[1:],('S',0))
    def test_decl_and_paths_rejected(self):
        with self.assertRaises(ValueError):m.xml(b'<!DOCTYPE a [<!ENTITY x "x">]><a>&x;</a>')
        with tempfile.TemporaryDirectory() as d:
            p=self.epub(Path(d),'', '../evil.opf')
            with self.assertRaises(ValueError):m.read_metadata(p)
    def test_unknown_bad_number(self):
        for n in ('nan','inf','-2','n/a',None):self.assertEqual(m.number(n),-1)
if __name__=='__main__':unittest.main()

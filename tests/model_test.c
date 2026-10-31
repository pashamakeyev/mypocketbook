#include "library.h"
#include <sqlite3.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static Library l;
int main(void) {
    assert(supported_path("/mnt/ext1/Books/A book.EPUB"));
    assert(supported_path("/mnt/ext2/Books/книга.fb2"));
    assert(!supported_path("/mnt/ext1/Books/../system/x.epub"));
    assert(!supported_path("/tmp/a.epub"));
    assert(!supported_path("/mnt/ext1/Books/a.fb2.zip"));
    Book b={0};assert(progress(&b)==-1);b.pages=200;b.page=71;assert(progress(&b)==35);
    b.page=201;assert(progress(&b)==-1);b.pages=2147483647;b.page=2147483647;assert(progress(&b)==100);
    char name[]="/tmp/verseshelf-test-XXXXXX";int fd=mkstemp(name);assert(fd>=0);close(fd);
    sqlite3 *db=NULL;assert(sqlite3_open(name,&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"PRAGMA journal_mode=WAL; CREATE TABLE unrelated(x); INSERT INTO unrelated VALUES(7);",0,0,0)==SQLITE_OK);
    assert(load_library(&l,name)==-1 && l.count==0 && !l.from_db && l.error[0]);
    assert(sqlite3_exec(db,"CREATE TABLE books_impl(id,title,author); CREATE TABLE files(book_id,folder_id,filename,storageid); CREATE TABLE folders(id,name); CREATE TABLE books_settings(bookid,cpage,npage,completed,opentime);",0,0,0)==SQLITE_OK);
    assert(load_library(&l,name)==0 && l.from_db && l.count==0);
    sqlite3_stmt *s;assert(sqlite3_prepare_v2(db,"SELECT x FROM unrelated",-1,&s,0)==SQLITE_OK);
    assert(sqlite3_step(s)==SQLITE_ROW && sqlite3_column_int(s,0)==7);sqlite3_finalize(s);
    sqlite3_close(db);unlink(name);
    assert(load_library(&l,name)==-1 && access(name,F_OK)!=0); /* no create on missing DB */
    puts("model tests passed (paths, progress, schema fallback, live WAL, missing DB)");return 0;
}

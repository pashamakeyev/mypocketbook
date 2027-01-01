#include "personal.h"
#include <assert.h>
int main(void){
    Book b={.page=1,.ko_known=1,.ko_basis=12};
    Note n={0};
    assert(reading_state(&b,&n,1)==NEW_BOOK);
    b.page=-1;assert(reading_state(&b,&n,1)==NEW_BOOK);
    b.page=2;assert(reading_state(&b,&n,1)==READING);
    b.completed=1;assert(reading_state(&b,&n,1)==FINISHED);
    n.status=PLAN;n.queued=27;assert(reading_state(&b,&n,1)==PLAN);
    strcpy(n.title,"Мы");strcpy(n.author,"Е. Замятин");strcpy(n.collection,"Читаю летом");
    sqlite3 *db=store_open(":memory:");assert(db);
    const char *key="/mnt/ext1/Books/O'Brien.epub";
    assert(store_note(db,key,&n,1));
    Note read={0};assert(store_note(db,key,&read,0));
    assert(!strcmp(read.title,n.title)&&!strcmp(read.author,n.author));
    assert(!strcmp(read.collection,n.collection)&&read.queued==27&&read.status==PLAN);
    read.status=PAUSED;assert(store_note(db,key,&read,1));
    assert(store_note(db,key,&n,0)&&n.status==PAUSED);
    assert(pref(db,"goal",180)==180&&pref(db,"goal",-1)==180);
    assert(pref(db,"view",-1)==0);sqlite3_close(db);
    puts("Shelf state and personal storage tests passed");
}

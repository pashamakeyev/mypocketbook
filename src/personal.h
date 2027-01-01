#ifndef PERSONAL_H
#define PERSONAL_H
#include "library.h"
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
enum { ALL, FINISHED, NEW_BOOK, READING, PLAN, PAUSED, UNKNOWN };
typedef struct {
    char title[512], author[256], collection[120];
    int status;
    long long queued;
} Note;
static int reading_state(const Book *b,const Note *n,int ready){
    if(n->status==FINISHED)return FINISHED;
    if(n->status==PLAN||n->status==PAUSED)return n->status;
    if(b->completed)return FINISHED;
    if(b->page>1 || (b->page<1 && b->ko_known && b->ko_basis>=100))return READING;
    if(!ready || (b->opened && !b->ko_known && b->page<1))return UNKNOWN;
    return NEW_BOOK;
}
static sqlite3 *store_open(const char *filename){
    sqlite3 *db=NULL;
    if(sqlite3_open(filename,&db)!=SQLITE_OK ||
       sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS notes(path TEXT PRIMARY KEY,title TEXT,author TEXT,collection TEXT,status INTEGER,queued INTEGER);"
          "CREATE TABLE IF NOT EXISTS prefs(name TEXT PRIMARY KEY,val INTEGER)",NULL,NULL,NULL)!=SQLITE_OK){
        sqlite3_close(db);return NULL;
    }
    return db;
}
static int store_note(sqlite3 *db,const char *path,Note *n,int write){
    sqlite3_stmt *s=NULL;
    const char *q=write?"INSERT OR REPLACE INTO notes VALUES(?,?,?,?,?,?)":
       "SELECT title,author,collection,status,queued FROM notes WHERE path=?";
    if(!db||sqlite3_prepare_v2(db,q,-1,&s,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_text(s,1,path,-1,SQLITE_STATIC);
    if(write){
        sqlite3_bind_text(s,2,n->title,-1,SQLITE_STATIC);
        sqlite3_bind_text(s,3,n->author,-1,SQLITE_STATIC);
        sqlite3_bind_text(s,4,n->collection,-1,SQLITE_STATIC);
        sqlite3_bind_int(s,5,n->status);sqlite3_bind_int64(s,6,n->queued);
    }
    int rc=sqlite3_step(s);
    if(!write && rc==SQLITE_ROW){
        char *dest[]={n->title,n->author,n->collection};
        size_t cap[]={sizeof n->title,sizeof n->author,sizeof n->collection};
        for(int i=0;i<3;i++){
            const unsigned char *v=sqlite3_column_text(s,i);
            if(v && strlen((const char*)v)<cap[i])strcpy(dest[i],(const char*)v);
        }
        n->status=sqlite3_column_int(s,3);n->queued=sqlite3_column_int64(s,4);
    }
    sqlite3_finalize(s);return rc==SQLITE_DONE||(!write && rc==SQLITE_ROW);
}
static int pref(sqlite3 *db,const char *name,int value){
    sqlite3_stmt *s=NULL;
    const char *sql=value<0?"SELECT val FROM prefs WHERE name=?":"INSERT OR REPLACE INTO prefs VALUES(?,?)";
    if(!db||sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_text(s,1,name,-1,SQLITE_STATIC);
    if(value>=0)sqlite3_bind_int(s,2,value);
    int rc=sqlite3_step(s);
    int result=rc==SQLITE_ROW?sqlite3_column_int(s,0):rc==SQLITE_DONE&&value>=0?value:0;
    sqlite3_finalize(s);return result;
}
#endif

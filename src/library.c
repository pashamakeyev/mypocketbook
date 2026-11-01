#include "library.h"
#include "sqlite3.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
int supported_path(const char *p) {
    if (!p || (strncmp(p,"/mnt/ext1/",10) && strncmp(p,"/mnt/ext2/",10))) return 0;
    if (strstr(p,"/../") || strstr(p,"/./") || strlen(p)>=4096) return 0;
    const char *e=strrchr(p,'.');
    return e && (!strcasecmp(e,".fb2") || !strcasecmp(e,".epub"));
}
int progress(const Book *b) {
    if(b->ko_known)return b->ko_basis/100;
    if (b->pages<=0 || b->page<0 || b->page>b->pages) return -1;
    return (int)(100LL*b->page/b->pages);
}
static void col(sqlite3_stmt *s,int i,char *dest,size_t n) {
    const char *v=(const char*)sqlite3_column_text(s,i);
    snprintf(dest,n,"%s",v?v:"");
}
int load_library(Library *l,const char *path) {
    sqlite3 *db=NULL; sqlite3_stmt *s=NULL; int rc;
    memset(l,0,sizeof(*l));
    if (sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) goto fail;
    sqlite3_busy_timeout(db,300);
    /* Undocumented firmware schema: prepare fails closed if it changes.
       One existing file per book is selected below, without title matching. */
    const char *q="SELECT fo.name||'/'||f.filename,b.title,b.author,"
      "s.cpage,s.npage,s.completed,s.opentime,b.id FROM books_impl b "
      "JOIN files f ON f.book_id=b.id JOIN folders fo ON fo.id=f.folder_id "
      "LEFT JOIN books_settings s ON s.bookid=b.id "
      "ORDER BY COALESCE(s.opentime,0) DESC,b.id,f.storageid,f.filename";
    if (sqlite3_prepare_v2(db,q,-1,&s,NULL)!=SQLITE_OK) goto fail;
    while ((rc=sqlite3_step(s))==SQLITE_ROW) {
        Book b={0}; col(s,0,b.path,sizeof(b.path));
        if (sqlite3_column_bytes(s,0)>=(int)sizeof(b.path) || !supported_path(b.path)) continue;
        struct stat st; if (stat(b.path,&st) || !S_ISREG(st.st_mode)) continue;
        b.id=sqlite3_column_int64(s,7);b.modified=st.st_mtime;b.bytes=st.st_size;
        int duplicate=0;
        for(int i=0;i<l->count;i++) if(l->books[i].id==b.id || !strcmp(l->books[i].path,b.path)) duplicate=1;
        if(duplicate) continue;
        if(l->count==MAX_BOOKS) { l->truncated=1; break; }
        col(s,1,b.title,sizeof(b.title)); col(s,2,b.author,sizeof(b.author));
        if(!b.title[0]) snprintf(b.title,sizeof(b.title),"%s",strrchr(b.path,'/')+1);
        b.page=sqlite3_column_type(s,3)==SQLITE_NULL?-1:sqlite3_column_int(s,3);
        b.pages=sqlite3_column_int(s,4); b.completed=sqlite3_column_int(s,5)==1;
        b.opened=sqlite3_column_int64(s,6); l->books[l->count++]=b;
    }
    if(rc!=SQLITE_DONE && !l->truncated) goto fail;
    sqlite3_finalize(s);s=NULL;
    /* Optional firmware metadata: exact library insertion timestamp, never read/mtime. */
    if(sqlite3_prepare_v2(db,"SELECT id,ts_added FROM books_impl",-1,&s,NULL)==SQLITE_OK){
        while(sqlite3_step(s)==SQLITE_ROW){
            long long id=sqlite3_column_int64(s,0),added=sqlite3_column_int64(s,1);
            for(int i=0;i<l->count;i++)if(l->books[i].id==id)l->books[i].added=added>0?added:0;
        }
    }
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"SELECT id,series,numinseries FROM books_impl",-1,&s,NULL)==SQLITE_OK){
        while(sqlite3_step(s)==SQLITE_ROW)for(int i=0;i<l->count;i++)if(l->books[i].id==sqlite3_column_int64(s,0)){
            col(s,1,l->books[i].series,sizeof(l->books[i].series));
            if(sqlite3_column_type(s,2)!=SQLITE_NULL && sqlite3_column_double(s,2)>0){l->books[i].series_index=sqlite3_column_double(s,2);l->books[i].series_number_known=1;}
        }
    }
    sqlite3_finalize(s); sqlite3_close(db); l->from_db=1; return 0;
fail:
    snprintf(l->error,sizeof(l->error),"%s",db?sqlite3_errmsg(db):"No database");
    sqlite3_finalize(s); sqlite3_close(db); l->count=0; return -1;
}
static void scan(Library *l,const char *root,int depth,int *visited) {
    if(depth>12 || l->count==MAX_BOOKS || *visited>20000) {l->truncated=1;return;}
    DIR *d=opendir(root); if(!d)return; struct dirent *e;
    while((e=readdir(d))) {
        if(e->d_name[0]=='.')continue;
        if(++*visited>20000 || l->count==MAX_BOOKS) {l->truncated=1;break;}
        char path[4096]; if(snprintf(path,sizeof(path),"%s/%s",root,e->d_name)>=(int)sizeof(path))continue;
        struct stat st; if(lstat(path,&st))continue;
        if(S_ISDIR(st.st_mode))scan(l,path,depth+1,visited);
        else if(S_ISREG(st.st_mode) && supported_path(path)) {
            Book *b=&l->books[l->count++]; memset(b,0,sizeof(*b));
            snprintf(b->path,sizeof(b->path),"%s",path);
            snprintf(b->title,sizeof(b->title),"%s",e->d_name); b->page=-1;b->modified=st.st_mtime;b->bytes=st.st_size;
        }
    } closedir(d);
}
void scan_books(Library *l,const char *root) {int visited=0;scan(l,root,0,&visited);}

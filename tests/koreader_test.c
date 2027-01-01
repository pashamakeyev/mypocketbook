#include "koreader.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static Library lib;
static void writefile(const char *p,const char *s){FILE*f=fopen(p,"wb");assert(f);assert(fputs(s,f)>=0);assert(!fclose(f));}
static void init(void){memset(&lib,0,sizeof(lib));lib.count=2;strcpy(lib.books[0].path,"/mnt/ext1/Books/a.epub");strcpy(lib.books[1].path,"/mnt/ext1/Books/b.epub");lib.books[0].page=99;lib.books[0].pages=100;lib.books[0].completed=1;}
int main(void){
    setenv("TZ","UTC0",1);tzset();
    char p[]="/tmp/ko-progress-XXXXXX",s[]="/tmp/ko-statistics-XXXXXX";int a=mkstemp(p),b=mkstemp(s);assert(a>=0&&b>=0);close(a);close(b);
    KoState k;time_t now=1762214400; /* 2025-11-04 UTC */
    writefile(p,"VSP1\t100\n2f6d6e742f657874312f426f6f6b732f622e65707562\t90\t4275\t34\t80\t0\n");
    writefile(s,"VSS1\t100\n2025-11-04\t180\n2025-11-03\t120\n2025-11-02\t10\n2025-10-30\t60\n");
    init();ko_load(&lib,&k,p,s,now);assert(k.stats_ready&&k.progress_ready&&k.today_seconds==180&&k.total_seconds==370&&k.streak==3&&k.read_days==4);
    assert(strstr(lib.books[0].path,"b.epub")&&progress(&lib.books[0])==42);assert(progress(&lib.books[1])==-1&&!lib.books[1].completed); /* no stock progress leak */
    writefile(s,"VSS2\t100\n2025-11-04\t180\t8\n2025-11-02\t120\t4\n2024-11-03\t70\t1\n");
    init();ko_load(&lib,&k,p,s,now);assert(k.stats_ready&&k.has_pages&&k.today_pages==8&&k.year_days==2&&k.daily[2]==120&&k.daily[1]==0);
    writefile(s,"VSS2\t100\n2025-11-04\t180\t-2\n");init();ko_load(&lib,&k,p,s,now);assert(!k.stats_ready);
    writefile(s,"VSS1\t100\n2025-11-03\t120\n2025-11-02\t10\n");init();ko_load(&lib,&k,p,s,now);assert(k.streak==2&&k.today_seconds==0);
    writefile(s,"VSS1\t100\n2025-11-02\t120\n");init();ko_load(&lib,&k,p,s,now);assert(k.streak==0);
    writefile(s,"VSS1\t100\n2025-02-30\t100\n");init();ko_load(&lib,&k,p,s,now);assert(!k.stats_ready);
    writefile(s,"VSS1\t100\n2025-11-02\t100\n2025-11-03\t100\n");init();ko_load(&lib,&k,p,s,now);assert(!k.stats_ready); /* must be descending */
    writefile(p,"VSP1\t100\n2f6d6e742f657874312f426f6f6b732f622e65707562\t90\t20000\t34\t80\t0\n");init();ko_load(&lib,&k,p,s,now);assert(!k.progress_ready&&progress(&lib.books[0])==-1);
    writefile(p,"VSP1\t100\n2f6d6e742f657874312f426f6f6b732f622e65707562\t90\t4275\t34\t80\t0");init();ko_load(&lib,&k,p,s,now);assert(!k.progress_ready);
    writefile(p,"VSP1\t100\n");writefile(s,"VSS1\t100\n");init();ko_load(&lib,&k,p,s,now);assert(k.stats_ready&&k.progress_ready&&k.total_seconds==0&&k.streak==0);
    init();lib.books[0].opened=999999; /* history ordering must not override the active document */
    writefile(p,"2f6d6e742f657874312f426f6f6b732f622e65707562\n");
    assert(ko_select_current(&lib,p) && strstr(lib.books[0].path,"b.epub"));
    assert(strstr(lib.books[1].path,"a.epub") && lib.count==2);
    writefile(p,"zz\n");assert(!ko_select_current(&lib,p) && strstr(lib.books[0].path,"b.epub"));
    writefile(p,"2f6d6e742f657874312f426f6f6b732f612e65707562\nextra\n");assert(!ko_select_current(&lib,p));
    char dir[]="/tmp/ko-ipc-XXXXXX";assert(mkdtemp(dir));char pidfile[256],proc[256],cmdline[256],request[256];
    snprintf(pidfile,sizeof(pidfile),"%s/pid",dir);snprintf(proc,sizeof(proc),"%s/123",dir);assert(!mkdir(proc,0700));
    snprintf(cmdline,sizeof(cmdline),"%s/123/cmdline",dir);snprintf(request,sizeof(request),"%s/request",dir);
    writefile(pidfile,"123\n");writefile(cmdline,"/bin/sh /tmp/koreader.app");int task=0;
    assert(ko_running_request("/mnt/ext1/Books/a ' кириллица.epub",pidfile,dir,request,&task)==1&&task==123);
    FILE *rf=fopen(request,"rb");assert(rf);char actual[200];assert(fgets(actual,sizeof(actual),rf));fclose(rf);
    assert(!strcmp(actual,"/mnt/ext1/Books/a ' кириллица.epub\n"));
    char child[256],statfile[256];
    snprintf(child,sizeof child,"%s/145",dir);assert(!mkdir(child,0700));
    snprintf(statfile,sizeof statfile,"%s/145/stat",dir);
    writefile(statfile,"145 (reader.lua) S 123 145 123 0 -1");
    assert(ko_running_request("/mnt/ext1/Books/a.epub",pidfile,dir,request,&task)==1&&task==145);
    writefile(statfile,"145 (reader.lua) S 123 123 100");assert(ko_task(pidfile,dir)==123);
    writefile(statfile,"145 (reader.lua) S 999 145 100");assert(ko_task(pidfile,dir)==123);
    writefile(statfile,"145 (reader.lua) Z 123 145 100");assert(ko_task(pidfile,dir)==123);
    unlink(statfile);rmdir(child);
    writefile(cmdline,"unrelated-process");assert(ko_running_request("/mnt/ext1/Books/a.epub",pidfile,dir,request,&task)==0);
    assert(ko_running_request("/mnt/ext1/Books/a\nepub",pidfile,dir,request,&task)==-1);
    unlink(request);unlink(cmdline);rmdir(proc);unlink(pidfile);rmdir(dir);
    unlink(p);unlink(s);puts("KOReader tests passed (snapshots, progress isolation, dates, streaks, malformed/empty data)");
}

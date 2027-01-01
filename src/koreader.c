#include "koreader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
static int unhex(char *out,size_t cap,const char *hex){
    size_t n=strlen(hex);if(n%2 || n/2>=cap)return 0;
    for(size_t i=0;i<n;i+=2){unsigned v=0;
        for(int j=0;j<2;j++){char c=hex[i+j];int k=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(k<0)return 0;v=v*16+k;}
        if(!v)return 0;out[i/2]=(char)v;
    }out[n/2]=0;return supported_path(out);
}
int ko_select_current(Library *l,const char *filename){
    FILE *f=fopen(filename,"rb");if(!f)return 0;
    char line[8194],path[4096];int ok=fgets(line,sizeof(line),f)!=NULL;
    int extra=fgetc(f);fclose(f);if(!ok || extra!=EOF)return 0;
    size_t n=strlen(line);if(n && line[n-1]=='\n')line[--n]=0;
    if(!unhex(path,sizeof(path),line))return 0;
    for(int i=0;i<l->count;i++)if(!strcmp(l->books[i].path,path)){
        Book current=l->books[i];memmove(l->books+1,l->books,i*sizeof(Book));l->books[0]=current;return 1;
    }
    return 0;
}
/* Civil ordinal independent of DST and timezone offsets. */
static long daynum(int y,int m,int d){y-=m<=2;int era=y/400;unsigned a=y-era*400,b=(153*(m+(m>2?-3:9))+2)/5+d-1;return era*146097L+a*365+a/4-a/100+b;}
static long parsedate(const char *s){int y,m,d;char tail;static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(strlen(s)!=10 || sscanf(s,"%4d-%2d-%2d%c",&y,&m,&d,&tail)!=3 || y<1970 || y>9999 || m<1 || m>12)return -1;
    int leap=(y%4==0 && (y%100!=0 || y%400==0));if(d<1 || d>days[m-1]+(m==2&&leap))return -1;return daynum(y,m,d);
}
static int newest(const void *aa,const void *bb){const Book *a=aa,*b=bb;if(a->opened!=b->opened)return a->opened>b->opened?-1:1;return strcmp(a->title,b->title);}
static int read_progress(Library *l,const char *name){
    FILE *f=fopen(name,"rb");if(!f)return 0;char line[8500];long long ts;int ok=1,count=0;
    if(!fgets(line,sizeof(line),f) || sscanf(line,"VSP1\t%lld",&ts)!=1){fclose(f);return 0;}
    while(fgets(line,sizeof(line),f)){
        if(!strchr(line,'\n') || ++count>1000){ok=0;break;}
        char *sep=strchr(line,'\t');if(!sep){ok=0;break;}*sep++=0;char path[4096];long long opened;int basis,page,pages,complete,used=0;
        if(!unhex(path,sizeof(path),line) || sscanf(sep,"%lld\t%d\t%d\t%d\t%d%n",&opened,&basis,&page,&pages,&complete,&used)!=5 || strcmp(sep+used,"\n") || opened<0 || basis< -1 || basis>10000 || page< -1 || pages<0 || (complete!=0&&complete!=1)){ok=0;break;}
        for(int i=0;i<l->count;i++)if(!strcmp(l->books[i].path,path)){
            Book *b=&l->books[i];b->opened=opened;b->ko_known=basis>=0;b->ko_basis=basis;
            b->page=page;b->pages=pages;b->completed=complete;break;
        }
    }
    if(ferror(f))ok=0;fclose(f);return ok;
}
static int read_stats(KoState *k,const char *name,time_t now){
    FILE *f=fopen(name,"rb");if(!f)return 0;char line[160],date[11];long long exported;
    if(!fgets(line,sizeof(line),f)||(sscanf(line,"VSS1\t%lld",&exported)!=1 && sscanf(line,"VSS2\t%lld",&exported)!=1)){fclose(f);return 0;}
    struct tm tm;if(!localtime_r(&now,&tm)){fclose(f);return 0;}
    k->has_pages=line[3]=='2';long today=daynum(tm.tm_year+1900,tm.tm_mon+1,tm.tm_mday),previous=LONG_MAX,expected=today;
    int ok=1,started=0,ended=0,count=0;
    while(fgets(line,sizeof(line),f)){
        long long seconds;int used=0,pages=0;int fields=k->has_pages?sscanf(line,"%10s\t%lld\t%d%n",date,&seconds,&pages,&used):sscanf(line,"%10s\t%lld%n",date,&seconds,&used);if(++count>36600||fields!=2+k->has_pages||pages<0||strcmp(line+used,"\n")||seconds<0){ok=0;break;}
        long day=parsedate(date);if(day<0||day>=previous||k->total_seconds>LLONG_MAX-seconds){ok=0;break;}previous=day;
        k->total_seconds+=seconds;if(day==today){k->today_seconds=seconds;k->today_pages=pages;}
        if(day<=today && today-day<366)k->daily[today-day]=seconds;
        if(seconds && day<=today && today-day<=tm.tm_yday)k->year_days++;
        if(seconds>0){k->read_days++;if(day<=today&&!ended){if(!started){if(day==today||day==today-1){expected=day;started=1;}else ended=1;}
            if(started){if(day==expected){k->streak++;expected--;}else ended=1;}}}
    }
    if(ferror(f))ok=0;fclose(f);if(ok)k->exported_at=exported;return ok;
}
void ko_load(Library *l,KoState *k,const char *pf,const char *sf,time_t now){
    memset(k,0,sizeof(*k));
    /* Never display the stock reader's progress as KOReader progress. */
    for(int i=0;i<l->count;i++){l->books[i].ko_known=0;l->books[i].ko_basis=-1;l->books[i].page=-1;l->books[i].pages=0;l->books[i].opened=0;l->books[i].completed=0;}
    k->progress_ready=read_progress(l,pf);
    if(!k->progress_ready)for(int i=0;i<l->count;i++){l->books[i].ko_known=0;l->books[i].page=-1;l->books[i].pages=0;l->books[i].opened=0;l->books[i].completed=0;}
    KoState tmp={0};if(read_stats(&tmp,sf,now)){tmp.progress_ready=k->progress_ready;tmp.stats_ready=1;*k=tmp;}
    for(int i=0;i<l->count;i++)k->completed+=l->books[i].completed;
    qsort(l->books,l->count,sizeof(Book),newest);
}

#include <unistd.h>
#include <dirent.h>
int ko_task(const char *pidfile,const char *procroot){
    FILE *f=fopen(pidfile,"rb");if(!f)return 0;long pid=0;char extra;
    int parsed=fscanf(f,"%ld %c",&pid,&extra);fclose(f);if(parsed!=1||pid<2||pid>INT_MAX)return 0;
    char path[4096],cmd[1024];if(snprintf(path,sizeof(path),"%s/%ld/cmdline",procroot,pid)>=(int)sizeof(path))return 0;
    f=fopen(path,"rb");if(!f)return 0;size_t n=fread(cmd,1,sizeof(cmd)-1,f);fclose(f);
    for(size_t i=0;i<n;i++)if(!cmd[i])cmd[i]=' ';cmd[n]=0;
    if(!strstr(cmd,"/tmp/koreader.app")&&!strstr(cmd,"/applications/koreader.app"))return 0;
    /* InkView routes events to a process group. With shell job control
       the reader can have its own group, distinct from the launcher's. */
    int task=(int)pid;
    DIR *dir=opendir(procroot);
    if(!dir)return task;
    struct dirent *entry;
    while((entry=readdir(dir))){
        const char *name=entry->d_name;
        if(!*name || name[strspn(name,"0123456789")])continue;
        if(snprintf(path,sizeof path,"%s/%s/stat",procroot,name)>=(int)sizeof path)continue;
        f=fopen(path,"r");if(!f)continue;
        int child,parent,group;char state;
        int fields=fscanf(f,"%d (reader.lua) %c %d %d",&child,&state,&parent,&group);
        fclose(f);
        if(fields==4 && state!='Z' && parent==pid && (group==child || group==pid)){
            task=group;break;
        }
    }
    closedir(dir);
    return task;
}
int ko_write_request(const char *request,const char *value){
    char path[4096];FILE *f;
    if(snprintf(path,sizeof(path),"%s.vs-XXXXXX",request)>=(int)sizeof(path))return 0;
    int fd=mkstemp(path);if(fd<0)return 0;f=fdopen(fd,"wb");if(!f){close(fd);unlink(path);return 0;}
    int ok=fprintf(f,"%s\n",value)>0;if(fflush(f)||fsync(fd))ok=0;if(fclose(f))ok=0;
    if(!ok||rename(path,request)){unlink(path);return 0;}
    return 1;
}
int ko_running_request(const char *book,const char *pidfile,const char *procroot,const char *request,int *task){
    if(!supported_path(book)||strchr(book,'\n')||strchr(book,'\r'))return -1;
    int pid=ko_task(pidfile,procroot);
    if(!pid)return 0;
    if(!ko_write_request(request,book))return -1;
    *task=(int)pid;return 1;
}

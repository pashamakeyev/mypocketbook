#include "metadata.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int decode(char *out,size_t cap,const char *s){
    size_t n=strlen(s);if(n%2 || n/2>=cap)return 0;
    for(size_t i=0;i<n;i+=2){unsigned v=0;for(int j=0;j<2;j++){
        char c=s[i+j];int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;
        if(d<0)return 0;v=v*16+d;
    }if(!v)return 0;out[i/2]=(char)v;}out[n/2]=0;return 1;
}
int metadata_load(Library *l,const char *filename){
    FILE *f=fopen(filename,"rb");if(!f)return 0;char line[20480];int loaded=0,rows=0;
    if(!fgets(line,sizeof(line),f) || strcmp(line,"VSM1\n")){fclose(f);return 0;}
    while(fgets(line,sizeof(line),f) && ++rows<=MAX_BOOKS){
        size_t n=strlen(line);if(!n || line[n-1]!='\n')break;line[n-1]=0;
        char *field[6];field[0]=line;int good=1;
        for(int i=1;i<6;i++){char *sep=strchr(field[i-1],'\t');if(!sep){good=0;break;}*sep=0;field[i]=sep+1;}
        if(!good)continue;
        char *desc=strchr(field[5],'\t');if(desc)*desc++=0;
        char path[4096],authors[1024],series[512],*end;
        if(!decode(path,sizeof(path),field[0]) || !supported_path(path) || !decode(authors,sizeof(authors),field[3]) || !decode(series,sizeof(series),field[4]))continue;
        long long modified=strtoll(field[1],&end,10);if(end==field[1] || *end || modified<0)continue;
        long long bytes=strtoll(field[2],&end,10);if(end==field[2] || *end || bytes<0)continue;
        double index=strtod(field[5],&end);if(end==field[5] || *end || !isfinite(index) || index< -1)continue;
        for(int i=0;i<l->count;i++){Book *b=&l->books[i];if(strcmp(path,b->path) || b->modified!=modified || b->bytes!=bytes)continue;
            if(desc&&!decode(b->description,sizeof(b->description),desc))b->description[0]=0;
            if(authors[0]){snprintf(b->authors,sizeof(b->authors),"%s",authors);if(!b->author[0])snprintf(b->author,sizeof(b->author),"%.255s",authors);}
            if(series[0]){snprintf(b->series,sizeof(b->series),"%s",series);b->series_index=index;b->series_number_known=index>=0;}
            loaded++;break;
        }
    }
    fclose(f);return loaded;
}
void metadata_request(const Library *l,const char *filename){
    char tmp[4096];if(snprintf(tmp,sizeof(tmp),"%s.tmp",filename)>=(int)sizeof(tmp))return;
    FILE *f=fopen(tmp,"wb");if(!f)return;
    int ok=fputs("VSREQ1\n",f)>=0;
    for(int i=0;i<l->count && ok;i++){
        const unsigned char *p=(const unsigned char*)l->books[i].path;
        for(;*p;p++)if(fprintf(f,"%02x",*p)<0){ok=0;break;}
        if(fputc('\n',f)==EOF)ok=0;
    }
    if(fclose(f))ok=0;if(ok)rename(tmp,filename);else remove(tmp);
}

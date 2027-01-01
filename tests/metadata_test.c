#include "metadata.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static Library library;
static void put(const char *p,const char *text){FILE *f=fopen(p,"wb");assert(f);fputs(text,f);assert(!fclose(f));}
int main(void){
    library.count=1;Book *b=&library.books[0];strcpy(b->path,"/mnt/ext1/Books/a.epub");b->modified=100;b->bytes=200;
    char file[]="/tmp/vs-metadata-XXXXXX";int fd=mkstemp(file);assert(fd>=0);close(fd);
    const char *row="VSM1\n2f6d6e742f657874312f426f6f6b732f612e65707562\t100\t200\t412042\t536572696573\t1.5\n";
    put(file,row);assert(metadata_load(&library,file)==1);assert(!strcmp(b->authors,"A B")&&!strcmp(b->series,"Series")&&b->series_number_known&&b->series_index==1.5);
    b->modified=101;assert(!metadata_load(&library,file));b->modified=100;
    put(file,"VSM1\n2f6d6e742f657874312f426f6f6b732f612e65707562\t100\t200\t\t\tnan\n");assert(!metadata_load(&library,file));
    put(file,"VSM1\n2f6d6e742f657874312f426f6f6b732f612e65707562\t100\t200\t\t53\t0\n");assert(metadata_load(&library,file)==1&&b->series_index==0);
    put(file,"VSM1\n2f6d6e742f657874312f426f6f6b732f612e65707562\t100\t200\t\t53\t0\t44657363\n");
    assert(metadata_load(&library,file)==1&&!strcmp(b->description,"Desc"));
    metadata_request(&library,file);FILE*f=fopen(file,"rb");assert(f);char buffer[100];assert(fgets(buffer,sizeof(buffer),f)&&!strcmp(buffer,"VSREQ1\n"));fclose(f);unlink(file);
    puts("Metadata snapshot tests passed: exact paths, fractional/zero series order, empty fields, stale fingerprints, malformed input");
}

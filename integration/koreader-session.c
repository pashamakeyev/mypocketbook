/* Start KOReader in its own session: InkView identifies tasks by process group. */
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#ifndef VERSE_READER
#define VERSE_READER "/mnt/ext1/applications/koreader.app"
#endif
int main(void){
    pid_t before=getpgrp();
    if(setsid()<0 && getpgrp()!=getpid()){
        fprintf(stderr,"VerseShelf boot: setsid failed: %s\n",strerror(errno));return 1;
    }
    fprintf(stderr,"VerseShelf boot: pid=%ld pgid=%ld previous_pgid=%ld\n",(long)getpid(),(long)getpgrp(),(long)before);
    char *const args[]={(char*)VERSE_READER,NULL};
    execv(VERSE_READER,args);
    fprintf(stderr,"VerseShelf boot: exec failed: %s\n",strerror(errno));return 127;
}

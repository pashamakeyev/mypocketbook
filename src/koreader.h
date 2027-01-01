#ifndef VERSESHELF_KOREADER_H
#define VERSESHELF_KOREADER_H
#include "library.h"
#include <time.h>
typedef struct {int has_pages,today_pages,year_days;long long daily[366]; int progress_ready,stats_ready,streak,read_days,completed;long long today_seconds,total_seconds,exported_at;} KoState;
/* Snapshot files are owned by our companion plugin; no Lua is evaluated here. */
void ko_load(Library *lib,KoState *state,const char *progress_file,const char *stats_file,time_t now);
int ko_select_current(Library *lib,const char *filename);
/* Existing-instance protocol verified against the installed PocketBook launcher. */
int ko_task(const char *pidfile,const char *procroot);
int ko_write_request(const char *request,const char *value);
int ko_running_request(const char *book,const char *pidfile,const char *procroot,const char *request,int *pid);

#endif

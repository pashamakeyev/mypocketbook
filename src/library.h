#ifndef LIBRARY_H
#define LIBRARY_H
#include <stddef.h>
#define MAX_BOOKS 1000
typedef struct { char description[1536]; char path[4096], title[512], author[256], authors[1024], series[512]; double series_index; int series_number_known; int page, pages, completed, ko_known, ko_basis; long long opened, added, id, modified, bytes; } Book;
typedef struct { Book books[MAX_BOOKS]; int count, truncated, from_db; char error[256]; } Library;
int supported_path(const char *path);
int progress(const Book *book);
int load_library(Library *lib, const char *dbpath);
void scan_books(Library *lib, const char *root);
#endif

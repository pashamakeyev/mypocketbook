#ifndef VERSESHELF_METADATA_H
#define VERSESHELF_METADATA_H
#include "library.h"
/* Bounded, typed snapshot exported by the file metadata indexer. No XML/Lua evaluation. */
int metadata_load(Library *lib,const char *filename);
void metadata_request(const Library *lib,const char *filename);
#endif

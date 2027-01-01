#ifndef SHELF_LAYOUT_H
#define SHELF_LAYOUT_H
#include <stdio.h>
#include <string.h>

/* Reference pixels (784 x 1200). Drawing and hit testing share these bounds. */
enum { LIST_TOP=294, LIST_H=812, SHELF_X=40, SHELF_WIDTH=681 };

static inline int shelf_rows(int cols,int groups){
    return groups ? 7 : cols==1 ? 6 : 2;
}

static inline int last_offset(int count,int cols,int rows){
    int extra=count-cols*rows;
    return extra>0 ? ((extra+cols-1)/cols)*cols : 0;
}

static inline int aligned_offset(int requested,int count,int cols,int rows){
    int end=last_offset(count,cols,rows);
    if(requested<0)return 0;
    return requested>end ? end : requested/cols*cols;
}

/* Draw a white keyline around the dark, notched tab. All values are
   physical pixels, so even a scaled thumbnail retains a visible outline. */
static inline int ribbon_height(int x,int w){
    int edge=x<w-1-x?x:w-1-x;
    return w*5/4-edge*2/3;
}

/* For a single three-part name, keep first and last only when the full
   caption would truncate. Never mutate catalog, search or group keys. */
static inline int compact_author(const char *name,char *out,size_t size){
    const char *first=strchr(name,' '),*last=strrchr(name,' ');
    if(!first || first==name || first==last || !last[1] || first[1]==' ' ||
       strchr(first+1,' ')!=last || strpbrk(name,",;\n&/"))return 0;
    int n=snprintf(out,size,"%.*s%s",(int)(first-name),name,last);
    return n>0 && (size_t)n<size;
}
#endif

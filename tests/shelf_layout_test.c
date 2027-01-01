#include "shelf_layout.h"
#include <assert.h>

int main(void){
    assert(shelf_rows(1,0)==6 && shelf_rows(1,1)==7);
    assert(shelf_rows(3,0)==2 && shelf_rows(2,0)==2);
    for(int n=0;n<=1000;n++)for(int c=1;c<=3;c++){
        int rows=shelf_rows(c,0),page=rows*c;
        int last=last_offset(n,c,rows);
        assert(last%c==0 && last>=0 && last+page>=n);
        if(n<=page)assert(last==0);
        else assert(last+page-n<c);
        for(int pos=0;pos<n;pos++){
            int a=aligned_offset(pos,n,c,rows);
            assert(a>=0 && a%c==0 && a<=pos && pos<a+page);
        }
        assert(aligned_offset(-5,n,c,rows)==0);
        assert(aligned_offset(2000,n,c,rows)==last);
    }
    for(int w=22;w<=48;w++){
        assert(ribbon_height(0,w)>ribbon_height(w/2,w));
        for(int j=0;j<w;j++)assert(ribbon_height(j,w)==ribbon_height(w-1-j,w));
    }
    char buf[256];
    assert(compact_author("Иван Сергеевич Тургенев",buf,sizeof buf));
    assert(!strcmp(buf,"Иван Тургенев"));
    assert(!compact_author("Анна Ахматова",buf,sizeof buf));
    assert(!compact_author("A, B C",buf,sizeof buf));
    assert(!compact_author("A B C",buf,2));
    puts("Shelf layout tests passed: aligned paging, six-book views, bookmark, captions");
}

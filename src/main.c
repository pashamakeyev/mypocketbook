#include <inkview.h>
#include <sys/stat.h>
#include "library.h"
#include "koreader.h"
#include "metadata.h"
#include <ctype.h>
#include "personal.h"
#define ROOT "/mnt/ext1/system/verseshelf/"
static sqlite3 *db;
static Note notes[MAX_BOOKS];
static char original[MAX_BOOKS][775];
static int states[MAX_BOOKS],goal,detail=-1,calendar,held,context=-1,edit_id,old_offset;
static char input[512];
static const char *labels[]={"Все","Прочитаны","Не начаты","Читаю","В планах","Отложены","Нет данных"};
static void launch(int i);
static void refresh(void);
static void draw(void);
static KoState ko;
#include "shelf_layout.h"
/* Reference coordinates: 784 x 1200. All hit regions use the same transform. */
static Library library;
static int width, height, selected, offset=0, settings, library_view, sort_name, status_filter, tiles, sleeping;
static char query[256], keyboard_query[256];
static int capture_only;
static int group_mode,group_active,group_listing,sort_series;
static char group_key[512];
typedef struct {char key[512];int count;} Group;
static Group groups[4000];
static int group_count;
static ifont *regular, *small, *heading, *titlefont, *number, *tile_title, *tile_author;
static int fontsize;
static const int bg=0xffffff, panel=0xffffff, ink=0x111111, muted=0x444444, rule=0x999999;
typedef struct {char path[4096];int w,h;ibitmap *bitmap;} Cover;
static Cover covers[10];
static int X(int v){return v*width/784;}
/* Leave room below the firmware status/task controls. */
static int top_inset, touch_x, touch_y, list_touch;
static int Y(int v){return top_inset+v*(height-top_inset)/1200;}
static int H(int v){return v*(height-top_inset)/1200;}
static int shelf[1000], shelf_count, scroll_updates;
enum { CONTROL_H=60, CONTROL_R=10, ACTION_H=80, ACTION_R=14, FOOT_Y=1048 };
static int has_yaknigi, returning_home, touch_active;
#define YA_REQUEST ROOT "yaknigi.request"
#define YA_PLUGIN "/mnt/ext1/applications/koreader/plugins/yaknigi.koplugin/main.lua"
static unsigned letter(const unsigned char **p){
    unsigned c=*(*p)++;
    if(c>=0xc0 && c<0xe0 && **p){c=((c&31)<<6)|(*(*p)++&63);}
    else if(c>=0xe0 && c<0xf0 && (*p)[0] && (*p)[1]){c=((c&15)<<12)|(((*p)[0]&63)<<6)|((*p)[1]&63);*p+=2;}
    if(c>='A' && c<='Z')c+=32;
    if(c>=0x410 && c<=0x42f)c+=32;
    if(c==0x401)c=0x451;
    if(c==0x451)c=0x435; /* ё sorts with е */
    return c;
}
static int namecmp(const char *aa,const char *bb){
    const unsigned char *a=(const unsigned char*)aa,*b=(const unsigned char*)bb;
    while(*a && *b){unsigned u=letter(&a),v=letter(&b);if(u!=v)return u<v?-1:1;}
    return *a?1:*b?-1:0;
}
static int author_names(const Book *book,char names[16][512]){
    const char *p=book->authors[0]?book->authors:book->author;int count=0;
    while(*p && count<16){
        const char *end=p;while(*end && *end!='\n' && (book->authors[0] || *end!=';'))end++;
        const char *a=p,*b=end;while(a<b && isspace((unsigned char)*a))a++;while(b>a && isspace((unsigned char)b[-1]))b--;
        size_t len=(size_t)(b-a);if(len>=512)len=511;
        if(len){memcpy(names[count],a,len);names[count][len]=0;int duplicate=0;
            for(int i=0;i<count;i++)if(!namecmp(names[i],names[count]))duplicate=1;
            if(!duplicate)count++;
        }
        p=*end?end+1:end;
    }
    if(!count){names[0][0]=0;count=1;}return count;
}
static const char *group_label(const char *key){return *key?key:group_mode==1?"Автор не указан":group_mode==3?"Без подборки":"Без серии";}
static void add_group(const char *key){
    for(int i=0;i<group_count;i++)if(!namecmp(groups[i].key,key)){groups[i].count++;return;}
    if(group_count>=4000)return;
    snprintf(groups[group_count].key,sizeof(groups[group_count].key),"%s",key);groups[group_count++].count=1;
}
static int compare_groups(const void *a,const void *b){
    const Group *x=a,*y=b;if(!x->key[0] || !y->key[0])return x->key[0]?-1:y->key[0]?1:0;
    return namecmp(x->key,y->key);
}
static int compare_books(const void *a,const void *b){
    int i=*(const int*)a,j=*(const int*)b;
    if(status_filter==PLAN && !sort_name && notes[i].queued!=notes[j].queued)return notes[i].queued<notes[j].queued?-1:1;
    if(sort_name==2 && library.books[i].opened!=library.books[j].opened)return library.books[i].opened>library.books[j].opened?-1:1;
    if(group_mode==2 && group_active && sort_series){
        const Book *x=&library.books[i],*y=&library.books[j];
        if(x->series_number_known!=y->series_number_known)return x->series_number_known?-1:1;
        if(x->series_number_known && x->series_index!=y->series_index)return x->series_index<y->series_index?-1:1;
        return namecmp(x->title,y->title);
    }
    if(!sort_name && library.books[i].added!=library.books[j].added)
        return library.books[i].added>library.books[j].added?-1:1;
    const unsigned char *x=(const unsigned char*)library.books[i].title,*y=(const unsigned char*)library.books[j].title;
    while(*x && *y){unsigned u=letter(&x),v=letter(&y);if(u!=v)return u<v?-1:1;}
    if(*x || *y)return *x?1:-1;
    return strcmp(library.books[i].path,library.books[j].path);
}
static int contains(const char *text,const char *needle){
    if(!*needle)return 1;
    for(const unsigned char *start=(const unsigned char*)text;*start;){
        const unsigned char *a=start,*b=(const unsigned char*)needle;
        while(*a && *b){if(letter(&a)!=letter(&b))break;if(!*b)return 1;}
        letter(&start);
    }
    return 0;
}
static void rebuild_shelf(void){
    shelf_count=0;group_count=0;group_listing=group_mode && !group_active;
    for(int i=0;i<library.count;i++){
        Book *b=&library.books[i];
        if(status_filter && states[i]!=status_filter)continue;
        if(!contains(original[i],query) && !contains(notes[i].collection,query) && !contains(b->title,query) && !contains(b->author,query) && !contains(b->authors,query) && !contains(b->series,query))continue;
        if(group_mode){
            int member=0;
            if(group_mode==3){if(group_listing)add_group(notes[i].collection);else member=!namecmp(notes[i].collection,group_key);}
            else if(group_mode==2){if(group_listing)add_group(b->series);else member=!namecmp(b->series,group_key);}
            else {char names[16][512];int n=author_names(b,names);for(int j=0;j<n;j++){
                if(group_listing)add_group(names[j]);else if(!namecmp(names[j],group_key))member=1;
            }}
            if(group_listing || !member)continue;
        }
        shelf[shelf_count++]=i;
    }
    if(group_listing){qsort(groups,group_count,sizeof(groups[0]),compare_groups);shelf_count=group_count;}
    else qsort(shelf,shelf_count,sizeof(shelf[0]),compare_books);
    if(offset>=shelf_count)offset=0;
}
static int shelf_index(int position){return position>=0 && position<shelf_count?shelf[position]:-1;}
static int S(int v){int a=X(v),b=H(v);return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static void area(int x,int y,int w,int h,int color){FillArea(X(x),Y(y),X(w),H(h),color);}
static void text(int x,int y,int w,int h,const char *s,ifont *f,int color,int align){
    SetFont(f,color);DrawTextRect(X(x),Y(y),X(w),H(h),s,align|VALIGN_TOP|DOTS);
}
static void roundrect(int x,int y,int w,int h,int r,int color){
    /* Integer scanlines: the same primitive on host preview and InkView. */
    x=X(x);y=Y(y);w=X(w);h=H(h);r=S(r);
    FillArea(x+r,y,w-2*r,h,color);FillArea(x,y+r,w,h-2*r,color);
    for(int i=0;i<r;i++) {int d=r-i-1,dx=0;while((dx+1)*(dx+1)+d*d<=r*r)dx++;
        FillArea(x+r-dx,y+i,w-2*r+2*dx,1,color);
        FillArea(x+r-dx,y+h-1-i,w-2*r+2*dx,1,color);
    }
}
static void control(int x,int y,int w,int h,int r,int active){
    roundrect(x,y,w,h,r,active?ink:muted);
    if(!active)roundrect(x+2,y+2,w-4,h-4,r-2,panel);
}
static void choice(int x,int y,int w,const char *label,int active){
    control(x,y,w,CONTROL_H,CONTROL_R,active);
    text(x+6,y+14,w-12,40,label,small,active?panel:ink,ALIGN_CENTER);
}
static void button(int x,int y,int w,const char *label,int active){
    control(x,y,w,ACTION_H,ACTION_R,active);
    text(x+8,y+20,w-16,48,label,regular,active?panel:ink,ALIGN_CENTER);
}
enum { LEFTWARD, RIGHTWARD, UPWARD, DOWNWARD };
static void chevron(int x,int y,int dir){
    for(int i=-10;i<=10;i++){
        int d=(5-abs(i))*(dir==LEFTWARD||dir==UPWARD?-1:1);
        if(dir<=RIGHTWARD)area(x+d-2,y+i,5,3,ink);
        else area(x+i,y+d-2,3,5,ink);
    }
}
static void back_label(const char *label){
    chevron(64,76,LEFTWARD);
    text(88,55,137,60,label,regular,ink,ALIGN_LEFT);
}
static void dropdown(int x,int w,const char *label){
    control(x,207,w,CONTROL_H,CONTROL_R,0);
    text(x+5,221,w-39,40,label,small,ink,ALIGN_CENTER);
    chevron(x+w-21,236,DOWNWARD);
}
static void progress_bar(int x,int y,int w,int pct){
    roundrect(x,y,w,10,5,rule);
    if(pct>0)roundrect(x,y,max(10,w*(pct>100?100:pct)/100),10,5,ink);
}
static void view_icon(int x,int mode){
    int fg=tiles==mode?panel:ink;
    choice(x,207,60,"",tiles==mode);
    int cols=mode?mode+1:1,rows=mode?2:3;
    for(int i=0;i<rows;i++)for(int j=0;j<cols;j++)
        area(x+11+j*39/cols,219+i*36/rows,39/cols-3,mode?36/rows-3:5,fg);
}
static void update_shelf(void){
    /* Periodic full refresh clears e-ink ghosting; other scrolls touch only the list. */
    if(++scroll_updates%6==0)FullUpdate();
    else PartialUpdate(X(40),Y(LIST_TOP),X(710),H(1200-LIST_TOP));
}
static ifont *openfont(const char *name,int size){
    ifont *f=OpenFont(name,size,1);
    if(!f)f=OpenFont("DejaVuSans",size,1);
    return f;
}
static void fonts(void){
    int size=max(17,S(27));if(size==fontsize)return;
    if(regular){CloseFont(regular);CloseFont(small);CloseFont(heading);CloseFont(titlefont);CloseFont(number);CloseFont(tile_title);CloseFont(tile_author);}
    regular=openfont("DejaVuSans",size);small=openfont("DejaVuSans",max(14,S(23)));
    heading=openfont("DejaVuSans-Bold",max(27,S(48)));
    titlefont=openfont("DejaVuSans-Bold",max(19,S(30)));
    tile_title=openfont("LiberationSans-Bold",max(16,S(24)));
    tile_author=openfont("LiberationSans",max(15,S(22)));
    number=openfont("DejaVuSans-Bold",max(27,S(48)));fontsize=size;
}
static void cover(int slot,int index,int x,int y,int w,int h){
    if(index<0 || index>=library.count)return;
    Cover *c=&covers[slot];Book *b=&library.books[index];
    if(strcmp(c->path,b->path) || c->w!=X(w) || c->h!=H(h)) {
        free(c->bitmap);c->bitmap=GetBookCover(b->path,max(X(w),H(h)),max(X(w),H(h)));
        if(c->bitmap && c->bitmap->width && c->bitmap->height){
            ibitmap *source=c->bitmap;int cw=source->width,ch=source->height;
            if((long long)cw*H(h)>(long long)ch*X(w))cw=(long long)ch*X(w)/H(h);
            else ch=(long long)cw*H(h)/X(w);
            ibitmap *cropped=BitmapStretchCopy(source,(source->width-cw)/2,(source->height-ch)/2,cw,ch,X(w),H(h));
            if(cropped){free(source);c->bitmap=cropped;}
        }
        snprintf(c->path,sizeof(c->path),"%s",b->path);c->w=X(w);c->h=H(h);
    }
    roundrect(x,y,w,h,7,rule);
    if(c->bitmap) {
        /* Center-cropped at the target aspect ratio, without distorting the cover. */
        SetClip(X(x),Y(y),X(w),H(h));
        DrawBitmap(X(x)+(X(w)-c->bitmap->width)/2,Y(y)+(H(h)-c->bitmap->height)/2,c->bitmap);
        SetClip(0,0,width,height);
        int r=S(7),xx=X(x),yy=Y(y),ww=X(w),hh=H(h);
        for(int i=0;i<r;i++){int d=r-i-1,dx=0;while((dx+1)*(dx+1)+d*d<=r*r)dx++;
            int cut=r-dx;
            FillArea(xx,yy+i,cut,1,panel);FillArea(xx+ww-cut,yy+i,cut,1,panel);
            FillArea(xx,yy+hh-1-i,cut,1,panel);FillArea(xx+ww-cut,yy+hh-1-i,cut,1,panel);
        }
    } else {
        text(x+15,y+30,w-30,h-60,"—",small,ink,ALIGN_CENTER);
    }

}

static int columns(void){return group_listing?1:tiles+1;}
static int rows(void){return shelf_rows(columns(),group_listing);}
static int visible(void){return rows()*columns();}
static int row_height(void){return LIST_H/rows();}
static int scroll_limit(void){return last_offset(shelf_count,columns(),rows());}
static void position(int pos){
    offset=aligned_offset(pos,shelf_count,columns(),rows());
    selected=group_listing?-1:shelf_index(offset);
}

/* Black ribbon with a small open book. The white contour stays readable
   against dark covers. Keep it in the cover's own bounds at either scale. */
static void bookmark(int right,int top,int thumbnail){
    int w=max(22,S(thumbnail?35:48)),border=max(1,w/18);
    int x=right-w-2,y=top;
    for(int j=0;j<w;j++){
        int h=ribbon_height(j,w);
        FillArea(x+j,y,1,h,panel);
        if(j>=border && j<w-border)
            FillArea(x+j,y+border,1,h-3*border,0);
    }
    int mid=x+w/2,half=w*28/100,stroke=max(2,w/14);
    for(int j=-half;j<=half;j++){
        int d=abs(j),curve=(2*d-half)*(2*d-half)*stroke/(half*half);
        int start=y+w/4+curve,end=start+w/3;
        if((j>=-stroke/2 && j<(stroke+1)/2) || d>half-stroke)
            FillArea(mid+j,start,1,end-start+stroke,panel);
        else {
            FillArea(mid+j,start,1,stroke,panel);
            FillArea(mid+j,end,1,stroke,panel);
        }
    }
}

static void shelf_cover(int slot,int index,int x,int y,int w,int h,int thumbnail){
    cover(slot,index,x,y,w,h);
    if(states[index]==FINISHED)bookmark(X(x)+X(w),Y(y),thumbnail);
}

static void badge(int i,char *out,size_t cap){
    int pct=progress(&library.books[i]);
    if(states[i]==READING && pct==0)snprintf(out,cap,"<1%%");
    else if(states[i]==READING && pct>0)snprintf(out,cap,"%d%%",pct);
    else snprintf(out,cap,"%s",states[i]==PLAN?"План":states[i]==PAUSED?"Пауза":states[i]==UNKNOWN?"?":"");
}

static void book_row(int slot,int i,int y,const char *mark){
    Book *b=&library.books[i];
    int available=*mark?433:536;
    shelf_cover(slot,i,61,y+6,85,121,1);
    text(177,y+23,available,44,b->title,titlefont,ink,ALIGN_LEFT);
    char detail_line[512];
    if(group_mode==2 && group_active && b->series_number_known)
        snprintf(detail_line,sizeof detail_line,"№ %.8g · %s",b->series_index,b->author);
    else snprintf(detail_line,sizeof detail_line,"%s",b->author);
    text(177,y+68,available,41,detail_line,regular,muted,ALIGN_LEFT);
    if(*mark)text(612,y+44,100,44,mark,regular,ink,ALIGN_RIGHT);
}

static void book_tile(int slot,int i,int x,int y,int w,const char *mark){
    Book *b=&library.books[i];
    int cw=columns()==2?195:177,ch=columns()==2?273:264;
    int cx=x+(w-cw)/2,cy=y+15;
    shelf_cover(slot,i,cx,cy,cw,ch,0);
    if(*mark){
        int mw=76;
        area(cx+cw-mw,cy,mw,37,panel);
        text(cx+cw-mw,cy+3,mw,33,mark,small,ink,ALIGN_CENTER);
    }
    if(states[i]==READING){
        int pct=progress(b);
        area(cx,cy+ch+1,cw,4,rule);
        if(pct>0)area(cx,cy+ch+1,max(1,cw*pct/100),4,ink);
    }
    int ty=cy+ch+11;
    SetFont(tile_title,ink);
    int lines=TextRectHeight(X(w-6),b->title,ALIGN_CENTER|VALIGN_TOP)>H(30)?2:1;
    text(x+3,ty,w-6,lines*30,b->title,tile_title,ink,ALIGN_CENTER);
    char compact[256];
    const char *author=b->author;
    SetFont(tile_author,muted);
    if(StringWidth(author)>X(w-6) && compact_author(author,compact,sizeof compact))
        author=compact;
    text(x+3,ty+lines*30+4,w-6,35,author,tile_author,muted,ALIGN_CENTER);
}

static void draw_shelf(void){
    area(40,LIST_TOP,710,1200-LIST_TOP,panel);
    int c=columns(),rh=row_height();
    char line[512],mark[48];
    for(int r=0;r<visible() && r+offset<shelf_count;r++){
        int y=LIST_TOP+r/c*rh;
        if(group_listing){
            Group *g=&groups[offset+r];
            text(55,y+24,535,73,group_label(g->key),regular,ink,ALIGN_LEFT);
            snprintf(line,sizeof line,"%d",g->count);
            text(585,y+30,95,50,line,regular,ink,ALIGN_RIGHT);chevron(705,y+50,RIGHTWARD);
            area(55,y+rh-2,660,2,rule);
        }else{
            int i=shelf_index(offset+r);
            badge(i,mark,sizeof mark);
            if(c==1)book_row(r+1,i,y,mark);
            else book_tile(r+1,i,SHELF_X+(r%c)*(SHELF_WIDTH/c),y,SHELF_WIDTH/c,mark);
        }
    }
    if(!shelf_count)text(55,510,668,150,"Нет совпадений. Измените фильтр или поиск.",regular,muted,ALIGN_CENTER);
    if(scroll_limit()){
        int thumb=max(40,LIST_H*visible()/shelf_count);
        area(736,LIST_TOP,6,LIST_H,rule);
        area(731,LIST_TOP+(LIST_H-thumb)*offset/scroll_limit(),14,thumb,ink);
    }
    int end=offset+visible();if(end>shelf_count)end=shelf_count;
    snprintf(line,sizeof line,"%d–%d из %d",shelf_count?offset+1:0,end,shelf_count);
    text(55,1138,235,42,line,small,muted,ALIGN_LEFT);
    if(!group_listing)text(275,1138,275,42,"Удержать → меню",small,muted,ALIGN_CENTER);
    choice(566,1123,70,"",0);choice(652,1123,70,"",0);
    chevron(601,1153,UPWARD);chevron(687,1153,DOWNWARD);
}
static void scroll_shelf(int rows){
    int prev=offset;position(offset+rows*columns());
    if(prev!=offset){draw_shelf();update_shelf();}
}
static void draw(void);
static void open_group(int index){
    if(index<0 || index>=group_count)return;
    old_offset=offset;snprintf(group_key,sizeof(group_key),"%s",groups[index].key);group_active=1;sort_series=group_mode==2;
    offset=0;rebuild_shelf();selected=shelf_index(0);draw();
}
static void menu_done(int id){
    if(id>=400 && id<=403){group_mode=id-400;group_active=0;group_key[0]=0;offset=0;sort_series=0;rebuild_shelf();selected=shelf_index(0);draw();return;}
    if(id>=100 && id<=103)sort_series=id==102;
    if(id==100 || id==101)sort_name=id-100;
    else if(id==102)sort_name=1;
    else if(id==103)sort_name=2;
    else if(id>=200 && id<=206)status_filter=id-200;
    else if(id==300 || id==301)tiles=id-300;
    else return;
    offset=0;rebuild_shelf();selected=shelf_index(0);draw();
}
static imenu sort_menu[]={{ITEM_ACTIVE,100,"Сначала новые",NULL},{ITEM_ACTIVE,101,"Название",NULL},{ITEM_ACTIVE,103,"Недавние",NULL},{0,0,NULL,NULL}};
static imenu grouping_menu[]={{ITEM_ACTIVE,400,"Все книги",NULL},{ITEM_ACTIVE,401,"По авторам",NULL},{ITEM_ACTIVE,402,"По сериям",NULL},{ITEM_ACTIVE,403,"Подборки",NULL},{0,0,NULL,NULL}};
static imenu series_sort_menu[]={{ITEM_ACTIVE,102,"Номер в серии",NULL},{ITEM_ACTIVE,100,"Сначала новые",NULL},{ITEM_ACTIVE,101,"Название",NULL},{ITEM_ACTIVE,103,"Недавние",NULL},{0,0,NULL,NULL}};
static imenu status_menu[]={{ITEM_ACTIVE,200,"Все книги",NULL},{ITEM_ACTIVE,201,"Прочитаны",NULL},{ITEM_ACTIVE,202,"Не начаты",NULL},{ITEM_ACTIVE,203,"Читаю",NULL},{ITEM_ACTIVE,204,"В планах",NULL},{ITEM_ACTIVE,205,"Отложены",NULL},{ITEM_ACTIVE,206,"Нет данных",NULL},{0,0,NULL,NULL}};


static void search_done(char *value){
    if(value)if(value!=query)snprintf(query,sizeof(query),"%s",value);
    offset=0;rebuild_shelf();selected=shelf_index(0);draw();
}
static void sleep_card(int y,int h){
    roundrect(32,y,720,h,24,ink);roundrect(34,y+2,716,h-4,22,panel);
}
static void draw_sleep(void){
    sleep_card(32,520);sleep_card(580,145);sleep_card(755,390);
    text(55,55,650,42,"СЕЙЧАС ЧИТАЮ",small,muted,ALIGN_LEFT);
    int pct=-1;
    if(library.count){
        Book *b=&library.books[0];pct=progress(b);
        cover(0,0,60,115,260,400);
        text(345,135,350,180,b->title,titlefont,ink,ALIGN_LEFT);
        SetFont(titlefont,ink);int title_h=TextRectHeight(X(350),b->title,ALIGN_LEFT|VALIGN_TOP);
        if(title_h>H(180))title_h=H(180);
        int author_y=135+title_h*1200/(height-top_inset)+16;
        text(345,author_y,350,100,b->author,regular,muted,ALIGN_LEFT);
    }
    text(55,600,320,45,"ПРОГРЕСС",small,muted,ALIGN_LEFT);
    char info[160];
    if(pct>=0)snprintf(info,sizeof(info),"%d%% прочитано",pct);else snprintf(info,sizeof(info),"Прогресс неизвестен");
    text(400,598,310,55,info,titlefont,ink,ALIGN_LEFT);
    progress_bar(55,680,668,pct);
    text(55,790,650,42,"СТАТИСТИКА ЧТЕНИЯ",small,muted,ALIGN_LEFT);
    char today[48],streak[48],done[48];
    if(ko.stats_ready){if(ko.has_pages)snprintf(today,sizeof(today),"%d стр.",ko.today_pages);else snprintf(today,sizeof(today),"%lld мин",ko.today_seconds/60);snprintf(streak,sizeof(streak),"%d",ko.streak);}
    else {snprintf(today,sizeof(today),"—");snprintf(streak,sizeof(streak),"—");}
    if(ko.progress_ready)snprintf(done,sizeof(done),"%d",ko.completed);else snprintf(done,sizeof(done),"—");
    text(55,870,212,70,today,number,ink,ALIGN_CENTER);text(283,870,212,70,streak,number,ink,ALIGN_CENTER);text(511,870,212,70,done,number,ink,ALIGN_CENTER);
    text(55,955,212,44,"Сегодня",small,muted,ALIGN_CENTER);text(283,955,212,44,"Дней подряд",small,muted,ALIGN_CENTER);text(511,955,212,44,"Прочитано",small,muted,ALIGN_CENTER);
    if(ko.stats_ready)snprintf(info,sizeof(info),"Всего %lld ч %02lld мин",ko.total_seconds/3600,ko.total_seconds/60%60);else snprintf(info,sizeof(info),"Статистика пока недоступна");
    text(55,1060,650,55,info,regular,muted,ALIGN_CENTER);
}
static void load_personal(void){
    if(!db){
        db=store_open(ROOT "personal.sqlite3");
        tiles=pref(db,"view",-1);if(tiles<0||tiles>2)tiles=0;
        offset=pref(db,"offset",-1);
    }
    goal=pref(db,"goal",-1);
    if(!goal||goal>366)goal=100;
    memset(notes,0,sizeof notes);
    ko.completed=0;
    for(int i=0;i<library.count;i++){
        Book *b=&library.books[i];Note *n=&notes[i];
        snprintf(original[i],sizeof original[i],"%s\n%s",b->title,b->author);
        store_note(db,b->path,n,0);
        if(*n->title)strcpy(b->title,n->title);
        if(*n->author){strcpy(b->author,n->author);strcpy(b->authors,n->author);}
        states[i]=reading_state(b,n,ko.progress_ready);
        if(states[i]==FINISHED)ko.completed++;
    }
}
static void save_note(Note n){
    if(!store_note(db,library.books[context].path,&n,1)){
        Message(ICON_WARNING,"VerseShelf","Не удалось сохранить изменения",2200);return;
    }
    refresh();
}
static void keyboard_done(char *v){
    if(!v)return;
    if(edit_id==510){
        char *end;long days=strtol(v,&end,10);
        if(*end || days<1 || days>366 || !pref(db,"goal",(int)days)){
            Message(ICON_WARNING,"Цель","Укажите от 1 до 366 дней",1800);return;
        }
        goal=(int)days;draw();return;
    }
    if(context<0||context>=library.count)return;
    Note n=notes[context];
    if(edit_id==505)snprintf(n.title,sizeof n.title,"%s",v);
    if(edit_id==506)snprintf(n.author,sizeof n.author,"%s",v);
    if(edit_id==507)snprintf(n.collection,sizeof n.collection,"%s",v);
    save_note(n);
}
static void reset_answer(int yes){
    if(yes!=1 || context<0 || context>=library.count)return;
    Book *b=&library.books[context];
    FILE *f=fopen(ROOT "restart.tmp","w");
    if(!f){Message(ICON_WARNING,"VerseShelf","Не удалось начать заново",2000);return;}
    int ok=fprintf(f,"%lld\n%s\n",(long long)time(NULL),b->path)>0;
    if(fclose(f)||!ok||rename(ROOT "restart.tmp",ROOT "restart.txt")){
        Message(ICON_WARNING,"VerseShelf","Ошибка записи",2000);return;
    }
    Note n=notes[context];n.status=0;n.queued=0;
    if(!store_note(db,b->path,&n,1)){remove(ROOT "restart.txt");Message(ICON_WARNING,"VerseShelf","Ошибка статуса",1800);return;}
    launch(context);
}
static void action(int id){
    if(id==510){
        edit_id=id;snprintf(input,sizeof input,"%d",goal);
        OpenKeyboard("Цель на год в днях",input,3,0,keyboard_done);return;
    }
    if(context<0 || context>=library.count || id<500||id>508)return;
    Book *b=&library.books[context];Note n=notes[context];
    if(id==500){detail=context;draw();return;}
    if(id==508){Dialog(ICON_QUESTION,"Начать заново?","Открыть первую страницу и сбросить статус. Закладки и статистика сохранятся.","Начать","Отмена",reset_answer);return;}
    if(id>=505){
        edit_id=id;
        snprintf(input,sizeof input,"%s",id==505?b->title:id==506?b->author:n.collection);
        OpenKeyboard(id==505?"Название":id==506?"Автор":"Подборка",input,id==505?511:id==506?255:119,0,keyboard_done);
        return;
    }
    n.status=id==501?PLAN:id==502?PAUSED:id==503?FINISHED:0;
    n.queued=n.status==PLAN?time(NULL):0;save_note(n);
}
static imenu actions[]={
    {ITEM_ACTIVE,500,"О книге и прогрессе",NULL},{ITEM_ACTIVE,501,"В планы",NULL},
    {ITEM_ACTIVE,502,"Отложить",NULL},{ITEM_ACTIVE,503,"Прочитано",NULL},
    {ITEM_ACTIVE,504,"Статус из KOReader",NULL},{ITEM_ACTIVE,505,"Название",NULL},
    {ITEM_ACTIVE,506,"Автор",NULL},{ITEM_ACTIVE,507,"Подборка",NULL},
    {ITEM_ACTIVE,508,"Начать заново…",NULL},{0,0,NULL,NULL}};
static void activity(void){
    char s[200];time_t now=time(NULL);struct tm d=*localtime(&now);
    back_label("Назад");
    text(240,55,475,60,"Активность",titlefont,ink,ALIGN_LEFT);
    snprintf(s,sizeof s,"Дней чтения в %d году   %d / %d",1900+d.tm_year,ko.year_days,goal);
    text(55,170,668,58,s,regular,ink,ALIGN_LEFT);
    progress_bar(55,235,668,(ko.year_days*100+goal-1)/goal);
    choice(55,290,668,"Изменить цель",0);
    text(55,414,668,50,"Последние 28 дней",titlefont,ink,ALIGN_LEFT);
    for(int i=0;i<28;i++){
        int a=27-i,x=55+(i%7)*96,y=495+(i/7)*130;
        struct tm day=d;day.tm_mday-=a;day.tm_hour=12;mktime(&day);
        int filled=ko.daily[a]>0;
        snprintf(s,sizeof s,"%02d.%02d",day.tm_mday,day.tm_mon+1);
        choice(x,y,87,s,filled);
        snprintf(s,sizeof s,"%lld",ko.daily[a]/60);
        text(x,y+69,87,39,filled?s:"–",small,muted,ALIGN_CENTER);
    }
    text(55,1040,668,90,"Под датой — минуты чтения. Тёмным отмечены дни с чтением.",small,muted,ALIGN_LEFT);
}
static void book_info(int i){
    Book *b=&library.books[i];char s[768];
    back_label("Назад");
    text(510,55,176,60,"Действия",regular,ink,ALIGN_RIGHT);chevron(708,76,DOWNWARD);
    shelf_cover(0,i,55,140,187,294,0);
    text(273,140,445,145,b->title,titlefont,ink,ALIGN_LEFT);
    int th=TextRectHeight(X(445),b->title,ALIGN_LEFT|VALIGN_TOP);
    text(273,153+(th>H(145)?145:th*1200/height),445,110,*b->author?b->author:"Автор не указан",regular,muted,ALIGN_LEFT);
    int p=progress(b);
    snprintf(s,sizeof s,"%s",labels[states[i]]);
    if(p>=0)snprintf(s+strlen(s),sizeof(s)-strlen(s),"   ·   %d%%",p);
    if(b->page>0&&b->pages>0)snprintf(s+strlen(s),sizeof(s)-strlen(s),"   ·   %d из %d стр.",b->page,b->pages);
    text(55,465,668,58,s,regular,ink,ALIGN_LEFT);
    snprintf(s,sizeof s,"%s%s%s",b->series,*b->series&&*notes[i].collection?" · ":"",notes[i].collection);
    text(55,535,668,69,s,small,muted,ALIGN_LEFT);
    FILE *times=fopen(ROOT "times.tsv","r");
    if(times){
        char hex[8192],row[8260];
        for(size_t j=0;b->path[j];j++)snprintf(hex+2*j,3,"%02x",(unsigned char)b->path[j]);
        size_t len=strlen(hex);
        while(fgets(row,sizeof row,times)){
            if(!strncmp(row,hex,len)&&row[len]=='\t'){
                long long seconds=atoll(row+len+1);
                snprintf(s,sizeof s,"Время чтения  %lld ч %02lld мин",seconds/3600,seconds/60%60);
                text(55,610,668,45,s,small,ink,ALIGN_LEFT);break;
            }
        }
        fclose(times);
    }
    text(55,681,668,337,*b->description?b->description:"В метаданных пока нет аннотации.",regular,ink,ALIGN_LEFT);
    button(55,FOOT_Y,668,"Читать",1);
}
static void draw(void){
    width=ScreenWidth();height=ScreenHeight();top_inset=0;fonts();
    if(!regular||!small||!heading||!titlefont||!number||!tile_title||!tile_author){CloseApp();return;}
    SetClip(0,0,width,height);
    FillArea(0,0,width,height,bg);

    if(sleeping){draw_sleep();if(!capture_only)FullUpdate();return;}
    if(calendar){activity();FullUpdate();return;}
    if(detail>=0 && detail<library.count){book_info(detail);FullUpdate();return;}
    if(settings)text(55,51,610,70,"VerseShelf 0.6.0",titlefont,ink,ALIGN_LEFT);
    if(!sleeping)text(560,59,180,55,settings?"Закрыть":"Настройки",small,ink,ALIGN_CENTER);
    if(settings && !sleeping){
        int finished=0,opened=0;char s[512];
        for(int i=0;i<library.count;i++){finished+=states[i]==FINISHED;opened+=library.books[i].opened>0;}
        snprintf(s,sizeof(s),"Книг: %d%s\nОткрывались в KOReader: %d\nПрочитано в библиотеке: %d\nВсего: %lld мин · Дней чтения: %d",library.count,library.truncated?" (лимит)":"",opened,finished,ko.total_seconds/60,ko.read_days);
        text(55,180,660,200,s,regular,ink,ALIGN_LEFT);
        text(55,410,660,250,"Прогресс и время — из KOReader.\nДанные обновляются после сохранения.\nСерия включает сегодня или вчера.\nВремя учитывается по дню начала страницы.",regular,muted,ALIGN_LEFT);
        text(55,700,660,120,ko.stats_ready?"Источник статистики: KOReader\nДля свежих данных сохраните и закройте книгу.":"Данных KOReader пока нет.\nПолностью перезапустите KOReader,\nпрочитайте и закройте книгу.",regular,muted,ALIGN_LEFT);
        button(55,885,668,"Обновить библиотеку",1);
        button(55,FOOT_Y,668,"Закрыть приложение",0);
        FullUpdate();return;
    }
    if(library_view && !sleeping){
        back_label(group_active?"Группы":"Назад");
        const char *caption=group_active?group_label(group_key):group_mode==1?"Авторы":group_mode==2?"Серии":group_mode==3?"Подборки":"По книгам";
        text(230,55,280,54,caption,titlefont,ink,ALIGN_LEFT);chevron(530,76,DOWNWARD);
        control(55,132,668,CONTROL_H,CONTROL_R,0);
        char search_label[320];
        snprintf(search_label,sizeof(search_label),"Поиск: %s",query[0]?query:"книга, автор или серия");
        text(70,145,560,45,search_label,small,ink,ALIGN_LEFT);
        if(query[0])text(650,145,60,45,"×",regular,ink,ALIGN_CENTER);
        if(group_listing)text(55,220,230,42,"По алфавиту",small,muted,ALIGN_LEFT);
        else dropdown(55,244,sort_series?"Номер в серии":sort_name==2?"Недавние":sort_name?"Название":status_filter==PLAN?"По очереди":"Сначала новые");
        dropdown(313,193,labels[status_filter]);
        if(!group_listing)for(int i=0;i<3;i++)view_icon(526+68*i,i);
        draw_shelf();FullUpdate();return;
    }
    text(55,62,295,42,"СЕЙЧАС ЧИТАЮ",small,muted,ALIGN_LEFT);
    time_t now=time(NULL);struct tm tm=*localtime(&now);
    char clock[80];snprintf(clock,sizeof clock,"%02d:%02d   %d%%",tm.tm_hour,tm.tm_min,GetBatteryPower());
    text(336,62,205,42,clock,small,muted,ALIGN_CENTER);
    if(library.count){
        Book *b=&library.books[0];char info[160];int pct=progress(b);
        shelf_cover(0,0,55,130,275,415,0);
        text(360,140,365,132,b->title,titlefont,ink,ALIGN_LEFT);
        int th=TextRectHeight(X(365),b->title,ALIGN_LEFT|VALIGN_TOP);
        text(360,153+(th>H(132)?132:th*1200/height),365,85,b->author[0]?b->author:"Автор не указан",regular,muted,ALIGN_LEFT);
        if(pct<0)snprintf(info,sizeof(info),"Прогресс неизвестен");
        else snprintf(info,sizeof(info),"%d%% прочитано",pct);
        FILE *est=fopen(ROOT "estimate.txt","r");
        if(est){
            char path[4098];int mins,chapter;
            if(fscanf(est,"%d %d",&mins,&chapter)==2 && fgetc(est)=='\n' && fgets(path,sizeof path,est)){
                path[strcspn(path,"\n")]=0;
                if(!strcmp(path,b->path)&&mins>0){
                    char eta[150];snprintf(eta,sizeof eta,"Осталось ≈ %d ч %02d мин",mins/60,mins%60);
                    if(chapter>0)snprintf(eta+strlen(eta),sizeof(eta)-strlen(eta),"\nДо конца главы ≈ %d мин",chapter);
                    text(360,367,365,78,eta,small,muted,ALIGN_LEFT);
                }
            }
            fclose(est);
        }
        text(360,450,365,48,info,regular,ink,ALIGN_LEFT);
        progress_bar(360,515,365,pct);
        button(55,590,668,"Продолжить чтение",1);
    }else text(55,200,668,200,"Добавьте FB2/EPUB в библиотеку",regular,muted,ALIGN_LEFT);
    int rec=1;
    for(int i=1;i<library.count && rec<=2;i++)if(library.books[i].opened){
        choice(55+(rec-1)*343,696,325,library.books[i].title,0);rec++;
    }
    char done[48],today[48],streak[48];
    if(ko.progress_ready)snprintf(done,sizeof(done),"%d",ko.completed);else snprintf(done,sizeof(done),"—");
    if(ko.stats_ready){if(ko.has_pages)snprintf(today,sizeof(today),"%d стр.",ko.today_pages);else snprintf(today,sizeof(today),"%lld мин",ko.today_seconds/60);snprintf(streak,sizeof(streak),"%d",ko.streak);}
    else {snprintf(today,sizeof(today),"—");snprintf(streak,sizeof(streak),"—");}
    text(55,775,212,70,today,number,ink,ALIGN_CENTER);
    text(283,775,212,70,streak,number,ink,ALIGN_CENTER);
    text(511,775,212,70,done,number,ink,ALIGN_CENTER);
    text(55,855,212,44,"Сегодня",small,muted,ALIGN_CENTER);
    text(283,855,212,44,"Дней подряд",small,muted,ALIGN_CENTER);
    text(511,855,212,44,"Прочитано",small,muted,ALIGN_CENTER);
    char total[128];
    if(ko.stats_ready){
        snprintf(total,sizeof total,"%lld ч %02lld мин   ·   Календарь",ko.total_seconds/3600,ko.total_seconds/60%60);
        long long peak=1;
        for(int i=0;i<7;i++)if(ko.daily[i]>peak)peak=ko.daily[i];
        for(int i=0;i<7;i++){
            int h=3+(int)(60.0*ko.daily[6-i]/peak);
            area(55+i*37,995-h,29,h,h==3?rule:ink);
        }
    }else snprintf(total,sizeof total,"Календарь чтения");
    text(306,949,382,50,total,small,ink,ALIGN_RIGHT);chevron(711,966,RIGHTWARD);
    has_yaknigi=access(YA_PLUGIN,R_OK)==0;
    button(55,FOOT_Y,has_yaknigi?325:668,"Библиотека",0);
    if(has_yaknigi)button(398,FOOT_Y,325,"Яндекс Книги",0);
    if(!capture_only)FullUpdate();
}
static void le32(unsigned char *p,unsigned v){for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static int write_sleep_bitmap(const char *path,const ibitmap *image){
    if(!image || (image->depth!=8 && image->depth!=4))return -1;
    unsigned stride=(image->width+3)&~3u,size=stride*image->height;
    unsigned char header[1078]={0};header[0]='B';header[1]='M';
    le32(header+2,1078+size);le32(header+10,1078);le32(header+14,40);
    le32(header+18,image->width);le32(header+22,image->height);
    header[26]=1;header[28]=8;le32(header+34,size);le32(header+46,256);
    for(int i=0;i<256;i++){header[54+i*4]=i;header[55+i*4]=i;header[56+i*4]=i;}
    FILE *f=fopen(path,"wb");if(!f)return -1;
    int ok=fwrite(header,1,sizeof(header),f)==sizeof(header);
    unsigned char *row=calloc(1,stride);if(!row){fclose(f);return -1;}
    for(int y=image->height-1;y>=0 && ok;y--){
        const unsigned char *source=image->data+y*image->scanline;
        for(int x=0;x<image->width;x++)row[x]=image->depth==8?source[x]:((x&1)?source[x/2]&15:source[x/2]>>4)*17;
        ok=fwrite(row,1,stride,f)==stride;
    }
    free(row);if(fclose(f))ok=0;return ok?0:-1;
}
static void refresh(void){
    if(load_library(&library,"/mnt/ext1/system/explorer-3/explorer-3.db")){
        scan_books(&library,"/mnt/ext1/Books");scan_books(&library,"/mnt/ext2/Books");
    }
    FILE *diag=fopen("/mnt/ext1/system/verseshelf/display.log","w");
    if(diag){icanvas *c=GetCanvas();fprintf(diag,"screen=%dx%d orientation=%d panel=%d canvas=%dx%d clip=%d,%d,%d,%d\n",ScreenWidth(),ScreenHeight(),GetOrientation(),GetPanelType(),c?c->width:0,c?c->height:0,c?c->clipx1:0,c?c->clipy1:0,c?c->clipx2:0,c?c->clipy2:0);fclose(diag);}
    ko_load(&library,&ko,"/mnt/ext1/system/verseshelf/progress.tsv","/mnt/ext1/system/verseshelf/statistics.tsv",time(NULL));
    metadata_load(&library,"/mnt/ext1/system/verseshelf/metadata.tsv");
    metadata_request(&library,"/mnt/ext1/system/verseshelf/metadata-request.tsv");
    ko_select_current(&library,"/mnt/ext1/system/verseshelf/current.txt");
    load_personal();if(detail>=library.count)detail=-1;
    rebuild_shelf();position(offset);
    /* Refresh covers after reader/cache updates even if paths stayed the same. */
    for(int i=0;i<10;i++){free(covers[i].bitmap);memset(&covers[i],0,sizeof(covers[i]));}
    if(access("/mnt/ext1/system/verseshelf/enable-firmware-sleep",F_OK)){draw();return;}
    int previous_sleep=sleeping;
    capture_only=1;sleeping=1;draw();
    mkdir("/mnt/ext1/system/resources",0777);mkdir("/mnt/ext1/system/resources/Line",0777);
    ibitmap *snapshot=BitmapFromScreen(0,0,width,height);
    if(snapshot){
        const char *targets[]={"/mnt/ext1/system/resources/Line/taskmgr_lock_background.bmp","/mnt/ext1/system/logo/bookcover"};
        for(int i=0;i<2;i++){
            char tmp[512];snprintf(tmp,sizeof(tmp),"%s.tmp",targets[i]);
            if(!write_sleep_bitmap(tmp,snapshot))rename(tmp,targets[i]);
        }
        free(snapshot);
    }
    capture_only=0;sleeping=previous_sleep;draw();
}
static void launch(int i){
    if(i<0 || i>=library.count)return;
    if(access(library.books[i].path,R_OK)){Message(ICON_WARNING,"VerseShelf","Файл недоступен",2000);return;}
    const char *reader="/mnt/ext1/applications/koreader.app";
    if(access(reader,X_OK)){Message(ICON_WARNING,"VerseShelf","KOReader не найден в applications",3000);return;}
    int task=0;
    int handoff=ko_running_request(library.books[i].path,"/tmp/koreader.pid","/proc","/tmp/.koreader.open",&task);
    if(handoff<0){Message(ICON_WARNING,"VerseShelf","Не удалось передать книгу KOReader",3000);return;}
    returning_home=1;
    if(handoff>0){
        if(SetActiveTask(task,0)<0){
            returning_home=0;unlink("/tmp/.koreader.open");
            Message(ICON_WARNING,"VerseShelf","Не удалось переключиться в KOReader",2500);
        }
        return;
    }
    const char *args[]={library.books[i].path};
    if(OpenTask(reader,1,args,TASK_MAKEACTIVE)<0){
        returning_home=0;Message(ICON_WARNING,"VerseShelf","Не удалось запустить KOReader",3000);
    }
}
static void open_yaknigi(void){
    const char *reader="/mnt/ext1/applications/koreader.app";
    if(access(reader,X_OK)||access(YA_PLUGIN,R_OK)){
        Message(ICON_WARNING,"VerseShelf","Проверьте установку KOReader и Яндекс Книг",3000);return;
    }
    char stamp[32];snprintf(stamp,sizeof stamp,"%lld",(long long)time(NULL));
    if(!ko_write_request(YA_REQUEST,stamp)){
        Message(ICON_WARNING,"VerseShelf","Не удалось передать запрос",3000);return;
    }
    int task=ko_task("/tmp/koreader.pid","/proc");
    if(task && SetActiveTask(task,0)>=0)return;
    if(OpenTask(reader,0,NULL,TASK_MAKEACTIVE)<0){
        unlink(YA_REQUEST);Message(ICON_WARNING,"VerseShelf","Не удалось открыть KOReader",3000);
    }
}
static void resume_book(void){if(library.count)launch(0);}
static int inside(int px,int py,int x,int y,int w,int h){return px>=X(x)&&px<X(x+w)&&py>=Y(y)&&py<Y(y+h);}
static void back(void){
    if(calendar)calendar=0;
    else if(detail>=0)detail=-1;
    else if(settings)settings=0;
    else if(group_active){group_active=0;rebuild_shelf();position(old_offset);}
    else if(library_view)library_view=0;
    else {CloseApp();return;}
    draw();
}
static int cell(int x,int y){
    if(!inside(x,y,SHELF_X,LIST_TOP,SHELF_WIDTH,LIST_H))return -1;
    int c=columns(),r=0,col=0;
    while(r+1<visible()/c && y>=Y(LIST_TOP+(r+1)*row_height()))r++;
    while(col+1<c && x>=X(SHELF_X+(col+1)*(SHELF_WIDTH/c)))col++;
    int pos=offset+r*c+col;return pos<shelf_count?pos:-1;
}
static void home_screen(void){
    returning_home=library_view=calendar=settings=group_active=0;
    detail=-1;
    touch_active=list_touch=0;
}
static int handler(int type,int x,int y){
    static int home_pressed;
    if(x==IV_KEY_HOME){
        if(type==EVT_KEYPRESS)home_pressed=1;
        if(type==EVT_KEYREPEAT)home_pressed=0;
        if(type==EVT_KEYRELEASE && home_pressed){
            home_pressed=0;
            if(!y){home_screen();draw();}
            return 0;
        }
    }
    if(type==EVT_INIT){SetPanelType(PANEL_DISABLED);SetOrientation(0);}
    if(type==EVT_ORIENTATION){SetOrientation(0);draw();}
    if(type==EVT_HIDE && get_keylock()){sleeping=1;draw();}
    if(type==EVT_BACKGROUND || type==EVT_HIDE){
        home_pressed=touch_active=list_touch=0;
        ClearTimer(refresh);ClearTimer(resume_book);
    }
    /* InkView may restore a cached frame and send only FOREGROUND. Never
       interpret the release that brought us back as a tap on the shelf. */
    if(type==EVT_SHOW || type==EVT_ACTIVATE || type==EVT_FOREGROUND){
        touch_active=list_touch=0;
        if(returning_home)home_screen();
        int waking=sleeping;sleeping=0;
        if(waking)SetWeakTimer("verseshelf-wake-reader",resume_book,300);
        SetWeakTimer("verseshelf-refresh",refresh,80);
    }
    int shelf_open=library_view&&!calendar&&!settings&&detail<0;
    if(type==EVT_KEYPRESS){
        if(x==IV_KEY_BACK)back();
        else if(x==IV_KEY_OK&&!settings&&!calendar){
            if(shelf_open&&group_listing)open_group(offset);
            else launch(detail>=0?detail:shelf_open?shelf_index(offset):0);
        }else if(shelf_open&&(x==IV_KEY_NEXT||x==IV_KEY_PREV))
            scroll_shelf((x==IV_KEY_NEXT?1:-1)*visible()/columns());
    }
    if(type==EVT_POINTERDOWN){
        touch_active=1;held=0;touch_x=x;touch_y=y;list_touch=shelf_open&&inside(x,y,40,LIST_TOP,720,LIST_H);
    }
    if(type==EVT_POINTERCANCEL){touch_active=list_touch=0;held=1;}
    if(type==EVT_POINTERLONG && list_touch&&!held&&!group_listing&&shelf_open){
        context=shelf_index(cell(touch_x,touch_y));
        if(context>=0){held=1;list_touch=0;OpenMenu(actions,500,X(90),Y(165),action);}
    }
    if(type==EVT_POINTERUP){
        if(!touch_active)return 0;
        touch_active=0;
        if(held){held=0;return 0;}
        if(list_touch&&shelf_open){
            list_touch=0;int dx=x-touch_x,dy=y-touch_y;
            if(touch_x>=X(721)){
                position((y-Y(LIST_TOP))*scroll_limit()/max(1,H(LIST_H)));
                draw_shelf();update_shelf();return 0;
            }
            if(abs(dy)>max(24,H(45))&&abs(dy)>abs(dx)){
                int rows=max(1,abs(dy)/max(1,H(row_height())));
                scroll_shelf(dy<0?rows:-rows);return 0;
            }
            int pos=cell(x,y);
            if(abs(dx)>24||abs(dy)>24||pos<0||pos!=cell(touch_x,touch_y))return 0;
            if(group_listing)open_group(pos);else launch(shelf_index(pos));
            return 0;
        }
        if(abs(x-touch_x)>max(24,X(35))||abs(y-touch_y)>max(24,H(35)))return 0;
        if(calendar||detail>=0){
            if(inside(x,y,40,25,185,99))back();
            else if(calendar && inside(x,y,55,280,668,87))action(510);
            else if(detail>=0 && inside(x,y,510,25,230,99)){context=detail;OpenMenu(actions,500,X(90),Y(165),action);}
            else if(detail>=0 && inside(x,y,55,FOOT_Y,668,ACTION_H))launch(detail);
        }else if(inside(x,y,560,40,180,90)){settings=!settings;draw();}
        else if(settings){
            if(inside(x,y,55,885,668,ACTION_H))SetWeakTimer("verseshelf-refresh",refresh,10);
            else if(inside(x,y,55,FOOT_Y,668,ACTION_H))CloseApp();
        }else if(library_view){
            if(inside(x,y,45,40,180,85))back();
            else if(inside(x,y,230,40,320,85))OpenMenu(grouping_menu,400+group_mode,X(230),Y(120),menu_done);
            else if(inside(x,y,55,130,668,70)){
                if(query[0]&&x>=X(640)){query[0]=0;search_done(query);}
                else {strcpy(keyboard_query,query);OpenKeyboard("Книга, автор, серия или подборка",keyboard_query,sizeof(keyboard_query)-1,0,search_done);}
            }else if(inside(x,y,55,202,244,76)&&!group_listing)
                OpenMenu(group_mode==2&&group_active?series_sort_menu:sort_menu,sort_series?102:sort_name==2?103:100+sort_name,X(55),Y(270),menu_done);
            else if(inside(x,y,313,202,193,76))OpenMenu(status_menu,200+status_filter,X(290),Y(270),menu_done);
            else if(!group_listing&&inside(x,y,522,202,206,76)){
                tiles=x<X(590)?0:x<X(658)?1:2;position(offset);draw();
            }else if(inside(x,y,550,1110,190,90))scroll_shelf((x<X(645)?-1:1)*visible()/columns());
        }else if(inside(x,y,55,130,668,415)||inside(x,y,55,590,668,ACTION_H))launch(0);
        else if(inside(x,y,55,696,668,60)){
            int target=x<X(393)?1:2;
            for(int i=1;i<library.count;i++)if(library.books[i].opened&&!--target){launch(i);break;}
        }else if(inside(x,y,55,770,668,240)){calendar=1;draw();}
        else if(has_yaknigi&&inside(x,y,398,FOOT_Y,325,ACTION_H))open_yaknigi();
        else if(inside(x,y,55,FOOT_Y,has_yaknigi?325:668,ACTION_H)){library_view=1;rebuild_shelf();position(offset);draw();}
    }
    if((type==EVT_HIDE||type==EVT_EXIT)&&db){
        pref(db,"view",tiles);
        if(!group_mode&&!status_filter&&!query[0]&&!sort_name)pref(db,"offset",offset);
    }
    if(type==EVT_EXIT){
        ClearTimer(refresh);ClearTimer(resume_book);for(int i=0;i<10;i++)free(covers[i].bitmap);
        if(regular){CloseFont(regular);CloseFont(small);CloseFont(heading);CloseFont(titlefont);CloseFont(number);CloseFont(tile_title);CloseFont(tile_author);}
        sqlite3_close(db);db=NULL;
    }
    return 0;
}
int main(void){InkViewMain(handler);return 0;}

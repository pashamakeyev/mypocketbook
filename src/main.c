#include <inkview.h>
#include <sys/stat.h>
#include "library.h"
#include "koreader.h"
#include "metadata.h"
#include <ctype.h>
static KoState ko;
enum { LIST_TOP=340, LIST_H=780 };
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
static ifont *regular, *small, *heading, *titlefont, *number;
static int fontsize;
static const int bg=0xffffff, panel=0xffffff, ink=0x111111, muted=0x444444, rule=0x999999;
typedef struct {char path[4096];int w,h;ibitmap *bitmap;} Cover;
static Cover covers[6];
static int X(int v){return v*width/784;}
/* Leave room below the firmware status/task controls. */
static int top_inset, touch_x, touch_y, list_touch;
static int Y(int v){return top_inset+v*(height-top_inset)/1200;}
static int H(int v){return v*(height-top_inset)/1200;}
static int shelf[1000], shelf_count, scroll_updates;
static int library_button_y(void){return 1070-(36000+(height-top_inset)/2)/(height-top_inset);}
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
static const char *group_label(const char *key){return *key?key:group_mode==1?"Автор не указан":"Без серии";}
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
        if(status_filter==1 && !b->completed)continue;
        if(status_filter==2 && b->completed)continue;
        if(!contains(b->title,query) && !contains(b->author,query) && !contains(b->authors,query) && !contains(b->series,query))continue;
        if(group_mode){
            int member=0;
            if(group_mode==2){if(group_listing)add_group(b->series);else member=!namecmp(b->series,group_key);}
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
    SetFont(f,color);DrawTextRect(X(x),Y(y),X(w),H(h),s,align|VALIGN_TOP);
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
static void choice(int x,int y,int w,const char *label,int active){
    if(active)area(x,y,w,60,ink);
    else DrawRect(X(x),Y(y),X(w),H(60),muted);
    text(x+6,y+14,w-12,40,label,small,active?panel:ink,ALIGN_CENTER);
}
static void view_icon(int x,int grid,int active){
    int fg=active?panel:ink;
    choice(x,255,66,"",active);
    if(grid){for(int row=0;row<2;row++)for(int col=0;col<2;col++)
        area(x+16+20*col,269+18*row,14,12,fg);
    }else{for(int row=0;row<3;row++){
        area(x+13,269+13*row,6,5,fg);area(x+24,269+13*row,28,5,fg);
    }}
}
static void update_shelf(void){
    /* Periodic full refresh clears e-ink ghosting; other scrolls touch only the list. */
    if(++scroll_updates%6==0)FullUpdate();
    else PartialUpdate(X(40),Y(LIST_TOP),X(710),H(LIST_H));
}
static ifont *openfont(const char *name,int size){
    ifont *f=OpenFont(name,size,1);
    if(!f)f=OpenFont("DejaVuSans",size,1);
    return f;
}
static void fonts(void){
    int size=max(17,S(27));if(size==fontsize)return;
    if(regular){CloseFont(regular);CloseFont(small);CloseFont(heading);CloseFont(titlefont);CloseFont(number);}
    regular=openfont("DejaVuSans",size);small=openfont("DejaVuSans",max(14,S(23)));
    heading=openfont("DejaVuSans-Bold",max(27,S(48)));
    titlefont=openfont("DejaVuSans-Bold",max(19,S(30)));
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
    roundrect(x,y,w,h,30,rule);
    if(c->bitmap) {
        /* Center-cropped at the target aspect ratio, without distorting the cover. */
        SetClip(X(x),Y(y),X(w),H(h));
        DrawBitmap(X(x)+(X(w)-c->bitmap->width)/2,Y(y)+(H(h)-c->bitmap->height)/2,c->bitmap);
        SetClip(0,0,width,height);
        int r=S(30),xx=X(x),yy=Y(y),ww=X(w),hh=H(h);
        for(int i=0;i<r;i++){int d=r-i-1,dx=0;while((dx+1)*(dx+1)+d*d<=r*r)dx++;
            int cut=r-dx;
            FillArea(xx,yy+i,cut,1,panel);FillArea(xx+ww-cut,yy+i,cut,1,panel);
            FillArea(xx,yy+hh-1-i,cut,1,panel);FillArea(xx+ww-cut,yy+hh-1-i,cut,1,panel);
        }
    } else {
        text(x+15,y+30,w-30,h-60,b->title,small,ink,ALIGN_CENTER);
    }

}

static int visible(void){return tiles && !group_listing?4:7;}
static int row_height(void){return tiles && !group_listing?385:110;}
static int scroll_limit(void){
    int n=shelf_count-visible();if(n<0)n=0;
    return tiles && !group_listing?((n+1)/2)*2:n;
}
static void draw_shelf(void){
    area(40,LIST_TOP,710,LIST_H,panel);
    for(int row=0;row<visible();row++){
        if(group_listing){
            int g=offset+row;if(g>=group_count)break;int y=LIST_TOP+row*110;char count[80];
            text(55,y+8,600,58,group_label(groups[g].key),regular,ink,ALIGN_LEFT);
            snprintf(count,sizeof(count),"Книг: %d",groups[g].count);text(55,y+67,600,32,count,small,muted,ALIGN_LEFT);
            text(665,y+30,45,50,"›",regular,ink,ALIGN_CENTER);area(55,y+108,650,1,rule);continue;
        }
        int i=shelf_index(offset+row);if(i<0)break;
        Book *b=&library.books[i];char detail[512];
        if(tiles){
            int x=55+(row%2)*345,y=LIST_TOP+(row/2)*385;
            DrawRect(X(x),Y(y),X(310),H(374),muted);
            cover(row+1,i,x+65,y+8,180,260);
            text(x+12,y+280,286,54,b->title,small,ink,ALIGN_CENTER);
            text(x+12,y+340,286,28,b->author,small,muted,ALIGN_CENTER);
        }else{
            int y=LIST_TOP+row*110;
            text(55,y+6,650,58,b->title,regular,ink,ALIGN_LEFT);
            if(group_mode==2 && group_active && b->series_number_known)snprintf(detail,sizeof(detail),"№ %.8g · %s%s",b->series_index,b->author,b->completed?" · Прочитано":"");
            else snprintf(detail,sizeof(detail),"%s%s",b->author,b->completed?" · Прочитано":"");
            text(55,y+66,650,34,detail,small,muted,ALIGN_LEFT);
            area(55,y+108,650,1,rule);
        }
    }
    if(!shelf_count)text(55,490,650,100,"Книги не найдены",regular,muted,ALIGN_LEFT);
    if(shelf_count>visible()){
        int thumb=max(40,LIST_H*visible()/shelf_count),limit=scroll_limit();
        area(736,LIST_TOP,6,LIST_H,rule);
        area(731,LIST_TOP+(LIST_H-thumb)*offset/limit,14,thumb,ink);
    }
}
static void scroll_shelf(int rows){
    int next=offset+rows*(tiles && !group_listing?2:1),limit=scroll_limit();
    if(next<0)next=0;if(next>limit)next=limit;
    if(next==offset)return;
    offset=next;selected=shelf_index(offset);draw_shelf();
    update_shelf();
}
static void draw(void);
static void open_group(int index){
    if(index<0 || index>=group_count)return;
    snprintf(group_key,sizeof(group_key),"%s",groups[index].key);group_active=1;sort_series=group_mode==2;
    offset=0;rebuild_shelf();selected=shelf_index(0);draw();
}
static void menu_done(int id){
    if(id>=400 && id<=402){group_mode=id-400;group_active=0;group_key[0]=0;offset=0;sort_series=0;rebuild_shelf();selected=shelf_index(0);draw();return;}
    if(id>=100 && id<=102)sort_series=id==102;
    if(id==100 || id==101)sort_name=id-100;
    else if(id==102)sort_name=1;
    else if(id>=200 && id<=202)status_filter=id-200;
    else if(id==300 || id==301)tiles=id-300;
    else return;
    offset=0;rebuild_shelf();selected=shelf_index(0);draw();
}
static imenu sort_menu[]={{ITEM_ACTIVE,100,"Дата добавления",NULL},{ITEM_ACTIVE,101,"Название",NULL},{0,0,NULL,NULL}};
static imenu grouping_menu[]={{ITEM_ACTIVE,400,"Все книги",NULL},{ITEM_ACTIVE,401,"По авторам",NULL},{ITEM_ACTIVE,402,"По сериям",NULL},{0,0,NULL,NULL}};
static imenu series_sort_menu[]={{ITEM_ACTIVE,102,"Номер в серии",NULL},{ITEM_ACTIVE,100,"Дата добавления",NULL},{ITEM_ACTIVE,101,"Название",NULL},{0,0,NULL,NULL}};
static imenu status_menu[]={{ITEM_ACTIVE,200,"Все книги",NULL},{ITEM_ACTIVE,201,"Прочитаны",NULL},{ITEM_ACTIVE,202,"Не прочитаны",NULL},{0,0,NULL,NULL}};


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
    roundrect(55,680,668,10,4,rule);if(pct>0)roundrect(55,680,max(8,668*pct/100),10,4,ink);
    text(55,790,650,42,"СТАТИСТИКА ЧТЕНИЯ",small,muted,ALIGN_LEFT);
    char today[48],streak[48],done[48];
    if(ko.stats_ready){snprintf(today,sizeof(today),"%lld мин",ko.today_seconds/60);snprintf(streak,sizeof(streak),"%d",ko.streak);}
    else {snprintf(today,sizeof(today),"—");snprintf(streak,sizeof(streak),"—");}
    if(ko.progress_ready)snprintf(done,sizeof(done),"%d",ko.completed);else snprintf(done,sizeof(done),"—");
    text(55,870,212,70,today,number,ink,ALIGN_CENTER);text(283,870,212,70,streak,number,ink,ALIGN_CENTER);text(511,870,212,70,done,number,ink,ALIGN_CENTER);
    text(55,955,212,44,"Сегодня",small,muted,ALIGN_CENTER);text(283,955,212,44,"Серия дней",small,muted,ALIGN_CENTER);text(511,955,212,44,"Прочитано",small,muted,ALIGN_CENTER);
    if(ko.stats_ready)snprintf(info,sizeof(info),"Всего %lld мин чтения",ko.total_seconds/60);else snprintf(info,sizeof(info),"Статистика пока недоступна");
    text(55,1060,650,55,info,regular,muted,ALIGN_CENTER);
}
static void draw(void){
    width=ScreenWidth();height=ScreenHeight();top_inset=0;fonts();
    if(!regular||!small||!heading||!titlefont||!number){CloseApp();return;}
    SetClip(0,0,width,height);
    FillArea(0,0,width,height,bg);

    if(sleeping){draw_sleep();if(!capture_only)FullUpdate();return;}
    if(settings)text(55,51,610,70,"Данные и настройки",heading,ink,ALIGN_LEFT);
    if(!sleeping)text(560,59,180,55,settings?"Закрыть":"Настройки",small,ink,ALIGN_CENTER);
    if(settings && !sleeping){
        int finished=0,opened=0;char s[512];
        for(int i=0;i<library.count;i++){finished+=library.books[i].completed;opened+=library.books[i].opened>0;}
        snprintf(s,sizeof(s),"Книг: %d%s\nОткрывались в KOReader: %d\nПрочитано в KOReader: %d\nВсего: %lld мин · Дней чтения: %d",library.count,library.truncated?" (лимит)":"",opened,finished,ko.total_seconds/60,ko.read_days);
        text(55,180,660,200,s,regular,ink,ALIGN_LEFT);
        text(55,410,660,250,"Прогресс и время — из KOReader.\nДанные обновляются после сохранения.\nСерия включает сегодня или вчера.\nВремя учитывается по дню начала страницы.",regular,muted,ALIGN_LEFT);
        text(55,700,660,120,ko.stats_ready?"Источник статистики: KOReader\nДля свежих данных сохраните и закройте книгу.":"Данных KOReader пока нет.\nПолностью перезапустите KOReader,\nпрочитайте и закройте книгу.",regular,muted,ALIGN_LEFT);
        roundrect(55,885,668,65,32,ink);text(65,896,648,48,"Обновить библиотеку",regular,panel,ALIGN_CENTER);
        text(55,1020,668,55,"Закрыть приложение",regular,muted,ALIGN_CENTER);
        FullUpdate();return;
    }
    if(library_view && !sleeping){
        text(55,60,170,55,group_active?"‹ Группы":"‹ Назад",regular,ink,ALIGN_LEFT);
        const char *caption=group_mode==0?"Библиотека ▾":group_active?group_label(group_key):group_mode==1?"Авторы ▾":"Серии ▾";
        text(230,55,320,70,caption,titlefont,ink,ALIGN_LEFT);
        DrawRect(X(55),Y(132),X(668),H(65),ink);
        char search_label[320];
        snprintf(search_label,sizeof(search_label),"Поиск: %s",query[0]?query:"книга, автор или серия");
        text(70,145,560,45,search_label,small,ink,ALIGN_LEFT);
        if(query[0])text(650,145,60,45,"×",regular,ink,ALIGN_CENTER);
        text(55,214,270,35,"Сортировка",small,muted,ALIGN_LEFT);
        text(350,214,210,35,"Статус",small,muted,ALIGN_LEFT);
        if(!group_listing)text(580,214,145,35,"Вид",small,muted,ALIGN_LEFT);
        if(group_listing)text(55,269,280,40,"По алфавиту",small,muted,ALIGN_LEFT);
        else choice(55,255,280,sort_series?"Номер в серии ▾":sort_name?"Название ▾":"Добавлены ▾",0);
        choice(350,255,215,status_filter==0?"Все ▾":status_filter==1?"Прочитаны ▾":"Не прочитаны ▾",0);
        if(!group_listing){view_icon(580,0,!tiles);view_icon(659,1,tiles);}
        draw_shelf();FullUpdate();return;
    }
    text(55,62,600,42,"СЕЙЧАС ЧИТАЮ",small,muted,ALIGN_LEFT);
    if(library.count){
        Book *b=&library.books[0];char info[160];int pct=progress(b);
        cover(0,0,55,130,275,415);
        text(360,140,365,180,b->title,titlefont,ink,ALIGN_LEFT);
        text(360,335,365,100,b->author[0]?b->author:"Автор не указан",regular,muted,ALIGN_LEFT);
        if(pct<0)snprintf(info,sizeof(info),"Прогресс неизвестен");
        else snprintf(info,sizeof(info),"%d%% прочитано",pct);
        text(360,450,365,48,info,regular,ink,ALIGN_LEFT);
        roundrect(360,515,365,10,5,rule);
        if(pct>0)roundrect(360,515,max(10,365*pct/100),10,5,muted);
        if(!sleeping)roundrect(55,590,668,85,25,ink);
        if(!sleeping)text(65,612,648,50,"Продолжить чтение",regular,panel,ALIGN_CENTER);
    }else text(55,200,668,200,"Добавьте FB2/EPUB в библиотеку",regular,muted,ALIGN_LEFT);
    area(55,724,668,2,rule);
    char done[48],today[48],streak[48];
    if(ko.progress_ready)snprintf(done,sizeof(done),"%d",ko.completed);else snprintf(done,sizeof(done),"—");
    if(ko.stats_ready){snprintf(today,sizeof(today),"%lld мин",ko.today_seconds/60);snprintf(streak,sizeof(streak),"%d",ko.streak);}
    else {snprintf(today,sizeof(today),"—");snprintf(streak,sizeof(streak),"—");}
    text(55,775,212,70,today,number,ink,ALIGN_CENTER);
    text(283,775,212,70,streak,number,ink,ALIGN_CENTER);
    text(511,775,212,70,done,number,ink,ALIGN_CENTER);
    text(55,855,212,44,"Сегодня",small,muted,ALIGN_CENTER);
    text(283,855,212,44,"Серия дней",small,muted,ALIGN_CENTER);
    text(511,855,212,44,"Прочитано",small,muted,ALIGN_CENTER);
    char total[128];
    if(ko.stats_ready)snprintf(total,sizeof(total),"Всего %lld мин · Дней чтения: %d",ko.total_seconds/60,ko.read_days);
    else snprintf(total,sizeof(total),"Статистика появится после чтения в KOReader");
    text(55,965,668,60,total,small,muted,ALIGN_CENTER);
    if(!sleeping)roundrect(55,library_button_y(),668,80,25,ink);
    if(!sleeping)text(65,library_button_y()+20,648,50,"Библиотека",regular,panel,ALIGN_CENTER);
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
    if(selected>=library.count)selected=0;
    rebuild_shelf();
    /* Refresh covers after reader/cache updates even if paths stayed the same. */
    for(int i=0;i<6;i++){free(covers[i].bitmap);memset(&covers[i],0,sizeof(covers[i]));}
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
    if(handoff>0){SetActiveTask(task,0);return;}
    const char *args[]={library.books[i].path};
    if(OpenTask(reader,1,args,TASK_MAKEACTIVE)<0)Message(ICON_WARNING,"VerseShelf","Не удалось запустить KOReader",3000);
}
static void resume_book(void){if(library.count)launch(0);}
static int inside(int px,int py,int x,int y,int w,int h){return px>=X(x)&&px<X(x+w)&&py>=Y(y)&&py<Y(y+h);}
static int handler(int type,int p1,int p2){
    if(type==EVT_INIT){SetPanelType(PANEL_DISABLED);SetOrientation(0);}
    if(type==EVT_ORIENTATION){SetOrientation(0);draw();}
    if(type==EVT_HIDE && get_keylock()){sleeping=1;draw();}
    if(type==EVT_SHOW || type==EVT_ACTIVATE){
        int waking=sleeping;sleeping=0;
        if(waking)SetWeakTimer("verseshelf-wake-reader",resume_book,300);
        /* Leave firmware's show handler before reading SQLite/extracting covers. */
        SetWeakTimer("verseshelf-refresh",refresh,80);
    }
    if(type==EVT_KEYPRESS){
        if(p1==IV_KEY_BACK){if(settings){settings=0;draw();}else if(library_view){if(group_active){group_active=0;offset=0;rebuild_shelf();}else library_view=0;draw();}else CloseApp();}
        else if(p1==IV_KEY_OK && !settings){if(library_view && group_listing)open_group(offset);else launch(library_view?selected:0);}
        else if(!settings && library_view && library.count && (p1==IV_KEY_NEXT || p1==IV_KEY_PREV)){
            scroll_shelf(p1==IV_KEY_NEXT?(tiles && !group_listing?2:7):-(tiles && !group_listing?2:7));
        }
    }
    if(type==EVT_POINTERDOWN){
        list_touch=!settings && library_view && inside(p1,p2,40,LIST_TOP,710,LIST_H);
        touch_x=p1;touch_y=p2;
    }
    if(type==EVT_POINTERUP){
        if(list_touch && touch_x>=X(720)){
            list_touch=0;
            int n=(p2-Y(LIST_TOP))*scroll_limit()/max(1,H(LIST_H));
            if(n<0)n=0;if(n>scroll_limit())n=scroll_limit();
            offset=tiles && !group_listing?(n/2)*2:n;selected=shelf_index(offset);
            draw_shelf();update_shelf();return 0;
        }
        if(list_touch){
            int dx=p1-touch_x,dy=p2-touch_y;
            list_touch=0;
            if(abs(dy)>max(24,H(45)) && abs(dy)>abs(dx)){
                int rows=max(1,abs(dy)/max(1,H(row_height())));
                scroll_shelf(dy<0?rows:-rows);return 0;
            }
            if(abs(dx)>24 || abs(dy)>24)return 0;
        }
        if(inside(p1,p2,560,40,180,90)){settings=!settings;draw();}
        else if(settings){
            if(inside(p1,p2,55,885,668,65))SetWeakTimer("verseshelf-refresh",refresh,10);
            else if(inside(p1,p2,55,1005,668,90))CloseApp();
        } else if(library_view){
            if(inside(p1,p2,55,40,170,85)){
                if(group_active){group_active=0;offset=0;rebuild_shelf();}else library_view=0;draw();
            }else if(inside(p1,p2,230,40,320,85)){
                OpenMenu(grouping_menu,400+group_mode,X(230),Y(120),menu_done);
            }
            else if(inside(p1,p2,55,130,668,70)){
                if(query[0] && p1>=X(640)){query[0]=0;search_done(query);}
                else {snprintf(keyboard_query,sizeof(keyboard_query),"%s",query);OpenKeyboard("Название или автор",keyboard_query,sizeof(keyboard_query)-1,0,search_done);}
            }else if(inside(p1,p2,55,250,280,70)){
                if(!group_listing)OpenMenu(group_mode==2 && group_active?series_sort_menu:sort_menu,sort_series?102:100+sort_name,X(55),Y(320),menu_done);
            }else if(inside(p1,p2,350,250,215,70)){
                OpenMenu(status_menu,200+status_filter,X(350),Y(320),menu_done);
            }else if(inside(p1,p2,580,250,145,70)){
                if(!group_listing){tiles=p1>=X(650);offset=0;selected=shelf_index(0);draw();}
            }else if(inside(p1,p2,720,LIST_TOP,35,LIST_H)){
                int n=(p2-Y(LIST_TOP))*scroll_limit()/max(1,H(LIST_H));
                offset=tiles && !group_listing?(n/2)*2:n;draw_shelf();update_shelf();
            }else if(inside(p1,p2,55,LIST_TOP,660,770)){
                int row=(p2-Y(LIST_TOP))/max(1,H(row_height()));
                if(group_listing)open_group(offset+row);
                else {if(tiles)row=row*2+(p1>=X(390));launch(shelf_index(offset+row));}
            }
        } else if(inside(p1,p2,55,130,275,415)||inside(p1,p2,55,590,668,85))launch(0);
        else if(inside(p1,p2,55,library_button_y(),668,80)){
            library_view=1;offset=0;rebuild_shelf();selected=shelf_index(0);draw();
        }
    }

    if(type==EVT_EXIT){
        ClearTimer(refresh);ClearTimer(resume_book);for(int i=0;i<6;i++){free(covers[i].bitmap);covers[i].bitmap=NULL;}
        if(regular){CloseFont(regular);CloseFont(small);CloseFont(heading);CloseFont(titlefont);CloseFont(number);regular=NULL;}
    }
    return 0;
}
int main(void){InkViewMain(handler);return 0;}

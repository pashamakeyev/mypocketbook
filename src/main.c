#include <inkview.h>
#include "library.h"
#include "koreader.h"
static KoState ko;
/* Reference coordinates: 784 x 1200. All hit regions use the same transform. */
static Library library;
static int width, height, selected, offset=1, settings;
static ifont *regular, *small, *heading, *titlefont, *number;
static int fontsize;
static const int bg=0xffffff, panel=0xffffff, ink=0x111111, muted=0x666666, rule=0xdddddd;
typedef struct {char path[4096];int w,h;ibitmap *bitmap;} Cover;
static Cover covers[4];
static int X(int v){return v*width/784;}
static int Y(int v){return v*height/1200;}
static int S(int v){int a=X(v),b=Y(v);return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static void area(int x,int y,int w,int h,int color){FillArea(X(x),Y(y),X(w),Y(h),color);}
static void text(int x,int y,int w,int h,const char *s,ifont *f,int color,int align){
    SetFont(f,color);DrawTextRect(X(x),Y(y),X(w),Y(h),s,align|VALIGN_TOP);
}
static void roundrect(int x,int y,int w,int h,int r,int color){
    /* Integer scanlines: the same primitive on host preview and InkView. */
    x=X(x);y=Y(y);w=X(w);h=Y(h);r=S(r);
    FillArea(x+r,y,w-2*r,h,color);FillArea(x,y+r,w,h-2*r,color);
    for(int i=0;i<r;i++) {int d=r-i-1,dx=0;while((dx+1)*(dx+1)+d*d<=r*r)dx++;
        FillArea(x+r-dx,y+i,w-2*r+2*dx,1,color);
        FillArea(x+r-dx,y+h-1-i,w-2*r+2*dx,1,color);
    }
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
    if(strcmp(c->path,b->path) || c->w!=X(w) || c->h!=Y(h)) {
        free(c->bitmap);c->bitmap=GetBookCover(b->path,max(X(w),Y(h)),max(X(w),Y(h)));
        if(c->bitmap && c->bitmap->width && c->bitmap->height){
            ibitmap *source=c->bitmap;int cw=source->width,ch=source->height;
            if((long long)cw*Y(h)>(long long)ch*X(w))cw=(long long)ch*X(w)/Y(h);
            else ch=(long long)cw*Y(h)/X(w);
            ibitmap *cropped=BitmapStretchCopy(source,(source->width-cw)/2,(source->height-ch)/2,cw,ch,X(w),Y(h));
            if(cropped){free(source);c->bitmap=cropped;}
        }
        snprintf(c->path,sizeof(c->path),"%s",b->path);c->w=X(w);c->h=Y(h);
    }
    roundrect(x,y,w,h,30,rule);
    if(c->bitmap) {
        /* Center-cropped at the target aspect ratio, without distorting the cover. */
        SetClip(X(x),Y(y),X(w),Y(h));
        DrawBitmap(X(x)+(X(w)-c->bitmap->width)/2,Y(y)+(Y(h)-c->bitmap->height)/2,c->bitmap);
        SetClip(0,0,width,height);
        int r=S(30),xx=X(x),yy=Y(y),ww=X(w),hh=Y(h);
        for(int i=0;i<r;i++){int d=r-i-1,dx=0;while((dx+1)*(dx+1)+d*d<=r*r)dx++;
            int cut=r-dx;
            FillArea(xx,yy+i,cut,1,panel);FillArea(xx+ww-cut,yy+i,cut,1,panel);
            FillArea(xx,yy+hh-1-i,cut,1,panel);FillArea(xx+ww-cut,yy+hh-1-i,cut,1,panel);
        }
    } else {
        text(x+15,y+30,w-30,h-60,b->title,small,ink,ALIGN_CENTER);
    }
    if(index==selected && selected>0)DrawRect(X(x)-2,Y(y)-2,X(w)+4,Y(h)+4,ink);
}
static void draw(void){
    width=ScreenWidth();height=ScreenHeight();fonts();
    if(!regular||!small||!heading||!titlefont||!number){CloseApp();return;}
    FillArea(0,0,width,height,bg);
    roundrect(29,24,726,1154,35,rule);roundrect(31,26,722,1150,33,panel);
    text(55,51,610,70,settings?"Данные и настройки":"Моя библиотека",heading,ink,ALIGN_LEFT);
    text(684,59,50,55,settings?"×":"⚙",titlefont,muted,ALIGN_CENTER);
    if(settings){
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
    text(55,132,668,42,"СЕЙЧАС ЧИТАЮ",small,muted,ALIGN_LEFT);
    if(library.count){
        Book *b=&library.books[0];char s[160];int pct=progress(b);
        cover(0,0,55,186,210,316);
        text(289,190,434,80,b->title,titlefont,ink,ALIGN_LEFT);
        text(289,272,434,42,b->author[0]?b->author:"Автор не указан",regular,muted,ALIGN_LEFT);
        roundrect(289,324,434,10,5,rule);
        if(pct>0)roundrect(289,324,max(10,434*pct/100),10,5,muted);
        if(pct<0)snprintf(s,sizeof(s),"Прогресс пока неизвестен");
        else if(b->page>=0 && b->pages>0)snprintf(s,sizeof(s),"%d%% · %d из %d стр.",pct,b->page,b->pages);
        else snprintf(s,sizeof(s),"%d%% · KOReader",pct);
        text(289,350,434,42,s,regular,ink,ALIGN_LEFT);
        roundrect(289,406,434,62,31,ink);
        text(296,418,420,46,"Продолжить чтение",regular,panel,ALIGN_CENTER);
    } else text(55,200,668,260,"В библиотеке пока нет книг.\nДобавьте FB2/EPUB и обновите\nбиблиотеку в настройках.",regular,muted,ALIGN_LEFT);
    area(55,542,668,2,rule);
    char done[48],today[48],streak[48];
    if(ko.progress_ready)snprintf(done,sizeof(done),"%d",ko.completed);else snprintf(done,sizeof(done),"—");
    if(ko.stats_ready){snprintf(today,sizeof(today),"%lld мин",ko.today_seconds/60);snprintf(streak,sizeof(streak),"%d",ko.streak);}
    else {snprintf(today,sizeof(today),"—");snprintf(streak,sizeof(streak),"—");}
    text(55,589,212,65,today,number,ink,ALIGN_CENTER);
    text(283,589,212,65,streak,number,ink,ALIGN_CENTER);
    text(511,589,212,65,done,number,ink,ALIGN_CENTER);
    text(55,655,212,44,"Сегодня",regular,muted,ALIGN_CENTER);
    text(283,655,212,44,"Серия дней",regular,muted,ALIGN_CENTER);
    text(511,655,212,44,"Прочитано",regular,muted,ALIGN_CENTER);
    text(55,713,668,42,offset<library.count && library.books[offset].opened>0?"НЕДАВНО ОТКРЫВАЛ":"БИБЛИОТЕКА",small,muted,ALIGN_LEFT);
    for(int i=0;i<3;i++)cover(i+1,offset+i,55+228*i,763,212,318);
    int pages=library.count>1?(library.count-2)/3+1:1;char nav[64];
    snprintf(nav,sizeof(nav),"‹     %d / %d     ›",(offset-1)/3+1,pages);
    text(55,1110,400,45,nav,small,muted,ALIGN_LEFT);
    text(480,1110,243,45,"Обновить",small,muted,ALIGN_RIGHT);
    FullUpdate();
}
static void refresh(void){
    if(load_library(&library,"/mnt/ext1/system/explorer-3/explorer-3.db")){
        scan_books(&library,"/mnt/ext1/Books");scan_books(&library,"/mnt/ext2/Books");
    }
    ko_load(&library,&ko,"/mnt/ext1/system/verseshelf/progress.tsv","/mnt/ext1/system/verseshelf/statistics.tsv",time(NULL));
    if(selected>=library.count)selected=0;
    if(offset>=library.count)offset=1;
    /* Refresh covers after reader/cache updates even if paths stayed the same. */
    for(int i=0;i<4;i++){free(covers[i].bitmap);memset(&covers[i],0,sizeof(covers[i]));}
    draw();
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
    if(OpenTask(reader,1,args,0)<0)Message(ICON_WARNING,"VerseShelf","Не удалось запустить KOReader",3000);
}
static int inside(int px,int py,int x,int y,int w,int h){return px>=X(x)&&px<X(x+w)&&py>=Y(y)&&py<Y(y+h);}
static int handler(int type,int p1,int p2){
    if(type==EVT_SHOW || type==EVT_ACTIVATE){
        /* Leave firmware's show handler before reading SQLite/extracting covers. */
        SetWeakTimer("verseshelf-refresh",refresh,80);
    }
    if(type==EVT_KEYPRESS){
        if(p1==IV_KEY_BACK){if(settings){settings=0;draw();}else CloseApp();}
        else if(p1==IV_KEY_OK && !settings)launch(selected);
        else if(!settings && library.count && (p1==IV_KEY_NEXT || p1==IV_KEY_PREV)){
            selected=(selected+library.count+(p1==IV_KEY_NEXT?1:-1))%library.count;
            if(selected>0)offset=1+((selected-1)/3)*3;draw();
        }
    }
    if(type==EVT_POINTERUP){
        if(inside(p1,p2,670,40,70,90)){settings=!settings;draw();}
        else if(settings){
            if(inside(p1,p2,55,885,668,65))SetWeakTimer("verseshelf-refresh",refresh,10);
            else if(inside(p1,p2,55,1005,668,90))CloseApp();
        } else if(inside(p1,p2,55,186,210,316)||inside(p1,p2,289,406,434,62))launch(0);
        else if(inside(p1,p2,55,763,668,318)){
            for(int i=0;i<3;i++)if(inside(p1,p2,55+228*i,763,212,318))launch(offset+i);
        } else if(inside(p1,p2,55,1095,668,65)){
            if(p1>=X(480))SetWeakTimer("verseshelf-refresh",refresh,10);
            else {if(p1<X(220)){if(offset>1)offset-=3;}else if(offset+3<library.count)offset+=3;selected=0;draw();}
        }
    }
    if(type==EVT_EXIT){
        ClearTimer(refresh);for(int i=0;i<4;i++){free(covers[i].bitmap);covers[i].bitmap=NULL;}
        if(regular){CloseFont(regular);CloseFont(small);CloseFont(heading);CloseFont(titlefont);CloseFont(number);regular=NULL;}
    }
    return 0;
}
int main(void){InkViewMain(handler);return 0;}

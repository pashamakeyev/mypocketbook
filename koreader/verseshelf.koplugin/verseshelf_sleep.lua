-- PocketBook firmware lock notification, using the installed KOReader widget APIs.
local WidgetContainer = require("ui/widget/container/widgetcontainer")
local UIManager = require("ui/uimanager")
local Screen = require("device").screen
local BB = require("ffi/blitbuffer")
local Font = require("ui/font")
local TextBox = require("ui/widget/textboxwidget")
local Image = require("ui/widget/imagewidget")
local Sleep = {}
function Sleep.build(bridge)
    if not bridge.ui.document then return end
    local w,h=Screen:getWidth(),Screen:getHeight()
    local function x(n)return math.floor(n*w/784)end
    local function y(n)return math.floor(n*h/1200)end
    local function scale(n)return math.min(x(n),y(n))end
    local children={}
    local function label(text,xx,yy,ww,size,max_height)
        local v=TextBox:new{text=tostring(text or ""),width=x(ww),face=Font:getFace("cfont",math.max(14,scale(size))),alignment=yy>=870 and "center" or "left",height=max_height and y(max_height) or nil,height_adjust=max_height~=nil}
        children[#children+1]={v=v,x=x(xx),y=y(yy)}
        return v
    end
    local props=bridge.ui.doc_props or {}
    label("СЕЙЧАС ЧИТАЮ",55,55,650,23)
    local title=label(props.display_title or props.title or "Текущая книга",345,135,350,30,180)
    local author_top=135+title:getSize().h*1200/h+16
    label(props.authors or props.author or "",345,author_top,350,27,100)
    local record=bridge.records[bridge.ui.document.file] or {}
    label("ПРОГРЕСС",55,600,320,23)
    label(record.basis and record.basis>=0 and (math.floor(record.basis/100).."% прочитано") or "Прогресс неизвестен",400,598,310,30)
    local ok,cover=pcall(bridge.ui.document.getCoverPageImage,bridge.ui.document)
    if ok and cover then
        children[#children+1]={v=Image:new{image=cover,image_disposable=true,width=x(260),height=y(400),scale_factor=0},x=x(60),y=y(115)}
    end
    local total,today,streak,completed=0,0,0,0
    local page_counts={};local days={};local f=io.open("/mnt/ext1/system/verseshelf/statistics.tsv","rb")
    if f then for line in f:lines()do local d,s,p=line:match("^(%d%d%d%d%-%d%d%-%d%d)\t(%d+)\t(%d+)$");if not d then d,s=line:match("^(%d%d%d%d%-%d%d%-%d%d)\t(%d+)$")end;if p then page_counts[d]=tonumber(p)end;if d then days[d]=tonumber(s);total=total+tonumber(s)end end;f:close()end
    local day=os.date("%Y-%m-%d");today=days[day] or 0
    local now=os.time();local dt=os.date("*t",now);dt.hour=12;dt.min=0;dt.sec=0;now=os.time(dt)
    if not days[os.date("%Y-%m-%d",now)] then now=now-86400 end
    while days[os.date("%Y-%m-%d",now)]do streak=streak+1;now=now-86400 end
    for _,r in pairs(bridge.records)do if r.complete==1 then completed=completed+1 end end
    label("СТАТИСТИКА ЧТЕНИЯ",55,790,650,23)
    label(page_counts[day] and (page_counts[day].." стр.") or (math.floor(today/60).." мин"),55,870,212,48);label(streak,283,870,212,48);label(completed,511,870,212,48)
    label("Сегодня",55,955,212,23);label("Дней подряд",283,955,212,23);label("Прочитано",511,955,212,23)
    label(string.format("Всего %d ч %02d мин",math.floor(total/3600),math.floor(total/60)%60),55,1060,650,27)
    local widget=WidgetContainer:new{dimen=require("ui/geometry"):new{w=w,h=h},modal=true}
    function widget:paintTo(bb,xx,yy)
        bb:paintRect(xx,yy,w,h,BB.COLOR_WHITE)
        for _,box in ipairs({{32,32,720,520},{32,580,720,145},{32,755,720,390}})do
            bb:paintBorder(xx+x(box[1]),yy+y(box[2]),x(box[3]),y(box[4]),math.max(1,x(2)),BB.COLOR_BLACK,scale(24))
        end
        bb:paintBorder(xx+x(55),yy+y(680),x(668),y(10),1,BB.COLOR_BLACK,scale(5))
        if record.basis and record.basis>0 then bb:paintRect(xx+x(55),yy+y(680),math.max(1,x(668*math.min(record.basis,10000)/10000)),y(10),BB.COLOR_BLACK)end
        for _,c in ipairs(children)do c.v:paintTo(bb,xx+c.x,yy+c.y)end
    end
    function widget:onCloseWidget()for _,c in ipairs(children)do c.v:free()end end
    return widget
end
function Sleep.show(bridge)
    if bridge.sleep_widget then return end
    bridge.ui:saveSettings();bridge:flush()
    local widget=Sleep.build(bridge);if not widget then return end
    bridge.sleep_widget=widget;UIManager:show(widget,"full");UIManager:forceRePaint()
end
function Sleep.export(bridge)
    local widget=Sleep.build(bridge);if not widget then return end
    local buffer=BB.new(Screen:getWidth(),Screen:getHeight(),BB.TYPE_BB8)
    local ok,err=pcall(function()
        widget:paintTo(buffer,0,0)
        local lfs=require("libs/libkoreader-lfs")
        lfs.mkdir("/mnt/ext1/system/resources");lfs.mkdir("/mnt/ext1/system/resources/Line")
        local paths={"/mnt/ext1/system/resources/Line/taskmgr_lock_background.bmp","/mnt/ext1/system/logo/bookcover"}
        for _,path in ipairs(paths)do
            buffer:writeBMP(path..".tmp",true)
            assert(os.rename(path..".tmp",path))
        end
    end)
    widget:onCloseWidget();buffer:free()
    if not ok then error(err) end

end
function Sleep.close(bridge)
    if bridge.sleep_widget then UIManager:close(bridge.sleep_widget);bridge.sleep_widget=nil end
end
return Sleep

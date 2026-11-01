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
    local children={}
    local function label(text,xx,yy,ww,size)
        local v=TextBox:new{text=tostring(text or ""),width=x(ww),face=Font:getFace("cfont",math.max(16,x(size))),alignment="left"}
        children[#children+1]={v=v,x=x(xx),y=y(yy)}
    end
    local props=bridge.ui.doc_props or {}
    label("СЕЙЧАС ЧИТАЮ",55,65,650,23)
    label(props.display_title or props.title or "Текущая книга",360,145,365,30)
    label(props.authors or props.author or "",360,340,365,25)
    local record=bridge.records[bridge.ui.document.file] or {}
    label(record.basis and record.basis>=0 and (math.floor(record.basis/100).."% прочитано") or "Прогресс неизвестен",360,470,365,25)
    local ok,cover=pcall(bridge.ui.document.getCoverPageImage,bridge.ui.document)
    if ok and cover then
        children[#children+1]={v=Image:new{image=cover,image_disposable=true,width=x(275),height=y(415),scale_factor=0},x=x(55),y=y(130)}
    end
    local total,today,streak,completed=0,0,0,0
    local days={};local f=io.open("/mnt/ext1/system/verseshelf/statistics.tsv","rb")
    if f then for line in f:lines()do local d,s=line:match("^(%d%d%d%d%-%d%d%-%d%d)\t(%d+)$");if d then days[d]=tonumber(s);total=total+tonumber(s)end end;f:close()end
    local day=os.date("%Y-%m-%d");today=days[day] or 0
    local now=os.time();local dt=os.date("*t",now);dt.hour=12;dt.min=0;dt.sec=0;now=os.time(dt)
    if not days[os.date("%Y-%m-%d",now)] then now=now-86400 end
    while days[os.date("%Y-%m-%d",now)]do streak=streak+1;now=now-86400 end
    for _,r in pairs(bridge.records)do if r.complete==1 then completed=completed+1 end end
    label(math.floor(today/60).." мин",55,775,212,42);label(streak,310,775,180,42);label(completed,555,775,160,42)
    label("Сегодня",55,860,212,23);label("Серия дней",285,860,212,23);label("Прочитано",520,860,212,23)
    label("Всего "..math.floor(total/60).." мин чтения",55,990,650,25)
    local widget=WidgetContainer:new{dimen=require("ui/geometry"):new{w=w,h=h},modal=true}
    function widget:paintTo(bb,xx,yy)
        bb:paintRect(xx,yy,w,h,BB.COLOR_WHITE)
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

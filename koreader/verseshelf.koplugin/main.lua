local WidgetContainer = require("ui/widget/container/widgetcontainer")
local UIManager = require("ui/uimanager")
local DocSettings = require("docsettings")
local ReadHistory = require("readhistory")
local DataStorage = require("datastorage")
local SQ3 = require("lua-ljsqlite3/init")
local lfs = require("libs/libkoreader-lfs")
local logger = require("logger")
-- Replace only the transient open-file message, never the paths used for IO.
local have_gettext,gt=pcall(require,"gettext")
if have_gettext and type(gt)=="table" and gt.translation then
    gt.translation["Opening file '%1'."]="Открываю книгу…"
end
local Bridge = WidgetContainer:extend { name = "verseshelf", is_doc_only = false }
local ROOT = "/mnt/ext1/system/verseshelf"
local function allowed(path)
    return type(path) == "string" and #path < 4096 and not path:find("/../", 1, true)
        and (path:sub(1,10) == "/mnt/ext1/" or path:sub(1,10) == "/mnt/ext2/")
        and not path:find("/applications/koreader/yaknigi/",1,true)
        and (path:lower():match("%.epub$") or path:lower():match("%.fb2$"))
end
local function hex(s) return (s:gsub(".", function(c) return string.format("%02x", c:byte()) end)) end
local function atomic(name, contents)
    local tmp = ROOT .. "/" .. name .. ".tmp"
    local f = assert(io.open(tmp, "wb"))
    assert(f:write(contents)); assert(f:close())
    assert(os.rename(tmp, ROOT .. "/" .. name))
end
function Bridge:remember(path, opened)
    if not allowed(path) or lfs.attributes(path,"mode") ~= "file" then return end
    local ok, ds = pcall(DocSettings.open, DocSettings, path)
    if not ok then return end
    local summary = ds:readSetting("summary") or {}
    local fraction = tonumber(ds:readSetting("percent_finished"))
    local pages = tonumber(ds:readSetting("doc_pages")) or 0
    self.records[path] = { opened=tonumber(opened) or 0, basis=fraction and math.floor(fraction*10000+0.5) or -1,
        page=tonumber(ds:readSetting("last_page")) or -1, pages=pages, complete=summary.status == "complete" and 1 or 0 }
end
function Bridge:capture()
    if not self.ui.document or not allowed(self.ui.document.file) then return end
    local path = self.ui.document.file
    self.current_path=path
    atomic("current.txt",hex(path).."\n")
    if not self.records[path] then self:remember(path, os.time()) end
    local r = self.records[path]; if not r then return end
    local ds = self.ui.doc_settings
    local fraction = self.ui.view and self.ui.view.footer and tonumber(self.ui.view.footer.percent_finished)
    if not fraction and ds then fraction = tonumber(ds:readSetting("percent_finished")) end
    if fraction and fraction >= 0 and fraction <= 1 then r.basis = math.floor(fraction*10000+0.5) end
    local ok, page = pcall(self.ui.getCurrentPage,self.ui)
    if ok and tonumber(page) then r.page=math.floor(page) end
    local okpages, pages = pcall(self.ui.document.getPageCount,self.ui.document)
    if okpages and tonumber(pages) then r.pages=math.floor(pages) end
    local stats=self.ui.statistics
    if stats and tonumber(stats.book_read_time) and stats.book_read_time>0 then
        local totals=self.book_times or {}
        if not self.book_times then
            local f=io.open(ROOT.."/times.tsv","r")
            if f then
                for line in f:lines() do
                    local key,value=line:match("^([0-9a-f]+)\t(%d+)$")
                    if key then totals[key]=tonumber(value) end
                end
                f:close()
            end
            self.book_times=totals
        end
        local key=hex(path)
        local seconds=math.floor(stats.book_read_time+(stats.mem_read_time or 0))
        if totals[key]~=seconds then
            totals[key]=seconds
            local rows={}
            for k,v in pairs(totals)do rows[#rows+1]=string.format("%s\t%d\n",k,v) end
            atomic("times.tsv",table.concat(rows))
        end
    end
    if stats and (tonumber(stats.book_read_pages) or 0)>0 and tonumber(stats.avg_time) and stats.avg_time>0 and stats.avg_time<math.huge and r.pages>=r.page and r.page>0 then
        local toc=self.ui.toc
        local left=0
        if toc and toc.getChapterPagesLeft then
            local valid,count=pcall(toc.getChapterPagesLeft,toc,r.page)
            if valid and tonumber(count) then left=math.max(0,count) end
        end
        local function mins(n)return math.ceil(n*stats.avg_time/60)end
        atomic("estimate.txt",string.format("%d %d\n%s\n",mins(r.pages-r.page),mins(left),path))
    else
        atomic("estimate.txt","")
    end
    r.opened = self.book_opened or os.time()
    local summary = ds and ds:readSetting("summary") or {}
    r.complete = summary.status == "complete" and 1 or 0
end
function Bridge:progress()
    local rows={}
    for path,r in pairs(self.records) do rows[#rows+1]={path=path,r=r} end
    table.sort(rows,function(a,b) if a.r.opened == b.r.opened then return a.path < b.path end return a.r.opened>b.r.opened end)
    local out={"VSP1\t"..os.time().."\n"}
    for i=1,math.min(#rows,1000) do
        local row=rows[i];local r=row.r
        if r.basis < -1 or r.basis > 10000 then r.basis=-1 end
        out[#out+1]=string.format("%s\t%d\t%d\t%d\t%d\t%d\n",hex(row.path),r.opened,r.basis,r.page,r.pages,r.complete)
    end
    atomic("progress.tsv",table.concat(out))
end
function Bridge:statistics()
    local path=DataStorage:getSettingsDir().."/statistics.sqlite3"
    if lfs.attributes(path,"mode") ~= "file" then return end
    local db=SQ3.open(path,"ro");db:set_busy_timeout(300)
    local ok,result=pcall(db.exec,db,[[SELECT day, SUM(seconds), COUNT(*) FROM (SELECT date(start_time,'unixepoch','localtime') AS day, id_book, page, SUM(duration) AS seconds FROM page_stat_data WHERE duration > 0 GROUP BY day, id_book, page) GROUP BY day ORDER BY day DESC]])
    db:close();if not ok then error(result) end
    local out={"VSS2\t"..os.time().."\n"}
    if result then
        for i=1,#result[1] do
            local day=result[1][i];local seconds=tonumber(result[2][i])
            if day and seconds then out[#out+1]=string.format("%s\t%d\t%d\n",day,seconds,tonumber(result[3][i]) or 0) end
        end
    end
    atomic("statistics.tsv",table.concat(out))
end
function Bridge:flush()
    self.pending=false
    local ok,err=pcall(function() self:capture();self:progress();self:statistics() end)
    if not ok then logger.warn("VerseShelf bridge export failed",err) end
    self.last_export=os.time()
    if self.ui.document and (not self.last_sleep_export or os.time()-self.last_sleep_export>=60) then
        self:exportSleep()
    end
end
function Bridge:queue(force)
    if self.pending then return end
    if not force and os.time()-(self.last_export or 0)<30 then return end
    self.pending=true
    -- Runs after other handlers (notably statistics:onSaveSettings/insertDB).
    UIManager:nextTick(function() self:flush() end)
end
-- Instance-local override: ReaderUI and FileManager both already dispatch Home.
-- Long presses remain assigned to the firmware task manager.
function Bridge:installHome()
    if not require("device"):isPocketBook() then return end
    local ffi = require("ffi")
    ffi.cdef[[
        int OpenTask(const char *path, int argc, const char * const* argv, int flags);
        int FindTaskByAppName(const char *name);
        int SetActiveTask(int task, int subtask);
    ]]
    local inkview = require("ffi/inkview")
    -- Full-screen YaKnigi widgets sit above ReaderUI/FileManager. KOReader
    -- forwards unhandled keys only to active_widgets under that window.
    local ui=self.ui
    if ui.active_widgets and not self.yaknigi_home then
        self.yaknigi_home={handleEvent=function(_,event)
            if event.handler~="onKeyPress" then return end
            local key=event.args[1]
            if not key or not key:match({"Home"}) then return end
            local top=UIManager:getTopmostVisibleWidget()
            if not top or not (top.name or ""):match("^Yaknigi") then return end
            if self.home_pending then return true end
            -- Close client overlays before switching so a local book opened
            -- afterwards is not hidden behind the old library.
            self.close_yaknigi=true
            return ui:onHome()
        end}
        table.insert(ui.active_widgets,self.yaknigi_home)
    end
    self.ui.onHome = function()
        if self.home_pending then return true end
        self.home_pending = true
        UIManager:nextTick(function()
            local ok, err = pcall(function()
                if self.close_yaknigi then
                    self.close_yaknigi=nil
                    local top=UIManager:getTopmostVisibleWidget()
                    while top and (top.name or ""):match("^Yaknigi") do
                        if top.name=="YaknigiLibrary" and top.close_callback then
                            top.close_callback()
                            break
                        end
                        UIManager:close(top)
                        local next_top=UIManager:getTopmostVisibleWidget()
                        if next_top==top then break end
                        top=next_top
                    end
                end
                -- SaveSettings flushes the statistics plugin before our SQL snapshot.
                if self.ui.document then self.ui:saveSettings() end
                self:flush()
                local path = "/mnt/ext1/applications/VerseShelf.app"
                assert(lfs.attributes(path, "mode") == "file", "VerseShelf.app not found")
                local task = inkview.FindTaskByAppName(path)
                logger.info("VerseShelf Home: target task", task)
                if task > 0 then
                    local result = inkview.SetActiveTask(task, 0)
                    logger.info("VerseShelf Home: SetActiveTask", result)
                else
                    -- SDK TASK_MAKEACTIVE = 1 << 7. Zero flags may leave a task in background.
                    local result = inkview.OpenTask(path, 0, nil, 128)
                    logger.info("VerseShelf Home: OpenTask", result)
                    assert(result >= 0, "OpenTask failed")
                end
                -- EVT_BACKGROUND/EVT_HIDE triggers KOReader Suspend, pausing stats.
            end)
            self.home_pending = false
            if not ok then
                logger.warn("VerseShelf Home failed", err)
                UIManager:show(require("ui/widget/infomessage"):new{
                    text = "Не удалось открыть VerseShelf. Удерживайте Домой для диспетчера задач.",
                })
            end
        end)
        return true
    end
end
-- A single, expiring action. No account information passes through VerseShelf.
function Bridge:openYaknigiIfRequested()
    local path=ROOT.."/yaknigi.request"
    local f=io.open(path,"r")
    if not f then return end
    local issued=tonumber(f:read(24))
    f:close()
    if not os.remove(path) or not issued or math.abs(os.time()-issued)>45 then return end
    UIManager:nextTick(function()
        local client=self.ui.yaknigi
        if not client or not pcall(function() client:showLibrary() end) then
            UIManager:show(require("ui/widget/infomessage"):new{
                text="Яндекс Книги недоступны. Проверьте плагин yaknigi и перезапустите KOReader.",
            })
        end
    end)
end
function Bridge:init()
    lfs.mkdir(ROOT);self.records={};self.book_opened=os.time()
    self:installHome()
    if not self.ui.document then self:openYaknigiIfRequested() end
    if lfs.attributes(ROOT.."/enable-firmware-sleep","mode") and not lfs.attributes(ROOT.."/integration-v2","mode") then
        local ok,err=pcall(function()
            require("device"):associateFileExtensions({epub=true,fb2=true})
            local marker=assert(io.open(ROOT.."/integration-v2","wb"));marker:write("2\n");marker:close()
        end)
        if not ok then logger.warn("VerseShelf reader association failed",err) end
    end
    for _,entry in ipairs(ReadHistory.hist or {}) do self:remember(entry.file,entry.time) end
    local ok,err=pcall(function()require("verseshelf_metadata").start(self)end)
    if not ok then logger.warn("VerseShelf metadata startup failed",err) end
    self:queue(true)
end
function Bridge:persistCurrent()
    local path=self.ui.document and self.ui.document.file
    if not allowed(path) then return end
    atomic("current.txt",hex(path).."\n")
    if not lfs.attributes(ROOT.."/enable-firmware-sleep","mode") then return end
    -- CURRENTBOOK_SAVE is defined by InkView; the runtime counterpart /tmp/.current
    -- is written as a plain exact path by PocketBook:notifyBookState.
    local target="/mnt/ext1/system/state/current"
    local f=assert(io.open(target..".verseshelf-tmp","wb"));assert(f:write(path));assert(f:close())
    assert(os.rename(target..".verseshelf-tmp",target))
    if G_reader_settings then G_reader_settings:saveSetting("lastfile",path);G_reader_settings:saveSetting("start_with","last");G_reader_settings:flush() end
end
function Bridge:restartIfRequested()
    local request=ROOT.."/restart.txt"
    local f=io.open(request,"r")
    if not f then return end
    local issued,path=tonumber(f:read("*l")),f:read("*l")
    f:close()
    if not issued or math.abs(os.time()-issued)>60 then os.remove(request);return end
    if not self.ui.document or self.ui.document.file~=path then return end
    local rolling=self.ui.rolling
    if not rolling or not rolling.onGotoPage then return end
    os.remove(request)
    rolling:onGotoPage(1)
    local ds=self.ui.doc_settings
    if ds then
        local summary=ds:readSetting("summary") or {}
        summary.status="reading"
        ds:saveSetting("summary",summary)
    end
    self.ui:saveSettings()
end
function Bridge:shortAuthor()
    local doc=self.ui.document
    local name=(self.ui.doc_props or {}).authors
    if not doc or not doc.setAltDocumentProp or type(name)~="string"
        or name:find("[,;\n&]") then return end
    local first,last=name:match("^(%S+)%s+.-(%S+)$")
    if not first or #first<=2 then return end
    local initial=first:match("^.[\128-\191]*")
    doc:setAltDocumentProp("authors",initial..". "..last)
end
function Bridge:onReaderReady()
    self:openYaknigiIfRequested()
    pcall(self.shortAuthor,self)
    local restarted,reason=pcall(self.restartIfRequested,self)
    if not restarted then logger.warn("VerseShelf restart failed",reason) end
    local link_ok,link_err=pcall(function()return require("verseshelf_linkback").apply(self)end)
    if not link_ok or not link_err then logger.warn("VerseShelf return button unavailable",link_err) end
    if lfs.attributes(ROOT.."/chapter-remaining-counter","mode") then
        local ok,err=pcall(function()return require("verseshelf_panels").apply(self)end)
        if not ok or not err then logger.warn("VerseShelf reading panels unavailable",err) end
    end
    self.book_opened=os.time();self.last_sleep_export=nil
    local current_ok,current_err=pcall(self.persistCurrent,self)
    if not current_ok then logger.warn("VerseShelf current-book save failed",current_err) end
    if lfs.attributes(ROOT.."/enable-firmware-sleep","mode") and self.ui.document and allowed(self.ui.document.file) then
        local ok,err=pcall(function()
            local ffi=require("ffi");ffi.cdef[[void AddLastOpen(const char *path);]]
            require("ffi/inkview").AddLastOpen(self.ui.document.file)
        end)
        if not ok then logger.warn("VerseShelf last-open registration failed",err) end
    end
    self:queue(true)
    local ok,err=pcall(function()require("verseshelf_metadata").start(self)end)
    if not ok then logger.warn("VerseShelf metadata startup failed",err) end
end
function Bridge:onPageUpdate() self:queue(false);if self.link_back then self.link_back:queue()end end
function Bridge:onPosUpdate() self:queue(false);if self.link_back then self.link_back:queue()end end
function Bridge:onSaveSettings() self:queue(true) end
function Bridge:onResume()
    if self.link_back then self.link_back.paused=false;self.link_back:queue()end
    if self.sleep_widget then require("verseshelf_sleep").close(self) end
    self:openYaknigiIfRequested()
    self:queue(true)
end
function Bridge:exportSleep()
    if not lfs.attributes(ROOT.."/enable-firmware-sleep","mode") then return end
    local ok,err=pcall(function()require("verseshelf_sleep").export(self)end)
    if ok then self.last_sleep_export=os.time()
    else logger.warn("VerseShelf firmware sleep export failed",err) end
end
function Bridge:onSuspend()
    if self.link_back then self.link_back.paused=true;self.link_back:hide()end
    self:onCloseDocument()
    local ok,err=pcall(self.persistCurrent,self)
    if not ok then logger.warn("VerseShelf current-book save failed",err) end
    -- Firmware owns lock-screen painting. Export before the next first-lock load.
    self:flush();if self.ui.document then self:exportSleep() end
end
function Bridge:onCloseDocument()
    -- Preserve progress before ReaderUI releases its document. Deferred SQL sees the final statistics flush.
    local ok,err=pcall(function() self:capture();self:progress() end)
    if not ok then logger.warn("VerseShelf bridge progress failed",err) end
    self:queue(true)
end
-- ReaderUI dispatches CloseWidget after statistics:onCloseDocument has flushed its final page.
function Bridge:onCloseWidget() if self.link_back then self.link_back:dispose()end;self:flush() end
return Bridge

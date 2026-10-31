local WidgetContainer = require("ui/widget/container/widgetcontainer")
local UIManager = require("ui/uimanager")
local DocSettings = require("docsettings")
local ReadHistory = require("readhistory")
local DataStorage = require("datastorage")
local SQ3 = require("lua-ljsqlite3/init")
local lfs = require("libs/libkoreader-lfs")
local logger = require("logger")
local Bridge = WidgetContainer:extend { name = "verseshelf", is_doc_only = false }
local ROOT = "/mnt/ext1/system/verseshelf"
local function allowed(path)
    return type(path) == "string" and #path < 4096 and not path:find("/../", 1, true)
        and (path:sub(1,10) == "/mnt/ext1/" or path:sub(1,10) == "/mnt/ext2/")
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
    local ok,result=pcall(db.exec,db,[[SELECT date(start_time,'unixepoch','localtime') AS day, SUM(duration) AS seconds
        FROM page_stat_data WHERE duration > 0 GROUP BY day ORDER BY day DESC]])
    db:close();if not ok then error(result) end
    local out={"VSS1\t"..os.time().."\n"}
    if result then
        for i=1,#result[1] do
            local day=result[1][i];local seconds=tonumber(result[2][i])
            if day and seconds then out[#out+1]=string.format("%s\t%d\n",day,seconds) end
        end
    end
    atomic("statistics.tsv",table.concat(out))
end
function Bridge:flush()
    self.pending=false
    local ok,err=pcall(function() self:capture();self:progress();self:statistics() end)
    if not ok then logger.warn("VerseShelf bridge export failed",err) end
    self.last_export=os.time()
end
function Bridge:queue(force)
    if self.pending then return end
    if not force and os.time()-(self.last_export or 0)<30 then return end
    self.pending=true
    -- Runs after other handlers (notably statistics:onSaveSettings/insertDB).
    UIManager:nextTick(function() self:flush() end)
end
function Bridge:init()
    lfs.mkdir(ROOT);self.records={};self.book_opened=os.time()
    for _,entry in ipairs(ReadHistory.hist or {}) do self:remember(entry.file,entry.time) end
    self:queue(true)
end
function Bridge:onReaderReady() self.book_opened=os.time();self:queue(true) end
function Bridge:onPageUpdate() self:queue(false) end
function Bridge:onPosUpdate() self:queue(false) end
function Bridge:onSaveSettings() self:queue(true) end
function Bridge:onResume() self:queue(true) end
function Bridge:onSuspend() self:onCloseDocument() end
function Bridge:onCloseDocument()
    -- Preserve progress before ReaderUI releases its document. Deferred SQL sees the final statistics flush.
    local ok,err=pcall(function() self:capture();self:progress() end)
    if not ok then logger.warn("VerseShelf bridge progress failed",err) end
    self:queue(true)
end
-- ReaderUI dispatches CloseWidget after statistics:onCloseDocument has flushed its final page.
function Bridge:onCloseWidget() self:flush() end
return Bridge

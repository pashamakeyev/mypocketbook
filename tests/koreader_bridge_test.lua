-- Lua 5.1/LuaJIT compatible integration contract test. Never reads user metadata.
local files, queued = {}, {}
local launched, saved, launch_result, warnings, notices = 0, 0, 0, 0, 0
local task_id, activated = 0, 0
package.preload["device"] = function()return {isPocketBook=function()return true end}end
package.preload["ffi"] = function()return {cdef=function(s)assert(s:find("OpenTask",1,true))end}end
package.preload["ffi/inkview"] = function()return {FindTaskByAppName=function()return task_id end,SetActiveTask=function(task,sub)assert(task==3380 and sub==0);activated=activated+1;return 0 end,OpenTask=function(path,argc,argv,flags)
 assert(path=="/mnt/ext1/applications/VerseShelf.app" and argc==0 and argv==nil and flags==128)
 assert(saved>0 and files["/mnt/ext1/system/verseshelf/progress.tsv"])
 launched=launched+1;return launch_result
end}end
package.preload["ui/widget/infomessage"] = function()return {new=function(_,o)return o end}end
package.preload["verseshelf_sleep"] = function()return {export=function()end}end
package.preload["verseshelf_metadata"] = function()return {start=function()end}end
local now = 1762214500
local book = "/mnt/ext1/Books/a book ' кириллица.epub"
local data = { percent_finished=0.25, doc_pages=100, summary={status="reading"} }
package.preload["ui/widget/container/widgetcontainer"] = function() return {extend=function(_,o)return o end} end
package.preload["ui/uimanager"] = function() return {show=function()notices=notices+1 end,nextTick=function(_,f) queued[#queued+1]=f end} end
package.preload["docsettings"] = function() return {open=function(_,path)return {readSetting=function(_,key)return data[key]end}end} end
package.preload["readhistory"] = function() return {hist={{file=book,time=now-100}}} end
package.preload["datastorage"] = function() return {getSettingsDir=function()return "/ko/settings"end} end
package.preload["libs/libkoreader-lfs"] = function()return {mkdir=function()end,attributes=function(_,_)return "file"end}end
package.preload["logger"] = function()return {info=function()end,warn=function(...) warnings=warnings+1 end}end
package.preload["lua-ljsqlite3/init"] = function()return {open=function(path,mode)
 assert(mode=="ro")
 return {set_busy_timeout=function()end,close=function()end,exec=function(_,sql)
 assert(sql:find("page_stat_data",1,true) and not sql:find("UPDATE",1,true))
 return {{"2025-11-04","2025-11-03"},{180,120},{4,3}}
 end}
end}end
os.time=function()return now end
os.rename=function(a,b)files[b]=assert(files[a]);files[a]=nil;return true end
io.open=function(path,mode)
 assert(mode=="wb")
 return {write=function(_,s)files[path]=s;return true end,close=function()return true end}
end
local defaults={}
G_reader_settings={saveSetting=function(_,key,value)defaults[key]=value end,flush=function()end}
local B=dofile(arg[1])
B.ui={active_widgets={},document={file=book,getPageCount=function()return 100 end},doc_settings={readSetting=function(_,key)return data[key]end},
 view={footer={percent_finished=0.5}},getCurrentPage=function()return 50 end}
local function drain()local q=queued;queued={};for _,f in ipairs(q)do f()end end
B.ui.saveSettings=function()saved=saved+1 end
B:init();assert(#queued==1);drain()
B:persistCurrent()
assert(files["/mnt/ext1/system/state/current"]==book)
assert(defaults.lastfile==book and defaults.start_with=="last")
assert(files["/mnt/ext1/system/verseshelf/current.txt"]:sub(-1)=="\n")
assert(B.ui:onHome()==true);B.ui:onHome();assert(#queued==1);drain()
assert(launched==1 and saved==1 and B.ui.document) -- keep book open, suppress repeated Home
task_id=3380;B.ui:onHome();drain();assert(activated==1 and launched==1) -- existing task explicitly activated
task_id=0
launch_result=-1;B.ui:onHome();drain();assert(notices==1 and warnings==1)
launch_result=0
local p=assert(files["/mnt/ext1/system/verseshelf/progress.tsv"])
assert(p:find("\t5000\t50\t100\t0\n",1,true))
assert(not p:find("кириллица",1,true)) -- paths are hex-encoded, not Lua or shell strings
assert(files["/mnt/ext1/system/verseshelf/statistics.tsv"]:find("2025-11-04\t180\t4\n",1,true))
B:onPageUpdate();assert(#queued==0) -- rate-limited writes
now=now+31;B.ui.view.footer.percent_finished=0.75;B:onPageUpdate();drain()
assert(files["/mnt/ext1/system/verseshelf/progress.tsv"]:find("\t7500\t",1,true))
data.summary.status="complete";B:onCloseDocument();B.ui.document=nil;B:onCloseWidget();drain()
assert(files["/mnt/ext1/system/verseshelf/progress.tsv"]:find("\t100\t1\n",1,true))
local saved_before=saved
B.ui:onHome();drain();assert(saved==saved_before and launched==3) -- file manager Home
assert(warnings==1)
B.ui.document={file=book,getPageCount=function()return 100 end,
 setAltDocumentProp=function(_,k,v)assert(k=="authors" and v=="А. Куприн");data.short=v end}
B.ui.doc_props={authors="Александр Иванович Куприн"}
B:shortAuthor();assert(data.short and B.ui.doc_props.authors=="Александр Иванович Куприн")
B.ui.statistics={book_read_pages=10,avg_time=30}
B.ui.toc={getChapterPagesLeft=function()return 6 end}
B:capture();assert(files["/mnt/ext1/system/verseshelf/estimate.txt"]=="25 3\n"..book.."\n")
local open_before=io.open
io.open=function(p,mode)if mode=="r" then return nil end return open_before(p,mode) end
B.ui.statistics.book_read_time=300
B:capture();assert(files["/mnt/ext1/system/verseshelf/times.tsv"]:find("\t300\n",1,true))
local jumped=0
B.ui.rolling={onGotoPage=function(_,p)assert(p==1);jumped=jumped+1 end}
B.ui.doc_settings.saveSetting=function(_,key,value)data[key]=value end
local issued,requested=now-100,book
io.open=function()local t={tostring(issued),requested};return {read=function()return table.remove(t,1)end,close=function()end}end
os.remove=function()return true end
B:restartIfRequested();assert(jumped==0)
issued=now;requested=book.."x";B:restartIfRequested();assert(jumped==0)
requested=book;B:restartIfRequested();assert(jumped==1 and data.summary.status=="reading")
local marker,opens=nil,0
local key="/mnt/ext1/system/verseshelf/yaknigi.request"
io.open=function(path,mode)
 if path~=key then return open_before(path,mode) end
 if marker then return {read=function()return marker end,close=function()end} end
end
os.remove=function(path)assert(path==key);marker=nil;return true end
B.ui.yaknigi={showLibrary=function()opens=opens+1 end}
marker=tostring(now);B:onResume();B:onResume();drain();assert(opens==1 and marker==nil)
for _,v in ipairs({"bogus",tostring(now-50),tostring(now+50)}) do
 marker=v;B:openYaknigiIfRequested();drain();assert(opens==1 and marker==nil)
end
local n=notices
B.ui.yaknigi=nil;marker=tostring(now);B:openYaknigiIfRequested();drain();assert(notices==n+1)
local manager=require("ui/uimanager")
local stack={}
manager.getTopmostVisibleWidget=function()return stack[#stack] end
manager.close=function(_,widget)assert(widget==table.remove(stack))end
local closed=0
local function library()
 return {name="YaknigiLibrary",close_callback=function()table.remove(stack);closed=closed+1 end}
end
local listener=assert(B.ui.active_widgets[1])
local function press(name,kind)
 return listener:handleEvent{handler=kind or "onKeyPress",args={{match=function(_,s)return s[1]==name end}}}
end
task_id=3380
local start=activated
stack={{name="ReaderUI"}}
assert(not press("Home"))
stack[2]=library()
assert(not press("LPgFwd") and not press("Home","onKeyRepeat"))
assert(press("Home") and press("Home"));drain()
assert(closed==1 and activated==start+1 and #stack==1)
stack[2]=library();stack[3]={name="YaknigiBookCard"}
assert(press("Home"));drain()
assert(closed==2 and activated==start+2 and #stack==1)
print("YaKnigi Home tests passed")
print("KOReader bridge tests passed (lifecycle, progress, saved SQL stats, atomic export, Unicode path, throttling)")

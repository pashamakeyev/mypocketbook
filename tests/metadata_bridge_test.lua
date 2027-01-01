local files,queue={},{}
local opens,closes,props_reads=0,0,0
local root='/mnt/ext1/system/verseshelf'
local current='/mnt/ext1/Books/current.epub'
local other='/mnt/ext1/Books/other.fb2'
local modified=100
local function hex(s)return(s:gsub('.',function(c)return string.format('%02x',c:byte())end))end
files[root..'/metadata-request.tsv']='VSREQ1\n'..hex(current)..'\n'..hex(other)..'\n'
local function reader(data)
 local pos=1
 local function nextline()if pos>#data then return end;local n=data:find('\n',pos,true) or #data+1;local s=data:sub(pos,n-1);pos=n+1;return s end
 return {read=function(_,mode)assert(mode=='*l');return nextline()end,lines=function()return nextline end,close=function()return true end}
end
io.open=function(path,mode)
 if mode=='rb' then return files[path] and reader(files[path]) end
 assert(mode=='wb');files[path]='';return {write=function(_,s)files[path]=files[path]..s;return true end,close=function()return true end}
end
os.rename=function(a,b)files[b]=assert(files[a]);files[a]=nil;return true end
package.preload['libs/libkoreader-lfs']=function()return {attributes=function(path)return {mode='file',size=20,modification=path==other and modified or 100}end}end
package.preload['logger']=function()return {warn=function(_,err)error(err)end}end
package.preload['ui/uimanager']=function()return {nextTick=function(_,fn)queue[#queue+1]=fn end,scheduleIn=function(_,time,fn)assert(time==0.2);queue[#queue+1]=fn end}end
package.preload['document/documentregistry']=function()return {hasProvider=function()return true end,openDocument=function(_,path)
 opens=opens+1;assert(path==other)
 return {loadDocument=function(_,render)assert(render==false);return true end,getProps=function()props_reads=props_reads+1;return {description='<p>Описание</p>',authors='Alpha\nBeta',series='Cycle',series_index=1.5}end,close=function()closes=closes+1 end}
end}end
local bridge={ui={document={file=current,getProps=function()props_reads=props_reads+1;return {authors='Current Author',series='Current Series',series_index=0}end}}}
local M=dofile(arg[1]);local function drain()while #queue>0 do table.remove(queue,1)() end end
M.start(bridge);drain();assert(opens==1 and closes==1 and props_reads==2 and not bridge.metadata_indexing)
local records=M.read();assert(records[other].description:find("Описание",1,true));assert(records[current].index==0 and records[other].series=='Cycle' and records[other].index==1.5 and records[other].authors=='Alpha\nBeta')
M.start(bridge);drain();assert(opens==1 and props_reads==2) -- unchanged files never reopen
modified=101;M.start(bridge);drain();assert(opens==2 and closes==2 and props_reads==3)
print('Metadata bridge tests passed: metadata-only parsing, current-document reuse, atomic cache, fingerprints, fractional sequence, coauthors')

-- Uses the installed KOReader document parser, metadata-only (no page rendering).
local M={}
local ROOT='/mnt/ext1/system/verseshelf'
local lfs=require('libs/libkoreader-lfs')
local logger=require('logger')
local function hex(s)return (s:gsub('.',function(c)return string.format('%02x',c:byte())end))end
local function unhex(s)
    if #s%2~=0 or s:find('[^0-9a-f]')then return nil end
    return (s:gsub('..',function(c)return string.char(tonumber(c,16))end))
end
local function allowed(path)return path and #path<4096 and not path:find('\0',1,true) and not path:find('/../',1,true) and (path:sub(1,10)=='/mnt/ext1/' or path:sub(1,10)=='/mnt/ext2/') and (path:lower():match('%.epub$') or path:lower():match('%.fb2$'))end
local function text(value,max)
    value=type(value)=='string' and value or ''
    -- Do not split UTF-8 at the native snapshot field boundary.
    if #value>max then value=value:sub(1,max):gsub('[\194-\244][\128-\191]*$','') end
    return value
end
function M.read()
    local records={};local f=io.open(ROOT..'/metadata.tsv','rb');if not f then return records end
    if f:read('*l')~='VSM1' then f:close();return records end
    local count=0
    for line in f:lines()do
        count=count+1;if count>1000 then break end
        local p,t,n,a,s,i,d=line:match('^([0-9a-f]+)\t(%d+)\t(%d+)\t([0-9a-f]*)\t([0-9a-f]*)\t([^\t]+)\t?([0-9a-f]*)$')
        if p then
            p=unhex(p);a=unhex(a);s=unhex(s);i=tonumber(i)
            if allowed(p) and a and s and i and i==i and i>=-1 and i<math.huge then records[p]={mtime=tonumber(t),bytes=tonumber(n),authors=a,series=s,index=i,description=line:match("\t[^\t]+\t[0-9a-f]*$") and select(2,line:gsub("\t",""))==6 and unhex(d) or nil} end
        end
    end
    f:close();return records
end
function M.write(records)
    local paths={};for p in pairs(records)do paths[#paths+1]=p end;table.sort(paths)
    local f=assert(io.open(ROOT..'/metadata.tsv.tmp','wb'));assert(f:write('VSM1\n'))
    for i=1,math.min(#paths,1000)do
        local p=paths[i];local r=records[p]
        assert(f:write(string.format('%s\t%d\t%d\t%s\t%s\t%.12g\t%s\n',hex(p),r.mtime,r.bytes,hex(r.authors),hex(r.series),r.index,hex(r.description or ''))))
    end
    assert(f:close());assert(os.rename(ROOT..'/metadata.tsv.tmp',ROOT..'/metadata.tsv'))
end
function M.index_one(bridge,path,records)
    if not allowed(path) then return end
    local attrs=lfs.attributes(path);if not attrs or attrs.mode~='file' then return end
    local old=records[path]
    if old and old.description and old.mtime==attrs.modification and old.bytes==attrs.size then return end
    local doc,owned
    local ok,props=pcall(function()
        if bridge.ui.document and bridge.ui.document.file==path then doc=bridge.ui.document
        else
            local registry=require('document/documentregistry')
            if not registry:hasProvider(path) then return end
            doc=registry:openDocument(path);owned=true
            if not doc then return end
            if doc.loadDocument and not doc:loadDocument(false) then return end
        end
        return doc:getProps()
    end)
    if owned and doc then pcall(doc.close,doc)end
    if not ok then logger.warn('VerseShelf metadata read failed',props);return end
    if not props then return end
    local index=tonumber(props.series_index)
    if not index or index~=index or index<0 or index==math.huge then index=-1 end
    local desc=props.description or props.comments
    desc=type(desc)=='string' and desc:gsub('<[^>]+>',' '):gsub('%s+',' ') or ''
    records[path]={description=text(desc,1535),mtime=attrs.modification,bytes=attrs.size,authors=text(props.authors or props.author,1023),series=text(props.series,511),index=index}
    return true
end
function M.start(bridge)
    if bridge.metadata_indexing then return end
    bridge.metadata_indexing=true
    local ui=require('ui/uimanager');local records=M.read();local paths={};local seen={}
    local function add(path)if allowed(path) and not seen[path] and #paths<1000 then seen[path]=true;paths[#paths+1]=path end end
    if bridge.ui.document then add(bridge.ui.document.file)end
    local f=io.open(ROOT..'/metadata-request.tsv','rb')
    if f then
        if f:read('*l')=='VSREQ1' then for line in f:lines()do add(unhex(line));if #paths>=1000 then break end end end
        f:close()
    end
    local cursor,dirty=1,false
    local function step()
        local ok,err=pcall(function()
            if cursor<=#paths then dirty=M.index_one(bridge,paths[cursor],records) or dirty;cursor=cursor+1 end
            if cursor>#paths or cursor%8==0 then if dirty then M.write(records);dirty=false end end
        end)
        if not ok then logger.warn('VerseShelf metadata index failed',err);bridge.metadata_indexing=false;return end
        if cursor<=#paths then ui:scheduleIn(0.2,step)else bridge.metadata_indexing=false end
    end
    ui:nextTick(step)
end
return M

local labels,shown,closed,freed={ },0,0,0
local function widget(o)o.paintTo=function()end;o.free=function()freed=freed+1 end;o.getSize=function()return {h=60}end;return o end
package.preload['ui/widget/container/widgetcontainer']=function()return {new=function(_,o)return o end}end
package.preload['ui/uimanager']=function()return {show=function(_,v)shown=shown+1 end,close=function(_,v)closed=closed+1;v:onCloseWidget()end,forceRePaint=function()end}end
package.preload['device']=function()return {screen={getWidth=function()return 758 end,getHeight=function()return 1024 end}}end
package.preload['ffi/blitbuffer']=function()return {COLOR_WHITE=255,COLOR_BLACK=0}end
package.preload['ui/font']=function()return {getFace=function()return {}end}end
package.preload['ui/widget/textboxwidget']=function()return {new=function(_,o)labels[#labels+1]=o.text;return widget(o)end}end
package.preload['ui/widget/imagewidget']=function()return {new=function(_,o)assert(o.image_disposable);return widget(o)end}end
package.preload['ui/geometry']=function()return {new=function(_,o)return o end}end
local original=io.open
io.open=function(path,mode)
 assert(mode=='rb');local rows={'VSS1\t0',os.date('%Y-%m-%d')..'\t600'};local i=0
 return {lines=function()return function()i=i+1;return rows[i]end end,close=function()end}
end
local saved,exports=0,0
local bridge={records={book={basis=4200,complete=0}},ui={document={file='book',getCoverPageImage=function()return {}end},doc_props={title='Test',authors='Author'},saveSettings=function()saved=saved+1 end},flush=function()exports=exports+1 end}
local S=dofile(arg[1]);S.show(bridge);assert(shown==1 and saved==1 and exports==1)
S.show(bridge);assert(shown==1)
local cards=0
local function border(_,x,y,w,h,bw,c,r)assert(r>0);if h>100 then cards=cards+1 end end
bridge.sleep_widget:paintTo({paintRect=function()end,paintBorder=border},0,0)
assert(cards==3)
local text=table.concat(labels,'|');assert(text:find('42%% прочитано'));assert(text:find('10 мин',1,true));assert(not text:find('Библиотека',1,true));assert(not text:find('Продолжить',1,true))
S.close(bridge);assert(closed==1 and freed>0 and not bridge.sleep_widget);S.close(bridge);assert(closed==1)
local writes,renames=0,0
local bb=require('ffi/blitbuffer');bb.TYPE_BB8=1;bb.new=function(w,h,t)
 assert(w==758 and h==1024 and t==1)
 return {paintRect=function()end,paintBorder=border,writeBMP=function(_,path,gray)assert(gray);writes=writes+1 end,free=function()end}
end
package.preload['libs/libkoreader-lfs']=function()return {mkdir=function()end}end
os.rename=function()renames=renames+1;return true end
S.export(bridge);assert(writes==2 and renames==2 and not bridge.sleep_widget)
io.open=original
print('Sleep widget tests passed: book, saved stats, no controls, disposal, idempotence')

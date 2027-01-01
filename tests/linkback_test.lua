local queue,shown,closed={},0,0
local width,height=758,1024
local latest_button
package.preload['ui/uimanager']=function()return {
 nextTick=function(_,fn)queue[#queue+1]=fn end,
 show=function(_,widget,mode,rect)shown=shown+1;assert(mode=='ui' and rect.x>=0 and rect.y>=0 and rect.x+rect.w<=width and rect.y+rect.h<=height)end,
 close=function(_,widget)closed=closed+1;widget:onCloseWidget()end,
}end
package.preload['device']=function()return {screen={getWidth=function()return width end,getHeight=function()return height end,scaleBySize=function(_,v)return v end}}end
package.preload['ui/widget/button']=function()return {new=function(_,o)
 latest_button=o;o.getSize=function()return {w=o.width,h=o.height}end;o.paintTo=function()end;return o
end}end
package.preload['ui/widget/container/widgetcontainer']=function()return {new=function(_,o)o.free=function()end;return o end}end
package.preload['ui/geometry']=function()return {new=function(_,o)return o end}end
local current='reading';local link={location_stack={},forward_location_stack={}}
function link:addCurrentLocationToStack(location)table.insert(self.location_stack,location or current)end
function link:compareLocationToCurrent(location)return location==current,current end
function link:onGoBackLink()local loc=table.remove(self.location_stack);if loc then current=loc;return true end end
function link:onGoForwardLink()self:addCurrentLocationToStack();current='next';return true end
function link:onClearLocationStack()self.location_stack={}end
local bridge={ui={document={},link=link,footer={getHeight=function()return 30 end}}}
local original_add=link.addCurrentLocationToStack
local M=dofile(arg[1]);assert(M.apply(bridge))
local function drain()while #queue>0 do table.remove(queue,1)()end end
drain();assert(shown==0)
-- History addition happens before the jump; deferred rendering observes the destination.
link:addCurrentLocationToStack();current='endnote';drain();assert(shown==1 and bridge.link_back.widget)
local rect=bridge.link_back.widget.dimen;assert(rect.y+rect.h<=height-30)
assert(latest_button.text==nil and latest_button.icon=='chevron.left')
assert(rect.w==64 and rect.h==64 and latest_button.radius==10)
latest_button.callback();drain();assert(current=='reading' and not bridge.link_back.widget and closed==1)
-- Nested links unwind the native stack one level at a time.
link:addCurrentLocationToStack();current='note1';link:addCurrentLocationToStack();current='note2';drain();assert(bridge.link_back.widget)
latest_button.callback();drain();assert(current=='note1' and bridge.link_back.widget)
latest_button.callback();drain();assert(current=='reading' and not bridge.link_back.widget)
-- A same-location entry and an empty history never create a return button.
link:addCurrentLocationToStack();drain();assert(not bridge.link_back.widget)
link:onClearLocationStack();drain();assert(not bridge.link_back.widget)
link:addCurrentLocationToStack();current='note';drain();assert(bridge.link_back.widget)
bridge.link_back.paused=true;bridge.link_back:hide();bridge.link_back:queue();drain();assert(not bridge.link_back.widget)
bridge.link_back.paused=false;bridge.link_back:queue();drain();assert(bridge.link_back.widget)
-- New geometry is applied on the next page/dimension notification.
width,height=600,800;bridge.link_back:queue();drain();assert(bridge.link_back.widget.dimen.x+bridge.link_back.widget.dimen.w<=width)
bridge.ui.footer.pageno=5;bridge.link_back:queue();drain()
bridge.ui.footer.pageno=8;bridge.link_back:queue();drain();assert(not bridge.link_back.widget)
local nav=bridge.link_back;nav:queue();nav:dispose();drain();assert(not bridge.link_back and link.addCurrentLocationToStack==original_add)
assert(not M.apply{ui={}})
print('Link return tests passed: deferred jump, exact history return, nested links, same location, clear, suspend/resume, geometry, cleanup')

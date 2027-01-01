-- Visible, non-modal access to KOReader's native internal-link location stack.
local UIManager=require('ui/uimanager')
local Screen=require('device').screen
local Button=require('ui/widget/button')
local WidgetContainer=require('ui/widget/container/widgetcontainer')
local Geom=require('ui/geometry')
local M={}
local Nav={};Nav.__index=Nav
function Nav:hide()
    local widget=self.widget;self.widget=nil
    if widget then UIManager:close(widget,'partial',widget.dimen)end
end
function Nav:sync()
    if self.dead then return end
    local stack=self.link.location_stack
    if self.expired or self.paused or not self.bridge.ui.document or not stack or #stack==0 then self:hide();return end
    local same=self.link:compareLocationToCurrent(stack[#stack])
    if same then self:hide();return end
    local footer=self.bridge.ui.footer
    local page=footer and footer.pageno
    if page and self.last_page and page~=self.last_page then self.turns=(self.turns or 0)+math.abs(page-self.last_page) end
    self.last_page=page
    if (self.turns or 0)>=3 then self.expired=true;self:hide();return end
    local sw,sh=Screen:getWidth(),Screen:getHeight()
    if self.widget and self.sw==sw and self.sh==sh then return end
    self:hide();self.sw=sw;self.sh=sh
    local margin=Screen:scaleBySize(10)
    local footer=self.bridge.ui.footer
    local footer_height=footer and footer:getHeight() or 0
    local nav=self
    local button=Button:new{icon='chevron.left',icon_width=Screen:scaleBySize(36),icon_height=Screen:scaleBySize(36),width=Screen:scaleBySize(64),height=Screen:scaleBySize(64),margin=0,bordersize=2,radius=Screen:scaleBySize(10),callback=function()
        nav:hide()
        nav.link:onGoBackLink()
        nav.expired=false;nav.turns=0;nav.last_page=nil
        nav:queue()
    end}
    local size=button:getSize()
    local x=math.max(0,sw-size.w-margin)
    local y=math.max(0,sh-footer_height-size.h-margin)
    local widget=WidgetContainer:new{name="verseshelf_return",dimen=Geom:new{x=x,y=y,w=size.w,h=size.h},button}
    function widget:paintTo(bb)button:paintTo(bb,x,y)end
    function widget:handleEvent(event)
        local handled=WidgetContainer.handleEvent(self,event)
        if handled then return handled end
        if event.handler=='onGesture' or event.handler=='onKeyPress' or event.handler=='onKeyRelease' then
            nav.bridge.ui:handleEvent(event)
            return true
        end
    end
    function widget:onCloseWidget()self:free()end
    self.widget=widget
    UIManager:show(widget,'ui',widget.dimen)
end
function Nav:queue()
    if self.pending or self.dead then return end
    self.pending=true
    UIManager:nextTick(function()
        self.pending=false
        if not self.dead then self:sync()end
    end)
end
function Nav:dispose()
    self.dead=true;self:hide()
    for name,original in pairs(self.originals)do
        if self.link[name]==self.wrappers[name]then self.link[name]=original end
    end
    self.bridge.link_back=nil
end
function M.apply(bridge)
    local link=bridge.ui.link
    if not link or type(link.onGoBackLink)~='function' or type(link.addCurrentLocationToStack)~='function' or type(link.compareLocationToCurrent)~='function' then return false end
    if bridge.link_back and bridge.link_back.link==link then bridge.link_back:queue();return true end
    if bridge.link_back then bridge.link_back:dispose()end
    local nav=setmetatable({bridge=bridge,link=link,originals={},wrappers={}},Nav)
    bridge.link_back=nav
    for _,name in ipairs{'addCurrentLocationToStack','onGoBackLink','onGoForwardLink','onClearLocationStack'}do
        if type(link[name])=='function' then
            local original=link[name];nav.originals[name]=original
            local wrapper=function(self,...)
                if name=='addCurrentLocationToStack' or name=='onGoForwardLink' then
                    nav.expired=false;nav.turns=0;nav.last_page=nil
                end
                local result=original(self,...)
                nav:queue()
                return result
            end
            nav.wrappers[name]=wrapper;link[name]=wrapper
        end
    end
    nav:queue();return true
end
return M

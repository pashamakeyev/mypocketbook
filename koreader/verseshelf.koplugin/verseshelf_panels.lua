-- The standard chapter-progress item exposes a method we can specialize per ReaderUI.
-- Never modify the engine's percentage calculation (used by progress bars).
local M={}
function M.chapter_remaining(footer,pageno)
    pageno=pageno or footer.pageno
    local toc=footer.ui.toc
    local total=toc:getChapterPageCount(pageno)
    local left=toc:getChapterPagesLeft(pageno)
    if left==nil then left=footer.ui.document:getTotalPagesLeft(pageno)end
    if type(total)~='number' or total~=total or total<=0 or total==math.huge or type(left)~='number' or left~=left or left==math.huge then return '— / —' end
    total=math.floor(total);left=math.max(0,math.min(total,math.floor(left)))
    return string.format('%d / %d',left,total)
end
function M.apply(bridge)
    local footer=bridge.ui.footer or (bridge.ui.view and bridge.ui.view.footer)
    if not footer or type(footer.getChapterProgress)~='function' then return false end
    if footer._verseshelf_chapter_remaining then return true end
    local original=footer.getChapterProgress
    footer.getChapterProgress=function(self,percentage,pageno)
        if percentage then return original(self,percentage,pageno)end
        local page=pageno or self.pageno
        local value=M.chapter_remaining(self,page)
        local left=tonumber(value:match("^(%d+)"))
        local stats=self.ui.statistics
        if left and stats and (stats.book_read_pages or 0)>0 and stats.avg_time and stats.avg_time>0 then
            value=string.format("Гл. %d стр. ≈%d мин",left,math.ceil(left*stats.avg_time/60))
        elseif left then value="Гл. "..left.." стр."
        else value="" end
        if self.pages and self.pages>0 and page then
            value=value..(value~="" and " · " or "")..math.min(100,math.floor(page*100/self.pages)).."%"
        end
        return value
    end
    footer._verseshelf_chapter_remaining=true
    if footer.onUpdateFooter then footer:onUpdateFooter(true)end
    return true
end
return M

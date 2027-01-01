local M=dofile(arg[1]);local total,left=20,7
local footer={pageno=100,pages=500,ui={toc={getChapterPageCount=function(_,page)assert(page==100 or page==101);return total end,getChapterPagesLeft=function()return left end},document={getTotalPagesLeft=function()return 3 end}},getChapterProgress=function(_,percentage,page)assert(percentage);return (page or 100)/500 end}
assert(M.chapter_remaining(footer)=='7 / 20')
left=0;assert(M.chapter_remaining(footer)=='0 / 20')
left=nil;assert(M.chapter_remaining(footer)=='3 / 20') -- final chapter fallback
left=-2;assert(M.chapter_remaining(footer)=='0 / 20')
left=30;assert(M.chapter_remaining(footer)=='20 / 20')
total=nil;assert(M.chapter_remaining(footer)=='— / —');total=20;left=7
local bridge={ui={footer=footer}};assert(M.apply(bridge));local wrapped=footer.getChapterProgress
assert(footer:getChapterProgress()== 'Гл. 7 стр. · 20%')
footer.ui.statistics={avg_time=30,book_read_pages=5}
assert(footer:getChapterProgress()=='Гл. 7 стр. ≈4 мин · 20%')
assert(footer:getChapterProgress(true,101)==101/500)
assert(M.apply(bridge) and footer.getChapterProgress==wrapped)
assert(M.apply{ui={view={footer=footer}}})
assert(not M.apply{ui={}})
print('Reading panels tests passed: remaining/total chapter, last chapter, bounds, percentages preserved, idempotence')

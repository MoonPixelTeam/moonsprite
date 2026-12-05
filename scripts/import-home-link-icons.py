from pathlib import Path
import re
source=Path(__file__).resolve().parents[1]/"legacy/src/renderer/src/components/HomeWorkspace.tsx"
text=source.read_text(encoding="utf-8")
body=text.split("const homeLinkIconPaths:",1)[1].split("function HomeLinkIcon",1)[0]
icons=re.findall(r"(qq|community|steam|github|language): \{\s*solid: '([^']+)',\s*soft: '([^']+)'",body)
assert len(icons)==5
out=['#pragma once','#include "native_widgets.h"','namespace moon {','// Exact rectangle conversion of HomeWorkspace.tsx homeLinkIconPaths; soft alpha107/255.','struct HomeLinkRect {int x,y,w,h,alpha;};']
for name,solid,soft in icons:
 rects=[]
 for path,alpha in [(solid,255),(soft,107)]:
  for segment in re.findall(r'M[^z]+z',path):
   tokens=re.findall(r'[MmHhVvZz]|-?\d+',segment);i=0;x=y=0;points=[]
   while i<len(tokens):
    command=tokens[i];i+=1
    if command=='M':x=int(tokens[i]);y=int(tokens[i+1]);i+=2;points.append((x,y))
    elif command in 'hH':v=int(tokens[i]);i+=1;x=x+v if command=='h' else v;points.append((x,y))
    elif command in 'vV':v=int(tokens[i]);i+=1;y=y+v if command=='v' else v;points.append((x,y))
    else:assert command=='z'
   xs,ys=zip(*points);a,b,c,d=min(xs),min(ys),max(xs),max(ys);assert 0<=a<c<=11 and 0<=b<d<=11
   rects.append((a,b,c-a,d-b,alpha))
 out.append('inline constexpr HomeLinkRect homeLink_'+name+'[]{'+','.join('{'+','.join(map(str,r))+'}' for r in rects)+'};')
out+=['inline void drawHomeLink(ui::Graphics& g,int kind,gfx::Point at,gfx::Color color){auto draw=[&](const auto& rects){for(const auto& r:rects)g.fillRect(gfx::rgba(gfx::getr(color),gfx::getg(color),gfx::getb(color),gfx::geta(color)*r.alpha/255),{at.x+r.x,at.y+r.y,r.w,r.h});};switch(kind){case 0:draw(homeLink_qq);break;case 1:draw(homeLink_community);break;case 2:draw(homeLink_steam);break;case 3:draw(homeLink_github);break;case 4:draw(homeLink_language);break;}}','}']
target=Path(__file__).resolve().parents[1]/"src/home_link_icons.h"
target.write_text('\n'.join(out)+'\n',encoding="utf-8")
print('5 legacy home link icons converted, exact rectangle positions and alpha retained')

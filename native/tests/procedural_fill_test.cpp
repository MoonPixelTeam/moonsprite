#include "pattern_fill.h"
#include "document.h"
#include <sstream>
#include <iostream>
#include <stdexcept>
using namespace moon;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
struct Case {int kind;procedural::Settings settings;int mode;std::uint32_t digest;};
// Actual legacy brushes.ts + tools-pixel-edit.ts, sampled outside one 64px tile.
static const Case cases[]={
{0,{17,1,50,50,0},0,1647398605u},
{0,{17,1,50,50,0},1,3135875068u},
{0,{17,1,50,50,0},2,2135047688u},
{0,{17,1,50,50,0},3,2750322939u},
{0,{0,1,5,0,0},0,4021180146u},
{0,{0,1,5,0,0},1,191341061u},
{0,{0,1,5,0,0},2,1781885238u},
{0,{0,1,5,0,0},3,2472381288u},
{0,{9999,12,95,100,180},0,3716198700u},
{0,{9999,12,95,100,180},1,588944893u},
{0,{9999,12,95,100,180},2,3938546155u},
{0,{9999,12,95,100,180},3,387964933u},
{1,{31,18,3,45,0},0,924251974u},
{1,{31,18,3,45,0},1,3056525279u},
{1,{31,18,3,45,0},2,2148189235u},
{1,{31,18,3,45,0},3,3804962885u},
{1,{0,4,1,0,0},0,3267885290u},
{1,{0,4,1,0,0},1,1821978726u},
{1,{0,4,1,0,0},2,562658668u},
{1,{0,4,1,0,0},3,3561686080u},
{1,{9999,64,5,100,180},0,3149539590u},
{1,{9999,64,5,100,180},1,3036199940u},
{1,{9999,64,5,100,180},2,528546843u},
{1,{9999,64,5,100,180},3,4226712048u},
{2,{71,12,38,70,0},0,3732492649u},
{2,{71,12,38,70,0},1,4089445689u},
{2,{71,12,38,70,0},2,3251420207u},
{2,{71,12,38,70,0},3,2660027329u},
{2,{0,4,0,0,0},0,2845526101u},
{2,{0,4,0,0,0},1,1200483755u},
{2,{0,4,0,0,0},2,4089477240u},
{2,{0,4,0,0,0},3,3796934378u},
{2,{9999,40,100,100,180},0,83123242u},
{2,{9999,40,100,100,180},1,890469171u},
{2,{9999,40,100,100,180},2,4203099454u},
{2,{9999,40,100,100,180},3,4059067378u},
{3,{103,9,35,28,90},0,3929162485u},
{3,{103,9,35,28,90},1,1338084072u},
{3,{103,9,35,28,90},2,1927837519u},
{3,{103,9,35,28,90},3,1611080698u},
{3,{0,2,0,0,0},0,2291230109u},
{3,{0,2,0,0,0},1,2291230109u},
{3,{0,2,0,0,0},2,328096285u},
{3,{0,2,0,0,0},3,328096285u},
{3,{9999,32,100,100,180},0,1888580960u},
{3,{9999,32,100,100,180},1,1388540247u},
{3,{9999,32,100,100,180},2,3018480652u},
{3,{9999,32,100,100,180},3,3102803936u},
};
int main(){try{
 for(const auto& test:cases){PatternFillOptions p;p.brushes={makeProceduralFillBrush(test.kind,test.settings)};p.blackPoint=11;p.whitePoint=239;p.threshold=143;p.thresholdMode=test.mode%2;p.invert=test.mode>=2;p.proceduralAntialias=test.mode>=2;p.proceduralAntialiasStrength=test.mode==2?20:100;
  PatternFillSampler sampler(p,0xffffffff,0,0,-9,-5,92,76);std::uint32_t hash=2166136261u;for(int y=-5;y<71;++y)for(int x=-9;x<83;++x)hash=(hash^std::uint32_t(sampler.sample(x,y).coverage))*16777619u;
  if(hash!=test.digest)throw std::runtime_error("Legacy sampler mismatch kind="+std::to_string(test.kind)+" mode="+std::to_string(test.mode)+" seed="+std::to_string(test.settings.seed)+" actual="+std::to_string(hash)+" expected="+std::to_string(test.digest));
 }
 for(int k=0;k<4;++k){PatternFillOptions p;p.proceduralSettings[k]=procedural::defaults()[k];p.brushes={makeProceduralFillBrush(k,p.proceduralSettings[k])};p.proceduralAntialias=true;p.proceduralAntialiasStrength=70;
  Document d(83,7);d.previewSelection(SelectionMask{1,1,81,5,{}});CHECK(d.fillPatternPixels({2,2},0x80123456,p,{}));auto after=d.pixels();CHECK(d.historyPosition()==1);d.undo();CHECK(d.pixels()==std::vector<Pixel>(581));d.redo();CHECK(d.pixels()==after);
  std::stringstream file;writeProceduralFillSettings(file,p);PatternFillOptions restored;readProceduralFillSettings(file,restored);CHECK(restored.proceduralSettings[k].seed==p.proceduralSettings[k].seed&&restored.proceduralAntialiasStrength==70);
 }
 PatternFillOptions intact;intact.proceduralSettings[0].seed=42;std::stringstream bad("procedural-fill-v1 1 20");bool rejected=false;try{readProceduralFillSettings(bad,intact);}catch(...){rejected=true;}CHECK(rejected&&intact.proceduralSettings[0].seed==42);
 std::stringstream old;readProceduralFillSettings(old,intact);CHECK(intact.proceduralSettings[0].seed==42);
 std::cout<<"48 actual legacy procedural sampler cases and fill/history/settings passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

#pragma once
#include "timeline_model.h"
#include "raster_color_context.h"
#include "layer_blend.h"
#include "layer_style_coverage.h"
#include <array>
#include <cstdlib>
#include <string_view>
#include <unordered_map>
namespace moon {
// Port of legacy layer-styles.ts strokeKernels/outsideStrokeSample/
// innerStrokeCoverage and outline-settings.ts resolveOutlineStrokeColor.
enum class LayerStylePart {Shadow,OuterStroke,ColorOverlay,GradientMap,GradientOverlay,InnerGlow,InnerStroke};
using LayerStyleParts=std::array<timeline::Pixel,7>;
class LayerStyleSampler {
 const RasterColorContext* colors_=nullptr;bool visible_=false,reference_=false;double gradientCos_=1,gradientSin_=0,gradientExtent_=.5;
 struct Offset{int x,y,d;};struct Kernel{std::vector<Offset> outside,inside;};std::shared_ptr<const Kernel> kernel_;std::optional<timeline::ColorOverlayStyle> style_;std::optional<GradientMapSampler> map_;
 static int direction(int x,int y){return y<0?(x<0?0:x>0?2:1):y>0?(x<0?5:x>0?7:6):x<0?3:x>0?4:-1;}
 timeline::Pixel strokeColor(timeline::Pixel reference)const{const auto& s=style_->stroke;auto c=s.color;if((s.smartHue||s.followOpacity)&&(reference>>24)){if(s.followOpacity)c=(c&0xffffff)|(timeline::Pixel(std::floor((c>>24)*double(reference>>24)/255.+.5))<<24);if(s.smartHue){auto out=c&0xff000000;const double multiplier=1-std::clamp(s.darkness,0,100)/100.;for(int shift:{0,8,16})out|=timeline::Pixel(std::floor(((reference>>shift)&255)*multiplier+.5))<<shift;c=colors_?colors_->styleColor(out):out;}}return c;}
 static timeline::Pixel overlay(timeline::Pixel p,timeline::Pixel color){if(!(p>>24))return p;const double a=(color>>24)/255.;auto out=p&0xff000000;for(int shift:{0,8,16})out|=timeline::Pixel(std::floor(((p>>shift)&255)+double(int((color>>shift)&255)-int((p>>shift)&255))*a+.5))<<shift;return out;}
 timeline::Pixel gradient(timeline::Pixel p,int x,int y,int gx,int gy,int width,int height,timeline::Pixel* effect)const{if(reference_)return timeline::applyGradientOverlay(p,style_,x,y,gx,gy,width,height,effect);if(!(p>>24)||!style_->gradientEnabled)return p;const auto& s=*style_;const double lx=width<=1?.5:double(x-gx)/(width-1),ly=height<=1?.5:double(y-gy)/(height-1),t=std::clamp(.5+((lx-.5)*gradientCos_+(ly-.5)*gradientSin_)/(2*gradientExtent_),0.,1.);auto a=s.gradientFrom,b=s.gradientTo;if(!(a>>24)&&(b>>24))a=(a&0xff000000)|(b&0xffffff);if((a>>24)&&!(b>>24))b=(b&0xff000000)|(a&0xffffff);const auto color=s.gradientDither?(t>=(gradientDitherStage(s.gradientDither,x,y)+.5)/gradientDitherCount(s.gradientDither)?b:a):gradientInterpolate(a,b,t);if(effect)*effect=color;return overlay(p,color);}

public:
 explicit LayerStyleSampler(std::optional<timeline::ColorOverlayStyle> style,const RasterColorContext* colors=nullptr):colors_(colors),style_(colors?colors->mappedStyle(std::move(style)):std::move(style)){visible_=timeline::styleVisible(style_);static const bool reference=std::getenv("MOONSPRITE_STYLE_SCALAR_REFERENCE")!=nullptr;reference_=reference;if(visible_&&style_->gradientEnabled){const double angle=style_->gradientAngle*3.14159265358979323846/180.;gradientCos_=std::cos(angle);gradientSin_=std::sin(angle);gradientExtent_=std::max(std::numeric_limits<double>::epsilon(),(std::abs(gradientCos_)+std::abs(gradientSin_))/2);}if(style_&&style_->enabled&&style_->gradientMapEnabled)map_.emplace(style_->gradientMap);if(!style_||!style_->enabled||!style_->stroke.enabled)return;const auto& s=style_->stroke;const unsigned key=unsigned(s.size)|(unsigned(s.kernel)<<7)|(s.directions<<9);static thread_local std::vector<std::pair<unsigned,std::shared_ptr<const Kernel>>> cache;for(const auto& entry:cache)if(entry.first==key){kernel_=entry.second;return;}auto compiled=std::make_shared<Kernel>();for(int y=-s.size;y<=s.size;++y)for(int x=-s.size;x<=s.size;++x){if((!x&&!y)||(s.kernel==0&&x*x+y*y>s.size*s.size)||(s.kernel==2&&y)||(s.kernel==3&&x))continue;const int outer=direction(-x,-y),inner=direction(x,y);if(outer>=0&&(s.directions&(1u<<outer)))compiled->outside.push_back({x,y,x*x+y*y});if(inner>=0&&(s.directions&(1u<<inner)))compiled->inside.push_back({x,y,x*x+y*y});}kernel_=compiled;if(cache.size()>=32)cache.erase(cache.begin());cache.emplace_back(key,kernel_);}
 template<class Read> timeline::Pixel sample(timeline::Pixel source,int x,int y,int gx,int gy,int width,int height,const Read& read,LayerStyleParts* parts=nullptr,StyleCoverageAt coverageValues={})const{
  using timeline::Pixel;if(parts)parts->fill(0);auto part=[&](LayerStylePart id,Pixel color){if(parts)(*parts)[std::size_t(id)]=color;};auto offsetRead=[&](const Offset& o){const auto wx=std::int64_t(x)+o.x,wy=std::int64_t(y)+o.y;return wx<std::numeric_limits<int>::min()||wx>std::numeric_limits<int>::max()||wy<std::numeric_limits<int>::min()||wy>std::numeric_limits<int>::max()?Pixel(0):read(int(wx),int(wy));};if(!visible_)return source;auto finish=[&](Pixel p){return colors_?colors_->styleColor(p):p;};const auto& s=style_->stroke;Pixel backdrop=0;
  // Legacy shadowCoverage: Chebyshev falloff and maximum source alpha,
  // source mask already applied, source-occupied pixels receive no shadow.
  if(!(source>>24)&&style_->shadow.enabled){const auto& shadow=style_->shadow;auto safeRead=[&](int dx,int dy){const auto wx=std::int64_t(x)-shadow.offsetX+dx,wy=std::int64_t(y)-shadow.offsetY+dy;return wx<std::numeric_limits<int>::min()||wx>std::numeric_limits<int>::max()||wy<std::numeric_limits<int>::min()||wy>std::numeric_limits<int>::max()?Pixel(0):read(int(wx),int(wy));};double coverage=0;if(coverageValues.shadow>=0)coverage=coverageValues.shadow;else if(!shadow.blur)coverage=(safeRead(0,0)>>24)/255.;else if(reference_)for(int oy=-shadow.blur;oy<=shadow.blur&&coverage<1;++oy)for(int ox=-shadow.blur;ox<=shadow.blur;++ox){const auto alpha=(safeRead(ox,oy)>>24)/255.;coverage=std::max(coverage,alpha*(1-double(std::max(std::abs(ox),std::abs(oy)))/(shadow.blur+1)));if(coverage>=1)break;}
   else for(int radius=0;radius<=shadow.blur;++radius){const double weight=1-double(radius)/(shadow.blur+1);if(coverage>=weight)break;unsigned maximum=0;if(!radius)maximum=safeRead(0,0)>>24;else{for(int offset=-radius;offset<=radius&&maximum<255;++offset){maximum=std::max(maximum,safeRead(offset,-radius)>>24);maximum=std::max(maximum,safeRead(offset,radius)>>24);}for(int offset=-radius+1;offset<radius&&maximum<255;++offset){maximum=std::max(maximum,safeRead(-radius,offset)>>24);maximum=std::max(maximum,safeRead(radius,offset)>>24);}}coverage=std::max(coverage,(maximum/255.)*weight);}const Pixel color=shadow.smart?Pixel(std::floor(255*std::clamp(shadow.darkness,0,100)/100.+.5))<<24:shadow.color;backdrop=(color&0xffffff)|(Pixel(std::floor((color>>24)*std::clamp(coverage,0.,1.)+.5))<<24);if(!(backdrop>>24))backdrop=0;part(LayerStylePart::Shadow,backdrop);}

  if(!(source>>24)&&s.enabled&&s.position!=0){unsigned maximum=0;Pixel reference=0;int distance=std::numeric_limits<int>::max();if(coverageValues.outside>=0)maximum=coverageValues.outside>0?255:0;else for(const auto& o:kernel_->outside){const auto p=offsetRead(o);maximum=std::max(maximum,p>>24);if((s.smartHue||s.followOpacity)&&(p>>24)&&(o.d<distance||(o.d==distance&&(p>>24)<(reference>>24)))){reference=p;distance=o.d;}if(!s.smartHue&&!s.followOpacity&&maximum)break;if(!s.smartHue&&maximum==255)break;}if(maximum){part(LayerStylePart::OuterStroke,strokeColor(reference));return finish(blendLayerPixel(backdrop,strokeColor(reference),1,LayerBlendMode::Normal));}return finish(backdrop);}
  if(!(source>>24)){if(!s.enabled&&!style_->overlayEnabled&&!style_->gradientEnabled&&!style_->gradientMapEnabled&&style_->shadow.enabled&&!(backdrop>>24))return Pixel(0);return finish(backdrop);}if(style_->overlayEnabled)part(LayerStylePart::ColorOverlay,style_->color);auto styled=style_->overlayEnabled?overlay(source,style_->color):source;if(map_){styled=(*map_)(styled,x,y);part(LayerStylePart::GradientMap,styled|0xff000000);}Pixel gradient=0;styled=this->gradient(styled,x,y,gx,gy,width,height,&gradient);part(LayerStylePart::GradientOverlay,gradient);
  if(style_->innerGlow.enabled){const auto& glow=style_->innerGlow;double coverage=std::max(0.,coverageValues.glow);if(coverageValues.glow<0)for(int distance=1;distance<=glow.size;++distance){double transparent=0;for(int offset=-distance;offset<=distance;++offset){transparent=std::max(transparent,1-(offsetRead({offset,-distance,0})>>24)/255.);transparent=std::max(transparent,1-(offsetRead({offset,distance,0})>>24)/255.);if(offset>-distance&&offset<distance){transparent=std::max(transparent,1-(offsetRead({-distance,offset,0})>>24)/255.);transparent=std::max(transparent,1-(offsetRead({distance,offset,0})>>24)/255.);}}if(transparent>0){coverage=transparent*(glow.size-distance+1)/glow.size;break;}}const double amount=std::clamp((glow.color>>24)/255.*coverage,0.,1.);part(LayerStylePart::InnerGlow,(glow.color&0xffffff)|(Pixel(std::floor((glow.color>>24)*coverage+.5))<<24));if(amount>0){Pixel result=styled&0xff000000;for(int shift:{0,8,16}){const double base=(styled>>shift)&255,target=(glow.color>>shift)&255;result|=Pixel(std::floor(base+(target-base)*amount+.5))<<shift;}styled=result;}}
  if((styled>>24)&&s.enabled&&s.position!=1){bool covered=s.followOpacity||coverageValues.inside>0;if(coverageValues.inside<0)for(const auto& o:kernel_->inside)if(!(offsetRead(o)>>24)){covered=true;break;}if(covered){const auto color=strokeColor(styled);part(LayerStylePart::InnerStroke,color);styled=overlay(styled,color);}}return finish(styled);
 }
};
inline int layerStyleHalo(const std::optional<timeline::ColorOverlayStyle>& style){if(!style||!style->enabled)return 0;return std::max({style->stroke.enabled?style->stroke.size:0,style->shadow.enabled?std::max(std::abs(style->shadow.offsetX),std::abs(style->shadow.offsetY))+style->shadow.blur:0,style->innerGlow.enabled?style->innerGlow.size:0});}
inline bool layerStyleNeedsSampling(const std::optional<timeline::ColorOverlayStyle>& style){return layerStyleHalo(style)>0||(style&&style->enabled&&style->gradientMapEnabled);}
// Compute the output margins once, then apply them to each source patch.
struct LayerStyleDamage {
  std::int64_t left=0, top=0, right=0, bottom=0;
  bool fullCanvas=false;

  bool expands() const { return left || top || right || bottom; }

  template<class Region> Region bounds(Region region,int width,int height) const {
    if(fullCanvas)return {0,0,width,height};
    if(region.empty())return region;
    const auto l=std::clamp<std::int64_t>(region.x-left,0,width);
    const auto t=std::clamp<std::int64_t>(region.y-top,0,height);
    const auto r=std::clamp<std::int64_t>(std::int64_t(region.x)+region.w+right,0,width);
    const auto b=std::clamp<std::int64_t>(std::int64_t(region.y)+region.h+bottom,0,height);
    return {int(l),int(t),int(r-l),int(b-t)};
  }

  void include(const LayerStyleDamage& other) {
    left=std::max(left,other.left);
    top=std::max(top,other.top);
    right=std::max(right,other.right);
    bottom=std::max(bottom,other.bottom);
  }

  void expand(const std::optional<timeline::ColorOverlayStyle>& value) {
    if(!value||!value->enabled)return;
    const auto& style=*value;
    LayerStyleDamage margin;
    const auto radius=std::max(style.stroke.enabled?style.stroke.size:0,
                               style.innerGlow.enabled?style.innerGlow.size:0);
    margin.include({radius,radius,radius,radius});
    if(style.shadow.enabled){
      const auto x=std::int64_t(style.shadow.offsetX), y=std::int64_t(style.shadow.offsetY);
      const auto blur=style.shadow.blur;
      margin.include({blur-x,blur-y,blur+x,blur+y});
    }
    left+=margin.left;
    top+=margin.top;
    right+=margin.right;
    bottom+=margin.bottom;
  }
};

inline LayerStyleDamage layerStyleDamage(const timeline::State& state) {
  LayerStyleDamage result;
  auto spatial=[](const auto& owner){
    const auto& style=owner.layerStyles;
    return style&&style->enabled&&(style->stroke.enabled||style->shadow.enabled||style->innerGlow.enabled);
  };
  auto groupGradient=[](const auto& group){
    const auto& style=group.layerStyles;
    return style&&style->enabled&&style->gradientEnabled;
  };
  if(std::any_of(state.groups.begin(),state.groups.end(),groupGradient)){
    result.fullCanvas=true;
    return result;
  }
  if(std::none_of(state.groups.begin(),state.groups.end(),spatial)){
    for(const auto& layer:state.layers){
      LayerStyleDamage margin;
      margin.expand(layer.layerStyles);
      result.include(margin);
    }
    return result;
  }

  // Legacy invalidation passes each child's affected output through its parents.
  std::unordered_map<std::string_view,const timeline::Group*> groups;
  for(const auto& group:state.groups)groups.emplace(group.id,&group);
  auto accumulate=[&](const auto& owner,const std::optional<std::string>& parentId){
    LayerStyleDamage margin;
    margin.expand(owner.layerStyles);
    auto parent=&parentId;
    auto remaining=groups.size();
    while(*parent&&remaining--){
      const auto found=groups.find(**parent);
      if(found==groups.end())break;
      margin.expand(found->second->layerStyles);
      parent=&found->second->parentGroupId;
    }
    result.include(margin);
  };
  for(const auto& layer:state.layers)accumulate(layer,layer.groupId);
  // Group masks can be the source of damage too.
  for(const auto& group:state.groups)accumulate(group,group.parentGroupId);
  return result;
}

template<class Region> Region layerStyleDamageBounds(const timeline::State& state,Region region,int width,int height){
  return layerStyleDamage(state).bounds(region,width,height);
}

}

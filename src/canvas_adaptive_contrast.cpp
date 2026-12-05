#include "canvas_adaptive_contrast.h"
#include "ui/paint.h"
#include "os/skia/skia_surface.h"
#include "include/effects/SkRuntimeEffect.h"
#include "include/core/SkString.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/core/SkImage.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkSamplingOptions.h"
#include <cmath>
#include <stdexcept>
namespace moon {
static void paintAdaptiveContrast(ui::Graphics&,gfx::Path&,float,bool,const std::vector<gfx::Rect>*,sk_sp<SkShader>,sk_sp<SkShader>,std::optional<std::pair<gfx::Color,gfx::Color>>);
void drawBrushPreviewOutline(ui::Graphics& g,gfx::Path& path,float width,std::optional<gfx::Color> color,sk_sp<SkShader> artwork,std::optional<std::pair<gfx::Color,gfx::Color>> checker){
 if(path.isEmpty())return;const auto matrix=g.matrix();const float sx=std::hypot(matrix.getScaleX(),matrix.getSkewY()),sy=std::hypot(matrix.getSkewX(),matrix.getScaleY());
 path.offset(sx>0&&int(std::floor(width*sx+.5))%2?.5f/sx:0,sy>0&&int(std::floor(width*sy+.5))%2?.5f/sy:0);
 if(color){ui::Paint paint(*color);paint.style(ui::Paint::Stroke);paint.strokeWidth(width);paint.antialias(true);g.drawPath(path,paint);}else paintAdaptiveContrast(g,path,width,false,nullptr,{},std::move(artwork),checker);
}

namespace {
sk_sp<SkRuntimeEffect> contrastEffect(){
 static const auto effect=[] {
  const auto result=SkRuntimeEffect::MakeForShader(SkString(R"(
   uniform shader backdrop;
   half4 main(float2 p) {
    half4 dst=backdrop.eval(p);
    if (dst.a <= 0) return dst;
    float3 bytes=floor(float3(dst.rgb)/float(dst.a)*255.0+0.5);
    float gray=floor(dot(bytes,float3(0.2126,0.7152,0.0722))+0.5);
    // The original RGBA8 filter chain rounds grayscale/brightness before
    // contrast. Its literal is just below 51/58, so byte ties round downward.
    float brightness=floor((gray*51.0+28.0)/58.0)/255.0;
    float value=1.0-clamp((brightness-0.5)*10000.0+0.5,0.0,1.0);
    return half4(float3(value*float(dst.a)),dst.a);
   }
  )"));
  if(!result.effect)throw std::runtime_error("Adaptive contrast effect: "+std::string(result.errorText.c_str()));return result.effect;
 }();return effect;
}
sk_sp<SkShader> masked(sk_sp<SkShader> color,sk_sp<SkShader> mask){
 return SkShaders::Blend(SkBlendMode::kDstIn,color,mask);
}
sk_sp<SkImage> snapshot(os::SkiaSurface& surface,SkIRect crop){
 SkPixmap pixels;
 if(surface.canvas().peekPixels(&pixels)){
  // Same 25% capacity policy as legacy adaptiveSurface. A SkSurface snapshot
  // remains immutable through Skia COW when the reusable crop is written again.
  static thread_local sk_sp<SkSurface> buffer;
  int w=buffer?std::max(buffer->width(),crop.width()):crop.width(),h=buffer?std::max(buffer->height(),crop.height()):crop.height();
  if(std::uint64_t(w)*h>std::uint64_t(crop.width())*crop.height()*1.25){w=crop.width();h=crop.height();}
  if(!buffer||buffer->width()!=w||buffer->height()!=h||buffer->imageInfo().colorType()!=pixels.colorType()||buffer->imageInfo().alphaType()!=pixels.alphaType()||!SkColorSpace::Equals(buffer->imageInfo().colorSpace(),pixels.colorSpace()))buffer=SkSurfaces::Raster(pixels.info().makeWH(w,h));
  if(!buffer)throw std::bad_alloc();SkPixmap subset;if(!pixels.extractSubset(&subset,crop))throw std::runtime_error("Invalid adaptive contrast crop");buffer->writePixels(subset,0,0);return buffer->makeImageSnapshot(SkIRect::MakeWH(crop.width(),crop.height()));
 }
 if(auto* backing=surface.canvas().getSurface())return backing->makeImageSnapshot(crop);
 throw std::runtime_error("Adaptive contrast needs a native canvas backing");
}
}
static void paintAdaptiveContrast(ui::Graphics& g,gfx::Path& path,float width,bool fill,const std::vector<gfx::Rect>* rectangles=nullptr,sk_sp<SkShader> mask={},sk_sp<SkShader> artwork={},std::optional<std::pair<gfx::Color,gfx::Color>> checker={}){
 if(path.isEmpty()||!std::isfinite(width)||(!fill&&width<=0))return;
 auto* surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface());if(!surface)throw std::runtime_error("Adaptive contrast requires the configured Skia renderer");
 const auto total=SkMatrix::Concat(SkMatrix::Translate(float(g.getInternalDeltaX()),float(g.getInternalDeltaY())),g.matrix().skMatrix());
 auto box=total.mapRect(path.skPath().getBounds());const float scale=std::hypot(std::hypot(total.getScaleX(),total.getSkewY()),std::hypot(total.getSkewX(),total.getScaleY()));box.outset(width*.5f*scale+2,width*.5f*scale+2);SkIRect crop;box.roundOut(&crop);
 if(!crop.intersect(surface->canvas().getDeviceClipBounds())||!crop.intersect(SkIRect::MakeWH(surface->width(),surface->height())))return;
 if(std::uint64_t(crop.width())*crop.height()>64ull*1024*1024)throw std::length_error("Adaptive contrast crop exceeds native pixel budget");
 os::SurfaceLock lock(surface);SkMatrix inverse;if(!total.invert(&inverse))return;
 const auto local=SkMatrix::Concat(inverse,SkMatrix::Translate(float(crop.x()),float(crop.y())));
 sk_sp<SkShader> backdrop;
 if(artwork)backdrop=SkShaders::Blend(SkBlendMode::kSrcOver,SkShaders::Color(SK_ColorWHITE),artwork);
 else{auto image=snapshot(*surface,crop);if(!image)throw std::bad_alloc();backdrop=image->makeShader(SkTileMode::kDecal,SkTileMode::kDecal,SkSamplingOptions(SkFilterMode::kNearest),&local);}
 if(checker&&artwork){
  static const auto effect=SkRuntimeEffect::MakeForShader(SkString(R"(uniform shader art;uniform shader screen;uniform float3 light;uniform float3 dark;half4 main(float2 p){half4 c=screen.eval(p);float3 rgb=c.a>0?float3(c.rgb)/float(c.a):float3(1);bool tile=all(lessThan(abs(rgb-light),float3(0.008)))||all(lessThan(abs(rgb-dark),float3(0.008)));return tile?art.eval(p):c;})")).effect;
  auto image=snapshot(*surface,crop);auto actual=image->makeShader(SkTileMode::kDecal,SkTileMode::kDecal,SkSamplingOptions(SkFilterMode::kNearest),&local);
  SkRuntimeShaderBuilder builder(effect);builder.child("art")=backdrop;builder.child("screen")=actual;auto rgb=[](gfx::Color c){return SkV3{gfx::getr(c)/255.f,gfx::getg(c)/255.f,gfx::getb(c)/255.f};};builder.uniform("light")=rgb(checker->first);builder.uniform("dark")=rgb(checker->second);backdrop=builder.makeShader();
 }
 const SkRuntimeEffect::ChildPtr children[]={backdrop};auto shader=contrastEffect()->makeShader(nullptr,children);if(!shader)throw std::runtime_error("Cannot create adaptive contrast shader");if(mask)shader=masked(shader,mask);
 ui::Paint paint;paint.style(fill?ui::Paint::Fill:ui::Paint::Stroke);paint.strokeWidth(width);paint.antialias(true);paint.skPaint().setShader(shader);if(rectangles){for(const auto& rect:*rectangles){gfx::Path cell;cell.rect(rect);g.drawPath(cell,paint);}}else g.drawPath(path,paint);
 // Graphics::drawPath's default 1px dirty inflation is too small for wider,
 // transformed strokes; invalidate the actual cropped physical region too.
 g.invalidate({crop.x()-g.getInternalDeltaX(),crop.y()-g.getInternalDeltaY(),crop.width(),crop.height()});
}
void drawCanvasAdaptiveContrast(ui::Graphics& g,gfx::Path& path,float width,sk_sp<SkShader> artwork){paintAdaptiveContrast(g,path,width,false,nullptr,{},artwork);}
void fillCanvasAdaptiveContrast(ui::Graphics& g,gfx::Path& path,sk_sp<SkShader> artwork){paintAdaptiveContrast(g,path,0,true,nullptr,{},artwork);}
void fillCanvasAdaptiveContrast(ui::Graphics& g,const std::vector<gfx::Rect>& rectangles,sk_sp<SkShader> artwork){gfx::Path path;for(const auto& r:rectangles)path.rect(r);paintAdaptiveContrast(g,path,0,true,&rectangles,{},artwork);}

void drawCanvasAdaptiveMask(ui::Graphics& g,sk_sp<SkImage> image,gfx::RectF target,std::optional<gfx::Color> color,sk_sp<SkShader> artwork,std::optional<std::pair<gfx::Color,gfx::Color>> checker){
 if(!image||target.w<=0||target.h<=0)return;const auto local=SkMatrix::MakeAll(target.w/image->width(),0,target.x,0,target.h/image->height(),target.y,0,0,1);auto mask=image->makeShader(SkTileMode::kClamp,SkTileMode::kClamp,SkSamplingOptions(SkFilterMode::kNearest),&local);
 if(color){ui::Paint paint;paint.style(ui::Paint::Fill);paint.antialias(true);const auto c=*color;paint.skPaint().setShader(masked(SkShaders::Color(SkColorSetARGB(gfx::geta(c),gfx::getr(c),gfx::getg(c),gfx::getb(c))),mask));gfx::Path path;path.skPath().addRect(SkRect::MakeXYWH(target.x,target.y,target.w,target.h));g.drawPath(path,paint);return;}
 gfx::Path path;path.skPath().addRect(SkRect::MakeXYWH(target.x,target.y,target.w,target.h));paintAdaptiveContrast(g,path,0,true,nullptr,mask,artwork,checker);
}

}

#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include "ui/timer.h"
#include <functional>
#include <map>
#include <memory>

namespace moon::editor {
enum class LayerPropertyField {Name,Opacity,Blend,Color,Description,Cumulative};
class LayerPropertyPreview final:public ui::Property {
 ui::Timer timer_;
 std::map<LayerPropertyField,std::function<void()>> pending_;
 std::function<void()> notify_;
 bool armed_=false;
public:
 std::size_t targets=1;
 bool dragging=false;
 std::function<bool()> valid;
 LayerPropertyPreview(ui::Widget* owner,std::function<void()> notify):ui::Property("moonsprite.layer-property-preview"),timer_(16,owner),notify_(std::move(notify)){timer_.Tick.connect([this]{flush();});}
 ~LayerPropertyPreview(){timer_.stop();}
 void flush(bool notify=true){timer_.stop();armed_=false;auto pending=std::move(pending_);pending_.clear();if(valid&&!valid())return;for(auto& entry:pending)entry.second();if(notify&&!pending.empty()&&notify_)notify_();}
 void submit(LayerPropertyField field,std::function<void()> apply){
  if(valid&&!valid())return;
  const bool frame=field==LayerPropertyField::Opacity&&dragging;
  const bool deferred=frame||(targets>1&&field!=LayerPropertyField::Color&&field!=LayerPropertyField::Blend);
  if(!deferred){flush(false);apply();if(notify_)notify_();return;}
  pending_[field]=std::move(apply);
  if(!frame||!armed_||timer_.interval()!=16){timer_.stop();timer_.setInterval(frame?16:40);armed_=true;timer_.start();}
 }
 void finish(){dragging=false;flush();}
};
inline std::shared_ptr<LayerPropertyPreview> layerPropertyPreview(ui::Widget& owner){return std::dynamic_pointer_cast<LayerPropertyPreview>(owner.getProperty("moonsprite.layer-property-preview"));}
inline void previewLayerProperty(ui::Widget& owner,LayerPropertyField field,std::function<void()> apply){if(auto state=layerPropertyPreview(owner))state->submit(field,std::move(apply));else apply();}
inline void flushLayerPropertyPreview(ui::Widget& owner,bool notify=false){if(auto state=layerPropertyPreview(owner))state->flush(notify);}
}

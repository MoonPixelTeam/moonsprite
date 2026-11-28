#include "document_snapshot.h"
#include "raster_geometry.h"
#include <algorithm>
#include <type_traits>
namespace moon {
DocumentSnapshot::DocumentSnapshot(const Document& d,std::string newProjectId)
 :raster_(d.timeline().state()),identity_(d.identity()),revision_(d.revision()),contentRevision_(d.contentRevision()),width_(d.width()),height_(d.height()),loop_(d.animationLoop()),projectId_(d.projectId().empty()?std::move(newProjectId):d.projectId()),layer_(d.layer().id),frame_(d.frame().id),name_(d.name()),palette_(d.palette()),symmetry_(d.storedSymmetryCenter()),archive_(d.sourceArchive()){
  pixelFormat_=d.pixelFormat();colorMode_=d.colorMode();outline_=d.outlineSettings();panel_=d.layerPanelState();timelapse_=d.timelapseSettings();references_=d.referenceImages();canvasReferences_=d.canvasReferences();slices_=d.slices();information_=d.projectInformation();
  showPixelGrid_=d.showPixelGrid();showCustomGrid_=d.showCustomGrid();customGrid_=d.customGrid();
  for(const auto& resource:d.projectBrushes()){
    ProjectBrushResource copy;copy.metadata=resource.metadata;const auto& b=resource.brush;
    copy.brush.width=b.width;copy.brush.height=b.height;copy.brush.sourceX=b.sourceX;copy.brush.sourceY=b.sourceY;copy.brush.intrinsicSize=b.intrinsicSize;brushes_.push_back(std::move(copy));
  }
  for(const auto& layer:d.timeline().state().layers)layerGeometry_.emplace(layer.id,d.displayedLayerGeometry(layer.id));
}
bool DocumentSnapshot::matches(const Document& d)const{for(const auto& layer:d.timeline().state().layers){const auto found=layerGeometry_.find(layer.id);if(found==layerGeometry_.end()||found->second!=d.displayedLayerGeometry(layer.id))return false;}const auto center=d.storedSymmetryCenter();return !d.active() && pixelFormat_==d.pixelFormat() && colorMode_==d.colorMode() && identity_==d.identity() && revision_==d.revision() && contentRevision_==d.contentRevision() && symmetry_.x==center.x && symmetry_.y==center.y && loop_==d.animationLoop() && showPixelGrid_==d.showPixelGrid() && showCustomGrid_==d.showCustomGrid() && customGrid_==d.customGrid() && panel_==d.layerPanelState() && raster_.matches(d.timeline().state());}
bool DocumentSnapshot::advance(const Document& d,std::chrono::steady_clock::time_point deadline){
  const auto progress=advanceChecked(d,deadline);
  if(progress==Progress::SourceChanged)throw std::logic_error("Document changed during snapshot");
  return progress==Progress::Complete;
}
DocumentSnapshot::Progress DocumentSnapshot::advanceChecked(const Document& d,std::chrono::steady_clock::time_point deadline){
  const bool allowProgress=std::chrono::steady_clock::now()<deadline;
  if(!matches(d))return Progress::SourceChanged;
  if(complete_)return Progress::Complete;
  const auto before=raster_.copiedPixels();
  if(!raster_.advanceValidated(d.timeline().state(),deadline,RasterSnapshot::tickPixels,allowProgress))return Progress::Pending;
  auto remaining=(RasterSnapshot::tickPixels-(raster_.copiedPixels()-before))*sizeof(Pixel);
  bool allowBrushProgress=allowProgress&&raster_.copiedPixels()==before;
  while(brush_<brushes_.size()){
    if(!remaining || (std::chrono::steady_clock::now()>=deadline&&!allowBrushProgress))return Progress::Pending;
    allowBrushProgress=false;
    auto& target=brushes_[brush_].brush;const auto& source=d.projectBrushes().at(brush_).brush;
    auto copy=[&](auto& dest,const auto& values){
      using Value=typename std::decay_t<decltype(dest)>::value_type;
      if(!offset_)dest.reserve(values.size());
      const auto count=std::min({RasterSnapshot::chunkPixels,values.size()-offset_,remaining/sizeof(Value)});
      dest.insert(dest.end(),values.begin()+offset_,values.begin()+offset_+count);offset_+=count;remaining-=count*sizeof(Value);
      if(offset_==values.size()){offset_=0;++part_;}else if(!count)remaining=0;
    };
    if(part_==0)copy(target.coverage,source.coverage);else if(part_==1)copy(target.colors,source.colors);else copy(target.paintColors,source.paintColors);
    if(part_==3){part_=0;++brush_;}
  }
  complete_=true;return Progress::Complete;
}
Document DocumentSnapshot::finish(){
  if(!complete_)throw std::logic_error("Document snapshot incomplete");
  // This is a copy of a captured live document, not external file admission.
  // Keep local owner geometry and storage origins; fromImported deliberately
  // retains its capability gate until every editable canvas consumer migrates.
  timeline::Timeline captured(raster_.take());
  if(!captured.diagnoseLinks().empty())throw std::invalid_argument("Invalid snapshot cel link");
  for(const auto& cel:captured.state().cels){const auto resolved=captured.resolveSurface(cel.id);if(!resolved.surface)throw std::invalid_argument("Missing snapshot owner");raster::validate(*resolved.surface);}
  Document result(width_,height_);result.pixelFormat_=pixelFormat_;result.colorMode_=colorMode_;result.timeline_=std::move(captured);result.palette_=std::move(palette_);result.name_=std::move(name_);
  result.setImportedOutlineSettings(std::move(outline_));result.activeLayerId_=layer_;result.activeFrameId_=frame_;result.setImportedLayerGeometry(std::move(layerGeometry_));result.projectActiveCelOpacities();
  result.setImportedProjectInformation(std::move(information_));result.setImportedTimelapse(std::move(timelapse_));
  result.projectId_=std::move(projectId_);result.sourceArchive_=std::move(archive_);
  result.setImportedReferenceImages(std::move(references_));result.setImportedCanvasReferences(std::move(canvasReferences_));result.setImportedSlices(std::move(slices_));result.setImportedProjectBrushes(std::move(brushes_));result.setImportedSymmetryCenter(symmetry_);result.selectLayer(layer_);result.selectFrame(frame_);result.applyLayerPanelState(std::move(panel_));result.setImportedLoop(loop_);result.setPixelGrid(showPixelGrid_,false);result.setCustomGrid(showCustomGrid_,customGrid_,false);return result;
}
}

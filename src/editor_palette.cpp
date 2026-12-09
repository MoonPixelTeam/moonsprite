#include "native_selection_interaction.h"
#include "stored_palette_card.h"
#include "editor.h"
#include "native_control_motion.h"
#include "native_extension_bridge.h"
#include "native_canvas_color_sampling.h"
#include "palette_layout.h"
#include "composite_palette_extraction.h"
#include "floating_column_surface.h"
#include "dialog_background.h"
#include "palette_extraction_language.h"

namespace moon::editor {

namespace {
struct DeferredRoleColorRefresh final:ui::Property {
 bool pending=false;
 std::function<void()> synchronize;
 explicit DeferredRoleColorRefresh(std::function<void()> action):ui::Property("moonsprite.role-color-refresh"),synchronize(std::move(action)){}
 void flush(){if(!pending)return;pending=false;synchronize();}
};
struct RoleColorSliderCommit final:ui::Property {
 std::function<void()> original;
 explicit RoleColorSliderCommit(std::function<void()> callback):ui::Property("moonsprite.role-color-commit"),original(std::move(callback)){}
};
struct MaskPaintColors final:ui::Property {
 struct Memory {std::uint32_t primary,secondary;};
 std::map<std::uint64_t,Memory> sessions;
 MaskPaintColors():ui::Property("moonsprite.mask-paint-colors"){}
};
}
void Editor::syncPaletteButtons() {
    // workspace-session enter/exitLayerMaskEditing: preserve the artwork
    // colors once, use white/black in masks, restore when leaving the context.
    auto memory=std::dynamic_pointer_cast<MaskPaintColors>(getProperty("moonsprite.mask-paint-colors"));
    if(!memory){memory=std::make_shared<MaskPaintColors>();setProperty(memory);}
    const auto identity=currentDocument().identity();auto found=memory->sessions.find(identity);
    if(!currentDocument().activeMaskId().empty()&&found==memory->sessions.end()){
      memory->sessions.emplace(identity,MaskPaintColors::Memory{currentDocument().palette().primary,currentDocument().palette().secondary});
      currentDocument().setPaletteRole(0xffffffff,false,true);currentDocument().setPaletteRole(0xff000000,true,true);
    }else if(currentDocument().activeMaskId().empty()&&found!=memory->sessions.end()){
      currentDocument().setPaletteRole(found->second.primary,false,true);currentDocument().setPaletteRole(found->second.secondary,true,true);memory->sessions.erase(found);
    }

    auto ids=paletteGrowth_?paletteGrowth_->preview.slots:paletteGesture_ && paletteGesture_->moving && paletteGesture_->active?Document::movedPaletteSlots(paletteGesture_->slots,paletteGesture_->ids,int(paletteGesture_->last),paletteGesture_->anchor,paletteGesture_->columns):paletteViewSlots();if(paletteManual_){auto count=ids.size();while(count>std::size_t(paletteColumns_)&&ids[count-1]==EmptyPaletteSlot)--count;ids.resize(count);}

    while(swatches_.size()<ids.size()) {

      const auto index=swatches_.size();auto b=button(U"",[this,index]{selectSwatch(index,false,false,false);});

      b->paletteCell=true;

      // The shared selection overlay handles hover. Checkerboard and swatch
      // cover every pixel in the clipped cell, including transparent colors.
      b->setTransparent(false);
      static_cast<DialogBackground<PixelButton>*>(b)->composite=[this](ui::Widget& widget,ui::PaintEvent& event,const std::function<void()>& paint){
        compositeControl(widget,event,[&]{
          paint();
          // Independent swatch updates can arrive after the sibling overlay.
          // Parent replay restores bare swatches before applying alpha once.
          if(!event.isTransparentBg()&&paletteSelectionOverlay_&&paletteSelectionOverlay_->isVisible()&&
             paletteSelectionOverlay_->bounds().intersects(widget.bounds())){
            auto& g=*event.graphics();
            const bool hover=paletteMousePosition_&&paletteOutlineContains(*paletteMousePosition_);
            paintPaletteContour(skin_,paletteSelectionEdges_,g,widget.bounds().origin(),paletteViewportBounds(),hover);
          }
        });
      };

      // Shared edges may route mouse messages to the neighboring color cell.

      // Selection hover follows the full surrounding frame, not widget focus.

      b->paletteSelectionHover=[this,b]{return paletteMousePosition_ && b->paletteSelectionContains(*paletteMousePosition_);};

      b->palettePress=[this,index](const ui::MouseMessage& mouse){beginPalettePointer(index,mouse);};

      b->doubleClickLeftOnly=true;

      b->doubleClick=[this,index]{

        const int id=paletteButtonIds_[index];cancelStroke();

        if(id==EmptyPaletteSlot) {if(paletteManual_)addManualPaletteColor(index);else {try{currentDocument().addPaletteColor(ink_,paletteLocked_,index<currentDocument().palette().slots.size()?std::optional<std::size_t>(index):std::nullopt);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}refresh();}}

        else openPaletteEditor(id,false);

      };

      b->hover=[this,index]{const auto entry=currentDocument().paletteEntry(paletteButtonIds_[index]);status_=entry?entry->name:U"双击空槽添加前景色";invalidateRect(statusBounds());};

      swatches_.push_back(b);

    }

    while(swatches_.size()>ids.size()) {delete swatches_.back();swatches_.pop_back();}

    paletteButtonIds_=std::move(ids);

    const auto& palette=currentDocument().palette();

    std::unordered_map<int,const PaletteEntry*> entries,displayEntries;entries.reserve(palette.entries.size());for(const auto& e:palette.entries)entries.emplace(e.id,&e);const auto& shown=currentDocument().displayPalette();displayEntries.reserve(shown.entries.size());for(const auto& e:shown.entries)displayEntries.emplace(e.id,&e);
    const std::unordered_set<int> occupied(palette.slots.begin(),palette.slots.end()),selected(palette.selected.begin(),palette.selected.end());
    const auto lookup=[](const auto& index,int id)->const PaletteEntry*{const auto found=index.find(id);return found==index.end()?nullptr:found->second;};
    auto roleId=[&](int preferred,Pixel color) {

      const auto chosen=lookup(entries,preferred);

      if(chosen && chosen->color==color && occupied.count(preferred)) return preferred;

      for(const int id:palette.slots) if(const auto entry=lookup(entries,id)) if(entry->color==color) return id;

      return EmptyPaletteSlot;

    };

    const int foregroundId=roleId(palette.primaryId,palette.primary),backgroundId=roleId(palette.secondaryId,palette.secondary);

    for(std::size_t i=0;i<swatches_.size();++i) {

      auto* button=swatches_[i];
      const auto entry=lookup(displayEntries,paletteButtonIds_[i]);
      const auto color=paletteButtonIds_[i]<0&&paletteButtonIds_[i]!=EmptyPaletteSlot?0xff000000:entry?entry->color:0;
      const std::u32string name=showPaletteNames_&&entry&&std::any_of(entry->name.begin(),entry->name.end(),
        [](char32_t c){return !javascriptWhitespace(c);})?entry->name:U"";
      const bool foreground=entry&&entry->id==foregroundId;
      const bool background=entry&&entry->id==backgroundId;
      const bool active=selected.count(paletteButtonIds_[i])!=0;
      const bool changed=button->swatch!=color||button->paletteDisplayName!=name||
        button->foregroundMarker!=foreground||button->backgroundMarker!=background||button->active!=active;
      button->swatch=color;
      button->paletteDisplayName=name;
      button->foregroundMarker=foreground;
      button->backgroundMarker=background;
      button->active=active;
      if(changed)button->invalidate();

    }

    if(currentDocument().palette().primary!=lastPaletteInk_) {lastPaletteInk_=currentDocument().palette().primary;ink_=lastPaletteInk_;}

  }

bool Editor::paletteOutlineContains(gfx::Point point)const {

    if(!paletteViewportBounds().contains(point))return false;

    for(const auto& edge:paletteSelectionEdges_)if(std::any_of(edge.pieces.begin(),edge.pieces.end(),[&](auto r){return r.contains(point);}) && skin_.selectionContains(skin_.selectionMaterialBounds(edge.border),point))return true;

    return false;

  }

std::size_t Editor::paletteSlotAt(gfx::Point point) const {

    const auto first=swatches_.empty()?paletteGrowthHandle_->bounds():swatches_.front()->paletteColorBounds();const auto origin=first.origin();const int step=(swatchPixels_[swatchSize_]/uiScale-1)*uiScale;

    const int x=std::clamp((point.x-origin.x)/step,0,paletteColumns_-1),y=std::max(0,int(std::floor(double(point.y-origin.y)/step)));

    return std::size_t(y*paletteColumns_+x);

  }

void Editor::beginPaletteGrowth(const ui::MouseMessage& mouse){

    if(paletteManual_||!mouse.left()||pending_!=Pending::None||currentTools().eyedropperTool||eyedropperHeld_||mouse.altPressed()||paletteGesture_||paletteGrowth_)return;

    paletteFocused_=true;requestFocus();currentDocument().clearPaletteSelection();paletteBoxRange_.reset();paletteFocusedSlot_.reset();const auto base=paletteViewSlots();paletteGrowth_=PaletteGrowthGesture{currentDocument().identity(),base,paletteGrowthPreview(base,paletteColumns_,base.size())};captureMouse();updateNavigationCursor();refresh();

  }

void Editor::updatePaletteGrowth(gfx::Point point){if(!paletteGrowth_)return;auto& g=*paletteGrowth_;g.preview=paletteGrowthPreview(g.base,g.preview.columns,paletteSlotAt(point));refresh();updateNavigationCursor();}

void Editor::finishPaletteGrowth(bool cancel){if(!paletteGrowth_)return;const auto g=std::move(*paletteGrowth_);paletteGrowth_.reset();if(hasCapture())releaseMouse();if(!cancel&&g.identity==currentDocument().identity()){if(!g.preview.removedIds.empty())currentDocument().deletePaletteColors(g.preview.removedIds);else if(g.preview.added){std::vector<std::size_t> indices;for(std::size_t i=g.base.size();i<g.preview.handleSlot;++i)indices.push_back(i);try{currentDocument().pastePaletteColors(std::vector<Pixel>(g.preview.added,0xff000000),indices,false,&g.base);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}}}updateNavigationCursor();refresh();}

bool Editor::panelColorSamplingActive(const ui::Message& event)const{
 if(currentTools().eyedropperTool||eyedropperHeld_||paletteSamplingHeld_)return true;
 const auto held=shortcutHeldParts(event);for(const auto& binding:shortcuts::forId(shortcutBindings_,"tool.eyedropper.quick"))if(shortcuts::heldPartsMatch(binding,held))return true;return false;
}
void Editor::completePanelColorSampling(const ui::MouseMessage& mouse){
 if(!panelColorSamplingActive(mouse))return;
 if(mouse.left()&&paletteSamplingHeld_)currentDocument().addPaletteColor(currentDocument().palette().primary);
 publishNativeOperation(*this,"color.sampled",currentDocument().identity());
}

void Editor::beginPalettePointer(std::size_t index,const ui::MouseMessage& mouse) {

    if(!mouse.left() && !mouse.right())return;

    paletteFocusedSlot_=index;
    const int sampledId=index<paletteButtonIds_.size()?paletteButtonIds_[index]:EmptyPaletteSlot;
    if(const auto entry=currentDocument().paletteEntry(sampledId);entry&&panelColorSamplingActive(mouse)){
      paletteFocused_=true;requestFocus();const auto color=entry->color;setSharedColor(color,mouse.right());if(mouse.left()&&paletteSamplingHeld_)currentDocument().addPaletteColor(color);publishNativeOperation(*this,"color.sampled",currentDocument().identity());refresh();return;
    }
    const auto beforeView=capturePaletteView();

    bool outline=paletteSelectionOverlay_ && paletteSelectionOverlay_->isVisible() && paletteOutlineContains(mouse.position());

    gfx::Rect selectedBounds;for(auto swatch:swatches_)if(swatch->isVisible()&&swatch->active){const auto box=swatch->paletteColorBounds();selectedBounds=selectedBounds.isEmpty()?box:(selectedBounds|box);auto inside=box;inside.shrink(uiScale);if(box.contains(mouse.position())&&!inside.contains(mouse.position()))outline=true;}
    const bool selectedInterior=selectedBounds.contains(mouse.position());
    int anchor=EmptyPaletteSlot;

    if(outline||(mouse.right()&&selectedInterior)){double nearest=1e30;for(std::size_t i=0;i<swatches_.size();++i)if(swatches_[i]->active){const auto c=swatches_[i]->paletteColorBounds().center();double distance=double(c.x-mouse.position().x)*(c.x-mouse.position().x)+double(c.y-mouse.position().y)*(c.y-mouse.position().y);if(distance<nearest){nearest=distance;anchor=paletteButtonIds_[i];}}}

    for(std::size_t i=0;i<swatches_.size();++i)if(swatches_[i]->isVisible() && swatches_[i]->active && swatches_[i]->paletteSelectionContains(mouse.position())){outline=true;anchor=paletteButtonIds_[i];break;}

    const auto selected=currentDocument().palette().selected;const int id=index<paletteButtonIds_.size()?paletteButtonIds_[index]:EmptyPaletteSlot;

    const bool moving=selectionDragIntent(mouse.left(),mouse.right(),mouse.shiftPressed()||mouse.ctrlPressed()||mouse.cmdPressed(),outline,selectedInterior);

    if(moving){paletteFocused_=true;requestFocus();}

    else selectSwatch(index,mouse.ctrlPressed()||mouse.cmdPressed(),mouse.shiftPressed(),mouse.right());

    if(mouse.shiftPressed() || mouse.ctrlPressed() || mouse.cmdPressed())return;

    paletteGesture_=PaletteGesture{index,index,moving?(anchor!=EmptyPaletteSlot?anchor:id):id,paletteColumns_,mouse.right(),moving,false,mouse.position(),paletteViewSlots(),selected,std::chrono::steady_clock::now(),beforeView};

    captureMouse();updateNavigationCursor();

  }

void Editor::updatePalettePointer(gfx::Point point) {

    if(!paletteGesture_)return;auto& g=*paletteGesture_;if(paletteManual_){if(g.moving&&!paletteViewportBounds().contains(point))return;if(!g.moving)point.y=std::min(point.y,paletteViewportBounds().y2()-1);}g.last=paletteSlotAt(point);

    const int dx=point.x-g.origin.x,dy=point.y-g.origin.y;

    if(!g.active && (dx*dx+dy*dy>=4 || (!g.secondary && !g.moving && std::chrono::steady_clock::now()-g.began>=std::chrono::milliseconds(360))))g.active=true;

    if(g.moving){if(g.beforeView.box){const auto range=paletteSlotRange(g.columns,g.beforeView.box->first,g.beforeView.box->second);const auto anchor=std::find(g.slots.begin(),g.slots.end(),g.anchor);if(anchor!=g.slots.end()){const int slot=int(anchor-g.slots.begin()),dx=std::clamp(int(g.last)%g.columns-slot%g.columns,-int(range.left),g.columns-1-int(range.right)),dy=std::max(-int(range.top),int(g.last)/g.columns-slot/g.columns),delta=dy*g.columns+dx;g.last=std::size_t(slot+delta);paletteBoxRange_=PaletteBoxRange{currentDocument().identity(),std::size_t(int(g.beforeView.box->first)+delta),std::size_t(int(g.beforeView.box->second)+delta),g.ids};}}refresh();return;} // Preview only; commit one transaction on release.

    if(g.secondary){if(g.last<g.slots.size()){currentDocument().selectSecondaryPalette(g.slots[g.last]);rememberSelectedColor(true);}}

    else if(g.active){currentDocument().selectPaletteBox(g.start,g.last,g.columns,&g.slots);rememberSelectedColor(false);if(paletteManual_)paletteBoxRange_=PaletteBoxRange{currentDocument().identity(),g.start,g.last,currentDocument().palette().selected};}

    refresh();

  }

void Editor::finishPalettePointer(bool cancel) {

    if(!paletteGesture_)return;const auto gesture=*paletteGesture_;paletteGesture_.reset();if(hasCapture())releaseMouse();

    if(cancel&&gesture.beforeView.box)paletteBoxRange_=PaletteBoxRange{currentDocument().identity(),gesture.beforeView.box->first,gesture.beforeView.box->second,currentDocument().palette().selected};

    if(!cancel && !gesture.moving && !gesture.secondary && gesture.active)paletteBoxRange_=PaletteBoxRange{currentDocument().identity(),gesture.start,gesture.last,currentDocument().palette().selected};

    if(!cancel && gesture.moving){if(gesture.active){const auto history=currentDocument().revision();currentDocument().repositionPaletteColors(gesture.slots,gesture.ids,int(gesture.last),gesture.anchor,gesture.columns,true);if(paletteManual_&&currentDocument().revision()!=history)currentDocument().annotatePaletteView(gesture.beforeView,capturePaletteView());}else if(gesture.secondary){currentDocument().selectSecondaryPalette(gesture.anchor);rememberSelectedColor(true);}}

    refresh();

  }

void Editor::copyPaletteColors() {

    PaletteClipboardData data;const auto slots=paletteViewSlots();const auto& palette=currentDocument().palette();const std::unordered_set<int> selected(palette.selected.begin(),palette.selected.end());std::unordered_map<int,const PaletteEntry*> entries;for(const auto& e:palette.entries)entries.emplace(e.id,&e);std::unordered_map<int,std::size_t> indices;
    // PalettePanel copies ordered entries, independently of the manual grid.
    // Its Map retains the last copied occurrence for duplicate raw references.
    for(int id:palette.order())if(selected.count(id))if(const auto found=entries.find(id);found!=entries.end()){indices[id]=data.colors.size();data.colors.push_back(found->second->color);}if(data.colors.empty())return;
    if(paletteManual_){std::optional<PaletteSlotRange> range;if(paletteBoxRange_&&paletteBoxRange_->identity==currentDocument().identity())range=paletteSlotRange(paletteColumns_,paletteBoxRange_->start,paletteBoxRange_->end);else for(std::size_t i=0;i<slots.size();++i)if(indices.count(slots[i])){if(!range)range=PaletteSlotRange{i%paletteColumns_,i/paletteColumns_,i%paletteColumns_,i/paletteColumns_};else{range->left=std::min(range->left,i%paletteColumns_);range->right=std::max(range->right,i%paletteColumns_);range->top=std::min(range->top,i/paletteColumns_);range->bottom=std::max(range->bottom,i/paletteColumns_);}}if(range){data.columns=int(range->right-range->left+1);for(auto y=range->top;y<=range->bottom;++y)for(auto x=range->left;x<=range->right;++x){const auto i=y*paletteColumns_+x;const auto found=i<slots.size()?indices.find(slots[i]):indices.end();data.slots.push_back(found==indices.end()?std::nullopt:std::optional<std::size_t>(found->second));}}}

    paletteClipboard_=data.colors;paletteClipboardLayout_=data;if(!clip::set_text(encodePaletteClipboard(data)))status_=U"颜色已复制到内部剪贴板，系统剪贴板不可用";refresh();

  }

void Editor::pastePaletteColors() try {

    PaletteClipboardData data=paletteClipboardLayout_;if(data.colors!=paletteClipboard_){data={};data.colors=paletteClipboard_;}std::string text;if(clip::get_text(text)&&text.size()<=4*1024*1024)if(auto parsed=parsePaletteClipboard(text))data=std::move(*parsed);if(data.colors.empty())return;

    auto slots=paletteViewSlots();int columns=paletteColumns_;const auto before=capturePaletteView();auto after=before;std::vector<std::size_t> targets;const auto& selectedIds=currentDocument().palette().selected;const std::unordered_set<int> selected(selectedIds.begin(),selectedIds.end());const bool bounded=paletteManual_&&paletteBoxRange_&&paletteBoxRange_->identity==currentDocument().identity();if(bounded)targets=paletteGradientSlots();else for(std::size_t i=0;i<slots.size();++i)if(slots[i]!=EmptyPaletteSlot&&selected.count(slots[i]))targets.push_back(i);if(targets.empty()&&paletteFocusedSlot_)targets.push_back(*paletteFocusedSlot_);

    auto colors=data.colors;if(targets.size()==1&&!bounded){const auto start=targets.front();targets.clear();for(std::size_t i=0;i<colors.size();++i)targets.push_back(start+i);}

    if(paletteManual_&&data.columns>0&&!data.slots.empty()){const auto empty=std::find(slots.begin(),slots.end(),EmptyPaletteSlot);const auto start=targets.empty()?std::size_t(empty-slots.begin()):targets.front();const auto x=start%columns,y=start/columns,height=data.slots.size()/data.columns;auto fit=fitPaletteSlotsToGrid(slots,columns,std::max(columns,int(x)+data.columns),int(y+height));slots=std::move(fit.slots);columns=fit.columns;targets.clear();colors.clear();for(std::size_t i=0;i<data.slots.size();++i)if(data.slots[i]&&x+i%data.columns<std::size_t(columns)){targets.push_back((y+i/data.columns)*columns+x+i%data.columns);colors.push_back(data.colors[*data.slots[i]]);}after.columns=columns;after.focused=y*columns+x;after.box=std::make_pair(y*columns+x,(y+height-1)*columns+std::min(std::size_t(columns-1),x+data.columns-1));}

    const auto revision=currentDocument().revision();currentDocument().pastePaletteColors(colors,targets,true,&slots,paletteManual_?columns:0);if(currentDocument().revision()!=revision&&paletteManual_)currentDocument().annotatePaletteView(before,after);if(!paletteManual_)paletteBoxRange_.reset();refresh();

  }catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";refresh();}

void Editor::selectSwatch(std::size_t index,bool ctrl,bool shift,bool secondary) {

    paletteBoxRange_.reset();

    const int id=index<paletteButtonIds_.size()?paletteButtonIds_[index]:EmptyPaletteSlot;if(!gradientPending_)cancelStroke();paletteFocused_=true;

    if(secondary) currentDocument().selectSecondaryPalette(id);

    else if(shift) {const auto slots=paletteViewSlots();currentDocument().selectPaletteSlotRange(index,paletteColumns_,&slots);}

    else if(id!=EmptyPaletteSlot) currentDocument().selectPalette(id,ctrl);else currentDocument().clearPaletteSelection();

    rememberSelectedColor(secondary);ink_=currentDocument().palette().primary;lastPaletteInk_=ink_;if(gradientPending_){gradientRequest_=true;gradientTick();}requestFocus();refresh();

  }

bool Editor::readPaletteNamesPreference(std::istream& in){const std::string value((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());return value=="true";}

void Editor::loadPaletteSize() {

    {std::ifstream in(palettePreferencePath().parent_path()/"palette-layout-mode.txt");std::string mode;std::getline(in,mode);paletteManual_=mode=="manual";}

    try {

      const auto path=palettePreferencePath();

      {std::ifstream sync(path.parent_path()/"palette-sync-colors.txt");syncPaletteColors_=readPaletteNamesPreference(sync);}

      {std::ifstream names(path.parent_path()/"palette-show-names.txt");showPaletteNames_=readPaletteNamesPreference(names);}

      {std::ifstream sort(path.parent_path()/"palette-sort-direction.txt");std::string direction;sort>>direction;paletteSortDescending_=direction=="descending";}

      std::ifstream lock(path.parent_path()/"palette-edit-locked.txt");std::string value;

      if(lock>>value) paletteLocked_=value!="false";

      if(!std::filesystem::exists(path)) return;

      std::ifstream in(path);std::string key;

      if(!(in>>key)) throw std::runtime_error("Cannot read palette preference");

      for(int i=0;i<5;++i) if(key==swatchKeys_[i]) {swatchSize_=i;return;}

      // Same fallback as legacy for unknown stored preferences.

    } catch(const std::exception&) {status_=U"色卡尺寸偏好读取失败，使用小尺寸";}

  }

void Editor::choosePaletteSynchronization(bool enabled){syncPaletteColors_=enabled;applyWorkspacePreferences();if(!smoke_)try{const auto path=palettePreferencePath().parent_path();std::filesystem::create_directories(path);std::ofstream out(path/"palette-sync-colors.txt");out<<(enabled?"true":"false");out.close();if(!out)throw std::runtime_error("Palette synchronization preference write failed");}catch(...){status_=U"同步颜色偏好保存失败";}refresh();}

void Editor::choosePaletteNames(bool show){showPaletteNames_=show;if(!smoke_)try{const auto path=palettePreferencePath().parent_path();std::filesystem::create_directories(path);std::ofstream out(path/"palette-show-names.txt");out<<(show?"true":"false");out.close();if(!out)throw std::runtime_error("Palette show names write failed");}catch(...){status_=U"颜色名称显示偏好保存失败";}refresh();}

void Editor::choosePaletteSortDirection(bool descending){paletteSortDescending_=descending;if(!smoke_)try{const auto path=palettePreferencePath().parent_path();std::filesystem::create_directories(path);std::ofstream out(path/"palette-sort-direction.txt");out<<(descending?"descending":"ascending");out.close();if(!out)throw std::runtime_error("Palette sort direction write failed");}catch(...){status_=U"排序方向偏好保存失败";}refresh();}

void Editor::chooseSwatchSize(int size,bool persist) {

    swatchSize_=std::clamp(size,0,4);

    if(persist) {

      try {

        const auto path=palettePreferencePath();std::filesystem::create_directories(path.parent_path());

        std::ofstream out(path);out<<swatchKeys_[swatchSize_];out.close();

        if(!out) throw std::runtime_error("Cannot save palette preference");

      } catch(const std::exception&) {status_=U"色卡尺寸已调整，但偏好保存失败";}

    }

    layoutPalette();invalidate();

  }

void Editor::togglePaletteLock() {

    paletteLocked_=!paletteLocked_;

    if(!smoke_)try {const auto path=palettePreferencePath().parent_path();std::filesystem::create_directories(path);

      std::ofstream out(path/"palette-edit-locked.txt");out<<(paletteLocked_?"true":"false");out.close();if(!out) throw std::runtime_error("Palette lock write failed");

    } catch(const std::exception&) {status_=U"锁定偏好保存失败";}

    refresh();

  }

void Editor::paletteWheel(const ui::MouseMessage& mouse,bool persist) {

    if(mouse.ctrlPressed() || mouse.cmdPressed()) {

      const auto delta=mouse.wheelDelta();

      const int dominant=std::abs(delta.y)>=std::abs(delta.x)?delta.y:delta.x;

      if(dominant) chooseSwatchSize(swatchSize_+(dominant<0?1:-1),persist);

    } else {currentView().paletteScroll+=(mouse.wheelDelta().y>0?1:mouse.wheelDelta().y<0?-1:0)*(swatchPixels_[swatchSize_]-uiScale);layoutPalette();invalidate();}

  }

bool Editor::parsePaletteHex(const std::string& value,Pixel& next){return pickerParseRgbaHex(unicodeText(value),next);}

std::string Editor::paletteHex(Pixel color) {

    const char* digits="0123456789ABCDEF";std::string value="#";

    for(int i=0;i<((color>>24)==255?3:4);++i) {const int byte=(color>>(i*8))&255;value+=digits[byte>>4];value+=digits[byte&15];}

    return value;

  }

void Editor::commitPaletteHex() {

    Pixel color=editingSecondary_?currentDocument().palette().secondary:currentDocument().palette().primary,next=color;

    if(pickerParseRgbaHex(unicodeText(paletteInput_->text()),next,int(color>>24))){setSharedColor(next,editingSecondary_);color=next;}else status_=U"无效 HEX，已恢复当前颜色";

    paletteInput_->setText(paletteHex(color));refresh();

  }

void Editor::setColorEditorSampling(bool active,ColorEditorPopup* target){
    if(active&&!target)target=colorEditorPopup_.get();
    if(active&&colorEditorSampling_&&target&&target!=colorEditorSamplingTarget_)colorEditorSamplingTarget_->finishSampling();
    if(!active&&target&&target!=colorEditorSamplingTarget_)return;
    if(active==colorEditorSampling_)return;
    if(active){
      colorEditorSamplingTarget_=target?target:colorEditorPopup_.get();
      colorEditorSamplingIdentity_=currentDocument().identity();
      colorEditorReturnTools_={currentTools().selectionTool,currentTools().shapeTool,currentTools().gradientTool,currentTools().fillTool,currentTools().handTool,currentTools().eraser,currentTools().eyedropperTool,eyedropperHeld_,currentTools().zoomTool,currentTools().moveTool,currentTools().textTool,currentTools().rotateTool,currentTools().smoothTool,currentTools().airbrushTool,currentTools().liquifyTool,currentTools().magicEraserTool};
      if(!gradientPending_&&!currentDocument().freeTileSourcePropertiesActive()&&!currentDocument().colorAdjustmentActive())cancelStroke();
      currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=eyedropperHeld_=currentTools().zoomTool=false;
      currentTools().moveTool=currentTools().textTool=currentTools().rotateTool=currentTools().smoothTool=currentTools().airbrushTool=currentTools().liquifyTool=currentTools().magicEraserTool=false;
      currentTools().eyedropperTool=true;currentPlayback().playing=false;
    }else{
        endNativeCanvasColorSampling(*this);
      if(eyedropperGesture_.active())eyedropperGesture_.finish();
      eyedropperLensSurface_.reset();
      if(colorEditorSamplingTarget_&&colorEditorSamplingTarget_->hasCapture())colorEditorSamplingTarget_->releaseMouse();
      if(hasCapture())releaseMouse();
      if(currentTools().eyedropperTool&&colorEditorSamplingIdentity_==currentDocument().identity()){
        currentTools().selectionTool=colorEditorReturnTools_[0];currentTools().shapeTool=colorEditorReturnTools_[1];currentTools().gradientTool=colorEditorReturnTools_[2];currentTools().fillTool=colorEditorReturnTools_[3];currentTools().handTool=colorEditorReturnTools_[4];currentTools().eraser=colorEditorReturnTools_[5];currentTools().eyedropperTool=colorEditorReturnTools_[6];eyedropperHeld_=colorEditorReturnTools_[7];currentTools().zoomTool=colorEditorReturnTools_[8];currentTools().moveTool=colorEditorReturnTools_[9];currentTools().textTool=colorEditorReturnTools_[10];currentTools().rotateTool=colorEditorReturnTools_[11];currentTools().smoothTool=colorEditorReturnTools_[12];currentTools().airbrushTool=colorEditorReturnTools_[13];currentTools().liquifyTool=colorEditorReturnTools_[14];currentTools().magicEraserTool=colorEditorReturnTools_[15];
      }
      colorEditorSamplingTarget_=nullptr;colorEditorSamplingIdentity_=0;
    }
    colorEditorSampling_=active;layoutToolOptions();refresh();updateNavigationCursor();
  }

void Editor::showRoleColorEditor(bool secondary,PixelButton* trigger){

    if(pending_!=Pending::None||!documentOpen_)return;

    auto* anchor=trigger?trigger:secondary?secondaryRole_:primaryRole_;
    colorEditorSecondary_=secondary;

    if(!colorEditorPopup_)colorEditorPopup_=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,smoke_?assets_.parent_path()/"color-editor-smoke-size.txt":palettePreferencePath().parent_path()/"color-editor-role-size.txt");
    auto deferred=std::dynamic_pointer_cast<DeferredRoleColorRefresh>(colorEditorPopup_->getProperty("moonsprite.role-color-refresh"));
    if(!deferred){
      deferred=std::make_shared<DeferredRoleColorRefresh>([this]{refresh(static_cast<RefreshScope>(unsigned(RefreshScope::Palette)|unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));});
      colorEditorPopup_->setProperty(deferred);
      colorEditorPopup_->Close.connect([deferred](ui::CloseEvent&){deferred->flush();});
    }

    for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();if(!gradientPending_)cancelStroke();

    std::vector<Pixel> colors;for(const auto& entry:currentDocument().palette().entries)if(entry.id)colors.push_back(entry.color);

    colorEditorPopup_->open(anchor->bounds(),bounds(),secondary?currentDocument().palette().secondary:currentDocument().palette().primary,preferenceMessage(*this,secondary?U"toolOptions.eyedropperBackground":U"toolOptions.eyedropperForeground"),colors,[this,secondary,deferred](Pixel color){
      const auto selection=currentDocument().palette().selected;
      setSharedColor(color,secondary);
      if(!paletteLocked_){
        static const bool reference=std::getenv("MOONSPRITE_COLOR_ROLE_REFRESH_REFERENCE")!=nullptr;
        const auto* captured=dynamic_cast<PixelSlider*>(ui::Manager::getDefault()->getCapture());
        if(reference||!captured||!captured->colorEditorInteraction||captured->window()!=colorEditorPopup_.get()){
          deferred->pending=true;deferred->flush();return;
        }
        // Keep real palette edits/history and the visible color live. Rebinding
        // all tool controls, palette popups and command rows belongs at release.
        deferred->pending=true;
      }
      syncPaletteButtons();
      if(selection!=currentDocument().palette().selected){
        layoutPalette(0);
        raiseDockWidgets();
      }
      const auto& palette=currentDocument().displayPalette();
      const auto syncSwatch=[](PixelButton* button,Pixel value){
        if(!button)return;
        if(button->swatch!=value){button->swatch=value;button->invalidate();}
      };
      for(auto* button:{primaryRole_,pickerPrimary_,eyedropperForegroundButton_})syncSwatch(button,palette.primary);
      for(auto* button:{secondaryRole_,pickerSecondary_,eyedropperBackgroundButton_})syncSwatch(button,palette.secondary);
      colorPicker_->syncColors(palette.primary,palette.secondary);
      for(auto& picker:pickerColumns_)if(picker.picker){
        picker.picker->syncColors(palette.primary,palette.secondary);
        syncSwatch(picker.primary,palette.primary);
        syncSwatch(picker.secondary,palette.secondary);
      }
      publishExtensionState();
      updateNavigationCursor();
      const auto damage=brushPreviewDamage(paletteMousePosition_);
      if(!damage.isEmpty())invalidateRect(damage);
    },[this](bool sampling){setColorEditorSampling(sampling);},{},!anchor->compactToolControl);
    for(auto* child:colorEditorPopup_->children())if(auto* slider=dynamic_cast<PixelSlider*>(child)){
      auto original=std::dynamic_pointer_cast<RoleColorSliderCommit>(slider->getProperty("moonsprite.role-color-commit"));
      if(!original){original=std::make_shared<RoleColorSliderCommit>(slider->interactionCommit);slider->setProperty(original);}
      slider->interactionCommit=[original,deferred]{if(original->original)original->original();deferred->flush();};
    }

  }

void Editor::openPaletteEditor(int id,bool secondary) {

    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));paletteInput_->numeric=false;

    for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();

    if(!gradientPending_)cancelStroke();renameId_=id;editingSecondary_=secondary;

    pending_=id!=EmptyPaletteSlot?Pending::PaletteName:Pending::ColorRole;layoutPalette();

    paletteInput_->setText(id!=EmptyPaletteSlot?utf8Text(currentDocument().paletteEntry(id)->name):paletteHex(secondary?currentDocument().palette().secondary:currentDocument().palette().primary));

    menuBar_->setEnabled(false);for(auto b:commands_) b->setEnabled(false);for(auto b:swatches_) b->setEnabled(false);for(auto b:panelTabs_) b->setEnabled(false);

    discard_->caption=U"确定";keep_->caption=id!=EmptyPaletteSlot?U"取消":U"关闭";

    discard_->setVisible(id!=EmptyPaletteSlot);keep_->setVisible(true);dialogClose_->setVisible(true);paletteInput_->setVisible(true);paletteInput_->requestFocus();paletteInput_->selectAllText();refresh();

  }

void Editor::saveReplacePreferences(){if(smoke_)return;try{auto path=palettePreferencePath().parent_path()/"color-replacement.txt";std::filesystem::create_directories(path.parent_path());std::ofstream out(path);out<<std::quoted(replaceScope_)<<' '<<replacePreview_<<' '<<replaceRemember_<<' '<<replaceSource_<<' '<<replaceDestination_;}catch(...) {status_=U"替换颜色偏好保存失败";}}

std::u32string Editor::extractionDefaultName()const{return extractionFormat(extractionText(const_cast<Editor&>(*this),"palette.defaultName"),currentDocument().name());}

std::u32string Editor::extractionName()const{const auto input=unicodeText(extractNameInput_->text());const auto name=javascriptTrim(input);return name.empty()?extractionDefaultName():std::u32string(name);}

std::vector<Pixel> Editor::paletteSaveColors()const{std::vector<Pixel> colors;for(const auto id:currentDocument().palette().order())if(const auto entry=currentDocument().paletteEntry(id))colors.push_back(entry->color);return colors;}

void Editor::openPaletteSave(){

    if(pending_!=Pending::None)return;

    // Opening Save is not legacy refreshPalettes: preserve a deliberately
    // temporary palette even when its colors match a library file.
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const auto active=activeStoredPalette_;const auto draftName=paletteSaveName_;refreshStoredPalettes();if(active.empty()){activeStoredPalette_.clear();paletteSaveName_=draftName;}persistStoredPalettePreferences();if(paletteSaveName_.empty())paletteSaveName_=extractionDefaultName();

    paletteSaveSnapshot_=paletteSaveColors();
    for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();
    if(!gradientPending_)cancelStroke();
    pending_=Pending::PaletteSave;
    ui_motion::markActionContent(*discard_,true);
    paletteInput_->numeric=false;
    paletteInput_->suffix.clear();
    paletteInput_->setText(utf8Text(paletteSaveName_));
    menuBar_->setEnabled(false);
    for(auto button:commands_)button->setEnabled(false);
    for(auto button:swatches_)button->setEnabled(false);
    for(auto button:panelTabs_)button->setEnabled(false);
    for(auto* widget:std::array<ui::Widget*,4>{paletteInput_,discard_,keep_,dialogClose_})widget->setVisible(true);
    refresh();
    paletteInput_->requestFocus();
    paletteInput_->selectAllText();

  }

bool Editor::savePalettePng(){

    paletteSaveName_=unicodeText(paletteInput_->text());const auto colors=paletteSaveColors();if(colors.empty()){status_=extractionText(*this,"palette.noColorsToSave");invalidate();return false;}

    const auto trimmed=javascriptTrim(paletteSaveName_);std::u32string safe=trimmed.empty()?extractionDefaultName():std::u32string(trimmed);for(auto& c:safe)if(std::u32string_view(U"<>:\"/\\|?*").find(c)!=std::u32string_view::npos)c=U'_';

    const auto name=std::filesystem::path(safe+U".png").wstring(),directory=preferredExportDirectory().wstring();wchar_t filename[32768]{};std::copy_n(name.c_str(),std::min<std::size_t>(name.size(),32767),filename);

    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;const auto filterLabel=std::filesystem::path(extractionText(*this,"native.palette.pngFilter")).wstring();std::wstring filter=filterLabel;filter.push_back(0);filter+=L"*.png";filter.push_back(0);filter.push_back(0);dialog.lpstrFilter=filter.c_str();const auto title=std::filesystem::path(extractionText(*this,"palette.savePng")).wstring();dialog.lpstrTitle=title.c_str();dialog.lpstrDefExt=L"png";dialog.lpstrInitialDir=directory.empty()?nullptr:directory.c_str();dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;

    if(!chooseExportFile_(&dialog))return false;

    try{writeStaticImagePngAtomic(filename,encodePaletteImagePng(colors));rememberExportDirectory(filename);recordRecentExportPath(filename);playExportSuccessSound();status_=extractionFormat(extractionText(*this,"palette.imageSaved"),U"");if(const auto at=status_.find(U"{path}");at!=std::u32string::npos)status_.replace(at,6,std::filesystem::path(filename).u32string());return true;}catch(const std::exception& e){status_=extractionText(*this,"palette.imageSaveFailed")+U" "+unicodeText(e.what());invalidate();return false;}

  }

void Editor::openPaletteExtraction(){

    if(pending_!=Pending::None || currentDocument().active())return;

    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));openPaletteEditor(EmptyPaletteSlot,false);pending_=Pending::PaletteExtract;extractMode_=0;paletteInput_->numeric=true;paletteInput_->setText(std::to_string(extractLimit_));extractNameInput_->setText(utf8Text(extractionDefaultName()));discard_->caption=U"提取";keep_->caption=U"取消";discard_->setVisible(true);layoutModal();paletteInput_->requestFocus();paletteInput_->selectAllText();invalidate();

  }

bool Editor::applyPaletteExtraction(){

    try{std::size_t used=0;const double value=std::stod(paletteInput_->text(),&used);if(used!=paletteInput_->text().size() || !std::isfinite(value))throw std::runtime_error("数量需要1–4096");extractLimit_=int(std::clamp(std::floor(value+.5),1.0,4096.0));

      const RasterColorContext context(currentDocument().palette().entries,currentDocument().palette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());
      const auto colors=extractTimelinePalette(currentDocument().timeline(),currentDocument().frame().id,currentDocument().width(),currentDocument().height(),extractLimit_,{},nullptr,0,0,0,{},&context);if(colors.empty())throw std::runtime_error(utf8Text(extractionText(*this,"palette.noOpaqueColors")));

      const auto beforeVisible=paletteSaveColors().size();currentDocument().applyExtractedPalette(colors,extractMode_==2,paletteColumns_);if(extractMode_==0){paletteSaveName_=extractionName();activeStoredPalette_.clear();persistStoredPalettePreferences();}currentView().paletteScroll=0;status_=extractionFormat(extractionText(*this,extractMode_==0?"palette.createdTemporary":extractMode_==1?"palette.replaced":"palette.appended"),extractionName(),extractMode_==2?paletteSaveColors().size()-beforeVisible:colors.size());return true;

    }catch(const std::exception& e){status_=extractionText(*this,"palette.extractFailed")+U" "+unicodeText(e.what());invalidate();return false;}

  }

std::vector<std::size_t> Editor::paletteGradientSlots()const{

    const auto slots=paletteViewSlots();const int columns=paletteColumns_;if(columns<1)return {};const auto& selection=currentDocument().palette().selected;const std::unordered_set<int> chosen(selection.begin(),selection.end());std::vector<std::size_t> selected;for(std::size_t i=0;i<slots.size();++i)if(slots[i]!=EmptyPaletteSlot&&chosen.count(slots[i]))selected.push_back(i);

    std::size_t left=columns,right=0,top=65536,bottom=0;auto include=[&](std::size_t i){left=std::min(left,i%columns);right=std::max(right,i%columns);top=std::min(top,i/columns);bottom=std::max(bottom,i/columns);};if(paletteBoxRange_ && paletteBoxRange_->identity==currentDocument().identity() && paletteBoxRange_->selected==currentDocument().palette().selected){include(paletteBoxRange_->start);include(paletteBoxRange_->end);}else{if(selected.size()<2)return {};for(auto i:selected)include(i);}std::vector<std::size_t> result;for(auto y=top;y<=bottom;++y)for(auto x=left;x<=right;++x){const auto i=y*columns+x;if(paletteManual_||i<slots.size())result.push_back(i);}return result;

  }

void Editor::applyPaletteGradient(bool hue){try{const auto indices=paletteGradientSlots();if(indices.size()>=2){const auto slots=paletteViewSlots();currentDocument().gradientPaletteSlots(indices,paletteColumns_,hue,&slots);}else currentDocument().gradientPaletteColors(hue);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}refresh();}

void Editor::showPaletteActions() {

    if(pending_!=Pending::None) return;

    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    PixelMenu popup(skin_);ui::TooltipManager tips;std::vector<std::pair<PixelMenuItem*,std::u32string>> translatedItems;

    auto add=[&](PixelMenu& menu,const char32_t* text,const char* icon="",std::function<void()> action={},std::function<bool()> checked={}) {

      const auto label=extractionText(*this,utf8Text(text).c_str());auto item=new PixelMenuItem(font_,skin_,label);translatedItems.emplace_back(item,label);item->iconSkin=&toolIcons_;item->menuMarks=&toolIcons_;item->icon=icon;item->checked=std::move(checked);item->setEnabled(bool(action));if(action)item->Click.connect(std::move(action));menu.addChild(item);return item;

    };

    auto separator=[&](PixelMenu& menu){menu.addChild(new PixelMenuSeparator(skin_));};

    add(popup,U"palette.layoutAuto","",[this]{choosePaletteLayout(false);},[this]{return !paletteManual_;});

    add(popup,U"palette.layoutManual","",[this]{choosePaletteLayout(true);},[this]{return paletteManual_;});separator(popup);

    add(popup,U"palette.extractColors","extractColors",currentDocument().active()?std::function<void()>{}:std::function<void()>{[this]{openPaletteExtraction();}});

    add(popup,U"palette.showColorNames","",[this]{choosePaletteNames(!showPaletteNames_);},[this]{return showPaletteNames_;});

    auto syncItem=add(popup,U"palette.syncColors","",[this]{choosePaletteSynchronization(!syncPaletteColors_);},[this]{return syncPaletteColors_;});tips.addTooltipFor(syncItem,utf8Text(extractionText(*this,"palette.syncColorsHint")));separator(popup);

    auto sort=new PixelMenu(skin_);auto trigger=add(popup,U"palette.sortAndGradients","moreLines",[]{});trigger->setSubmenu(sort);

    add(*sort,U"palette.reverseColors","redo",[this]{currentDocument().reversePaletteColors();refresh();});const bool gradientAvailable=paletteGradientSlots().size()>=2;auto gradientItem=add(*sort,U"palette.gradient","",gradientAvailable?std::function<void()>{[this]{applyPaletteGradient(false);}}:std::function<void()>{});auto hueGradientItem=add(*sort,U"palette.hueGradient","",gradientAvailable?std::function<void()>{[this]{applyPaletteGradient(true);}}:std::function<void()>{});if(!gradientAvailable){const auto hint=utf8Text(extractionText(*this,"palette.gradientSelectionRequired"));tips.addTooltipFor(gradientItem,hint);tips.addTooltipFor(hueGradientItem,hint);}separator(*sort);

    const char32_t* sortNames[]{U"palette.sort.hue",U"palette.sort.saturation",U"palette.sort.brightness",U"palette.sort.luminance",U"palette.sort.red",U"palette.sort.green",U"palette.sort.blue",U"palette.sort.alpha"};for(int i=0;i<8;++i)add(*sort,sortNames[i],"",[this,i]{currentDocument().sortPaletteColors(Document::PaletteSortMode(i),paletteSortDescending_);refresh();});

    separator(*sort);add(*sort,U"palette.sort.ascending","",[this]{choosePaletteSortDirection(false);},[this]{return !paletteSortDescending_;});add(*sort,U"palette.sort.descending","",[this]{choosePaletteSortDirection(true);},[this]{return paletteSortDescending_;});separator(popup);

    const char32_t* names[]={U"palette.size.tiny",U"palette.size.small",U"palette.size.medium",U"palette.size.large",U"palette.size.huge"};

    for(int i=0;i<5;++i) {

      const auto px=std::to_string(swatchPixels_[i]);

      auto item=new PixelMenuItem(font_,skin_,extractionText(*this,utf8Text(names[i]).c_str()),std::u32string(px.begin(),px.end())+U" px");item->menuMarks=&toolIcons_;

      item->checked=[this,i]{return swatchSize_==i;};

      item->Click.connect([this,i]{chooseSwatchSize(i);});popup.addChild(item);

    }

    separator(popup);add(popup,U"palette.savePalette","save",[this]{openPaletteSave();});

    if(smoke_){int count=0;std::function<void(PixelMenu*)> inspect=[&](PixelMenu* menu){for(auto child:menu->children())if(auto item=dynamic_cast<PixelMenuItem*>(child)){++count;if(auto sub=dynamic_cast<PixelMenu*>(item->getSubmenu()))inspect(sub);}};inspect(&popup);if(gradientItem->isEnabled()!=gradientAvailable||hueGradientItem->isEnabled()!=gradientAvailable)throw std::runtime_error("Palette gradient availability changed");int checked=0;for(auto child:popup.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->checked&&item->checked())++checked;const int expectedChecked=2+int(showPaletteNames_)+int(syncPaletteColors_);if(checked!=expectedChecked)throw std::runtime_error("Palette menu selection state");if(count!=25||translatedItems.size()!=20)throw std::runtime_error("Palette localized menu construction");for(const auto& pair:translatedItems){PixelMenuItem expected(font_,skin_,pair.second);expected.icon=pair.first->icon;expected.iconSkin=pair.first->iconSkin;expected.menuMarks=pair.first->menuMarks;if(pair.first->topMenuSizeHint(0).w!=expected.topMenuSizeHint(0).w)throw std::runtime_error("Palette translated menu metrics");}}


    const auto anchor=paletteActions_->bounds();

    popup.showPopup(gfx::Point(anchor.x,anchor.y2()+uiGap*uiScale),display());requestFocus();

  }


bool Editor::processPaletteInput(ui::Message* msg){
    if(paletteGrowth_){

      if(!hasCapture()){finishPaletteGrowth(true);}

      else if(msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){finishPaletteGrowth(true);return true;}

      else if(msg->type()==ui::kMouseMoveMessage){updatePaletteGrowth(static_cast<ui::MouseMessage*>(msg)->position());return true;}

      else if(msg->type()==ui::kMouseUpMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);finishPaletteGrowth(mouse->button()!=ui::kButtonLeft);return true;}

    }

    if(paletteGesture_){

      if(!hasCapture()){finishPalettePointer(true);}

      else if(msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){finishPalettePointer(true);return true;}

      if(msg->type()==ui::kMouseMoveMessage){updatePalettePointer(static_cast<ui::MouseMessage*>(msg)->position());return true;}

      if(msg->type()==ui::kMouseUpMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(mouse->button()==ui::kButtonNone){finishPalettePointer(!paletteGesture_->moving);return true;}updatePalettePointer(mouse->position());finishPalettePointer();return true;}

    }

    if(columnShown(0)&&paletteManual_&&pending_==Pending::None&&msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if(paletteViewportBounds().contains(mouse->position())){beginPalettePointer(paletteSlotAt(mouse->position()),*mouse);return true;}}

    return false;
}

std::u32string Editor::storedPaletteError(const std::exception& error)const{auto& owner=const_cast<Editor&>(*this);if(auto file=dynamic_cast<const std::filesystem::filesystem_error*>(&error)){auto text=extractionText(owner,"native.palette.filesystemError");if(auto at=text.find(U"{code}");at!=std::u32string::npos)text.replace(at,6,unicodeText(std::to_string(file->code().value())));if(auto at=text.find(U"{path}");at!=std::u32string::npos)text.replace(at,6,file->path1().u32string());return text;}try{return unicodeText(error.what());}catch(const std::range_error&){return extractionText(owner,"native.palette.invalidErrorEncoding");}}

std::filesystem::path Editor::paletteLibraryDirectory()const{return paletteLibraryOverride_.empty()?assets_.parent_path()/"palettes":paletteLibraryOverride_;}

PaletteLibrary Editor::paletteLibraryStore()const{return PaletteLibrary(paletteLibraryDirectory(),assets_/"palettes");}

void Editor::persistStoredPalettePreferences(){if(smoke_)return;std::string value=activeStoredPalette_+"\n";for(auto& id:hiddenStoredPalettes_)value+=id+"\n";auto path=palettePreferencePath().parent_path()/"palette-library.txt";std::filesystem::create_directories(path.parent_path());writeExportBytesAtomic(path,{value.begin(),value.end()});}

namespace {
struct StoredPaletteScan final:ui::Property {
 std::future<std::vector<StoredPalette>> worker;ui::Timer timer;obs::scoped_connection connection;bool requestAsync=false,ready=false;std::uint64_t generation=0,runningGeneration=0;std::vector<StoredPalette> result;std::exception_ptr error;
 explicit StoredPaletteScan(ui::Widget* owner):ui::Property("moonsprite.stored-palette-scan"),timer(25,owner){}~StoredPaletteScan(){timer.stop();}
};
std::shared_ptr<StoredPaletteScan> storedPaletteScan(Editor& editor){auto scan=std::dynamic_pointer_cast<StoredPaletteScan>(editor.getProperty("moonsprite.stored-palette-scan"));if(!scan){scan=std::make_shared<StoredPaletteScan>(&editor);editor.setProperty(scan);}return scan;}
}
namespace { void applyStoredPaletteDocument(Document& document,const StoredPalette& p){std::vector<std::u32string> names;if(p.names)for(auto& name:*p.names)names.push_back(unicodeText(name));document.applyStoredPalette(p.colors,p.columns,p.slots,p.names?&names:nullptr);} }
void Editor::applyStoredPalette(const StoredPalette& p){try{applyStoredPaletteDocument(currentDocument(),p);choosePaletteLayout(p.columns!=0);activeStoredPalette_=p.id;paletteSaveName_=unicodeText(p.name);persistStoredPalettePreferences();refresh();}catch(const std::exception& e){status_=extractionText(*this,"palette.readFailed")+U" "+storedPaletteError(e);refresh();}}

void Editor::deleteStoredPalette(const std::string& id){try{auto found=std::find_if(storedPalettes_.begin(),storedPalettes_.end(),[&](auto& p){return p.id==id;});if(found==storedPalettes_.end())return;const auto deletedName=unicodeText(found->name);const bool builtIn=found->builtIn,wasActive=activeStoredPalette_==id;const auto previousStatus=status_;if(builtIn){if(std::find(hiddenStoredPalettes_.begin(),hiddenStoredPalettes_.end(),id)==hiddenStoredPalettes_.end())hiddenStoredPalettes_.push_back(id);}else paletteLibraryStore().remove(id);if(wasActive)activeStoredPalette_.clear();persistStoredPalettePreferences();refreshStoredPalettes();if(wasActive){activeStoredPalette_.clear();persistStoredPalettePreferences();}status_=builtIn?previousStatus:extractionFormat(extractionText(*this,"palette.deleted"),deletedName);}catch(const std::exception& e){status_=extractionText(*this,"palette.deleteFailed")+U" "+storedPaletteError(e);refresh();}}

void Editor::storedPaletteContext(std::string id){PixelMenu menu(skin_);auto remove=new PixelMenuItem(font_,skin_,extractionText(*this,"palette.deletePalette"));remove->Click.connect([this,id]{deleteStoredPalette(id);});menu.addChild(remove);auto at=storedPaletteRows_.empty()?paletteLibrary_->bounds():storedPaletteRows_.front()->bounds();for(std::size_t i=0;i<storedPalettes_.size();++i)if(storedPalettes_[i].id==id){at=storedPaletteRows_[i]->bounds();break;}auto point=paletteMousePosition_&&dialogDisplayBounds().contains(*paletteMousePosition_)?*paletteMousePosition_:gfx::Point(at.x,at.y);menu.showPopup(point,display());}

void Editor::refreshStoredPalettes(){
 auto scan=storedPaletteScan(*this);
 if(scan->requestAsync&&(!smoke_||std::wstring(GetCommandLineW()).find(L"--palette-library-async-only")!=std::wstring::npos)&&!scan->ready){scan->requestAsync=false;if(scan->worker.valid())return;scan->runningGeneration=++scan->generation;const auto store=paletteLibraryStore();scan->worker=std::async(std::launch::async,[store]{return store.list();});setProperty(std::make_shared<ui::Property>("moonsprite.stored-palette-loading"));scan->connection.disconnect();std::weak_ptr<StoredPaletteScan> weak=scan;scan->connection=scan->timer.Tick.connect([this,weak]{auto state=weak.lock();if(!state||!state->worker.valid()||state->worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;state->timer.stop();try{state->result=state->worker.get();state->error={};}catch(...){state->error=std::current_exception();}removeProperty("moonsprite.stored-palette-loading");if(state->runningGeneration==state->generation){state->ready=true;refreshStoredPalettes();}else refresh();});scan->timer.start();refresh();return;}
 scan->requestAsync=false;
 try{std::vector<StoredPalette> palettes;if(scan->ready){scan->ready=false;if(scan->error)std::rethrow_exception(scan->error);palettes=std::move(scan->result);}else{++scan->generation;palettes=paletteLibraryStore().list();}
 const auto previousActive=activeStoredPalette_;palettes.erase(std::remove_if(palettes.begin(),palettes.end(),[&](auto& p){return p.builtIn&&std::find(hiddenStoredPalettes_.begin(),hiddenStoredPalettes_.end(),p.id)!=hiddenStoredPalettes_.end();}),palettes.end());for(auto& row:storedPaletteSwatches_)for(auto cell:row)delete cell;storedPaletteSwatches_.clear();storedPalettePreviews_.clear();storedPalettes_=std::move(palettes);const bool hadPreferred=!activeStoredPalette_.empty();auto active=std::find_if(storedPalettes_.begin(),storedPalettes_.end(),[&](const auto& p){return p.id==activeStoredPalette_;});if(active==storedPalettes_.end()){activeStoredPalette_.clear();if(!hadPreferred){const auto currentColors=paletteSaveColors();active=std::find_if(storedPalettes_.begin(),storedPalettes_.end(),[&](const auto& p){return p.colors==currentColors;});if(active!=storedPalettes_.end())activeStoredPalette_=active->id;}}if(active!=storedPalettes_.end())paletteSaveName_=unicodeText(active->name);
 while(storedPaletteRows_.size()>storedPalettes_.size()){delete storedPaletteRows_.back();storedPaletteRows_.pop_back();}
 for(std::size_t i=0;i<storedPalettes_.size();++i){const auto& p=storedPalettes_[i];if(i==storedPaletteRows_.size()){auto row=new DialogBackground<StoredPaletteCard>(font_,skin_,[this,i]{if(i<storedPalettes_.size())applyStoredPalette(storedPalettes_[i]);});configureDialogBackground(row);addChild(row);row->setVisible(false);storedPaletteRows_.push_back(row);}auto row=static_cast<StoredPaletteCard*>(storedPaletteRows_[i]);row->context=[this,id=p.id]{storedPaletteContext(id);};std::vector<Pixel> preview;preview.reserve(p.colors.size());if(p.columns){for(auto cell:p.slots)if(cell)preview.push_back(p.colors[*cell]);}else preview=p.colors;auto count=extractionText(*this,"palette.colorCount");if(auto at=count.find(U"{count}");at!=std::u32string::npos)count.replace(at,7,unicodeText(std::to_string(p.colors.size())));row->receive(unicodeText(p.name),count,preview);storedPalettePreviews_.push_back(std::move(preview));storedPaletteSwatches_.emplace_back();}
 if(previousActive!=activeStoredPalette_)persistStoredPalettePreferences();refresh();}catch(const std::exception& e){status_=extractionText(*this,"palette.readFailed")+U" "+storedPaletteError(e);refresh();}}


void Editor::importStoredPalette(){wchar_t filename[32768]{};OPENFILENAMEW picker{};picker.lStructSize=sizeof(picker);picker.hwndOwner=GetActiveWindow();picker.lpstrFile=filename;picker.nMaxFile=32768;const auto title=std::filesystem::path(extractionText(*this,"palette.import")).wstring();picker.lpstrTitle=title.c_str();std::wstring filter=std::filesystem::path(extractionText(*this,"native.palette.importFilter")).wstring();filter.push_back(0);filter+=L"*.json;*.gpl;*.txt;*.hex;*.csv;*.act;*.pal;*.ase;*.aco;*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif;*.ico";filter.push_back(0);filter+=L"MoonSprite JSON";filter.push_back(0);filter+=L"*.palette.json";filter.push_back(0);filter.push_back(0);picker.lpstrFilter=filter.c_str();picker.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(!choosePaletteImportFile_(&picker))return;try{auto saved=paletteLibraryStore().importFile(filename);refreshStoredPalettes();applyStoredPaletteDocument(currentDocument(),saved);choosePaletteLayout(saved.columns!=0);activeStoredPalette_=saved.id;paletteSaveName_=unicodeText(saved.name);persistStoredPalettePreferences();refresh();status_=extractionFormat(extractionText(*this,"palette.imported"),unicodeText(saved.name));}catch(const std::exception& e){status_=extractionText(*this,"palette.importFailed")+U" "+storedPaletteError(e);refresh();}}

bool Editor::saveStoredPalette(bool current){try{StoredPalette p;const auto name=javascriptTrim(unicodeText(paletteInput_->text()));p.name=utf8Text(name.empty()?extractionDefaultName():std::u32string(name));const auto& state=currentDocument().palette();p.columns=state.columns;p.names.emplace();auto ids=visiblePaletteOrder(state.entries,state.order());for(int id:ids){auto e=currentDocument().paletteEntry(id);p.colors.push_back(e->color);p.names->push_back(utf8Text(e->name));}std::unordered_map<int,std::size_t> index;for(std::size_t i=0;i<ids.size();++i)index[ids[i]]=i;for(int id:normalizePaletteSlots(state.entries,state.order(),state.slots,state.columns)){auto it=index.find(id);p.slots.push_back(id!=EmptyPaletteSlot&&it!=index.end()?std::optional<std::size_t>(it->second):std::nullopt);}auto saved=paletteLibraryStore().save(std::move(p),current?activeStoredPalette_:std::string());activeStoredPalette_=saved.id;paletteSaveName_=unicodeText(saved.name);persistStoredPalettePreferences();status_=extractionFormat(extractionText(*this,"palette.saved"),unicodeText(saved.name));if(const auto at=status_.find(U"{directory}");at!=std::u32string::npos)status_.replace(at,11,paletteLibraryDirectory().u32string());return true;}catch(const std::exception& e){status_=extractionText(*this,"palette.saveFailed")+U" "+storedPaletteError(e);invalidate();return false;}}

void Editor::openStoredPaletteLibrary(){if(pending_!=Pending::None)return;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));pending_=Pending::PaletteLibrary;menuBar_->setEnabled(false);discard_->setVisible(false);keep_->caption=U"关闭";keep_->setVisible(true);dialogClose_->setVisible(true);storedPaletteScan(*this)->requestAsync=true;refreshStoredPalettes();}

bool Editor::storedPaletteModalControl(ui::Widget* w)const{if(w==storedPaletteScroll_||w==paletteSaveNew_||w==paletteSaveCurrent_)return true;if(std::find(storedPaletteActions_.begin(),storedPaletteActions_.end(),w)!=storedPaletteActions_.end()||std::find(storedPaletteRows_.begin(),storedPaletteRows_.end(),w)!=storedPaletteRows_.end())return true;for(auto& row:storedPaletteSwatches_)if(std::find(row.begin(),row.end(),w)!=row.end())return true;return false;}

void Editor::createStoredPaletteControls(){try{std::ifstream in(palettePreferencePath().parent_path()/"palette-library.txt");std::getline(in,activeStoredPalette_);std::string id;while(std::getline(in,id))if(!id.empty())hiddenStoredPalettes_.push_back(id);}catch(const std::exception& e){status_=extractionText(*this,"palette.readFailed")+U" "+storedPaletteError(e);}
 auto scroll=new DialogBackground<PixelScrollBar>(skin_,true);configureDialogBackground(scroll);addChild(scroll);storedPaletteScroll_=scroll;scroll->changed=[this](int value){storedPaletteScrollPixels_=value;layoutModal();invalidateRect(dialogDisplayBounds());};scroll->setVisible(false);
 auto action=[this](const std::u32string& label,const std::string& icon,std::function<void()> fn){auto b=button(label,std::move(fn));b->iconSkin=&toolIcons_;b->icon=icon;b->iconWithCaption=true;ui_motion::markActionContent(*b,true);b->setVisible(false);storedPaletteActions_.push_back(b);};
 action(U"打开目录","folderOpen",[this]{try{std::filesystem::create_directories(paletteLibraryDirectory());auto path=paletteLibraryDirectory().wstring();if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)throw std::runtime_error("Cannot open palette folder");if(pending_==Pending::PaletteLibrary)resolve(false);}catch(const std::exception& e){status_=storedPaletteError(e);refresh();}});
 action(U"导入","import",[this]{importStoredPalette();});action(U"刷新","refresh",[this]{storedPaletteScan(*this)->requestAsync=true;refreshStoredPalettes();});
 paletteSaveNew_=button(U"另存新建",[this]{if(saveStoredPalette(false))resolve(false);});paletteSaveCurrent_=new PreferenceTextControl<PixelButton>(font_,skin_,U"保存当前",[this]{if(saveStoredPalette(true))resolve(false);});addChild(paletteSaveCurrent_);for(auto b:{paletteSaveNew_,paletteSaveCurrent_}){b->iconSkin=&toolIcons_;b->iconWithCaption=true;ui_motion::markActionContent(*b,true);b->setVisible(false);}paletteSaveNew_->icon="plus";paletteSaveNew_->centerCaption=true;paletteSaveCurrent_->icon="save";
}

void Editor::layoutStoredPaletteControls(const gfx::Rect& modal){
 if(!storedPaletteScroll_)return;const bool show=pending_==Pending::PaletteLibrary,loading=bool(getProperty("moonsprite.stored-palette-loading"));
 // No hidden-library widget churn during canvas or unrelated modal layouts.
 if(show){
  const int inset=DialogLayout::inset,gap=DialogLayout::gap;const auto body=DialogLayout::body(modal);
  int x=body.x;const char* actionKeys[]{"palette.openUserFolder","palette.import","palette.refresh"};
  for(std::size_t i=0;i<storedPaletteActions_.size();++i){auto action=storedPaletteActions_[i];const auto text=extractionText(*this,actionKeys[i]);if(action->caption!=text)action->caption=text;const int width=font_.measure(text)+27;const auto box=toDisplay({x,body.y,width,textControlHeight});if(action->bounds()!=box)action->setBounds(box);action->setVisible(true);action->setEnabled(!loading||i==0);x+=width+gap;}
  const auto viewport=toDisplay({body.x,body.y+textControlHeight+gap,std::max(20,body.w-9),std::max(20,body.h-textControlHeight-gap)});
  int total=0;std::vector<int> heights;heights.reserve(storedPaletteRows_.size());for(auto row:storedPaletteRows_){const int h=static_cast<StoredPaletteCard*>(row)->heightForWidth(viewport.w/uiScale);heights.push_back(h);total+=(h+StoredPaletteCard::gap)*uiScale;}if(total)total-=StoredPaletteCard::gap*uiScale;
  storedPaletteScrollPixels_=std::clamp(storedPaletteScrollPixels_,0,std::max(0,total-viewport.h));storedPaletteScroll_->setVisible(total>viewport.h);storedPaletteScroll_->setDockBounds({viewport.x2()+gap*uiScale,viewport.y,7*uiScale,viewport.h});storedPaletteScroll_->configure(total,viewport.h,storedPaletteScrollPixels_);storedPaletteScroll_->wheelStep=32*uiScale;
  int y=viewport.y-storedPaletteScrollPixels_;for(std::size_t i=0;i<storedPaletteRows_.size();++i){auto row=static_cast<StoredPaletteCard*>(storedPaletteRows_[i]);const gfx::Rect box(viewport.x,y,viewport.w,heights[i]*uiScale);if(row->bounds()!=box)row->setBounds(box);row->paletteViewport=[viewport]{return viewport;};const bool active=storedPalettes_[i].id==activeStoredPalette_;if(row->active!=active){row->active=active;row->invalidate();}row->setEnabled(!loading);const bool visible=viewport.intersects(box);row->setVisible(visible);if(!visible)row->releasePreview();y+=(heights[i]+StoredPaletteCard::gap)*uiScale;}
  keep_->caption=extractionText(*this,"common.done");const int width=font_.measure(keep_->caption)+16;keep_->setBounds(toDisplay({modal.x2()-inset-width,modalActionY(modal),width,textControlHeight}));
 }
 const bool save=pending_==Pending::PaletteSave;
 paletteSaveNew_->setVisible(save);
 if(save)paletteSaveFooter(modal,true);
 else paletteSaveCurrent_->setVisible(false);
}

int Editor::paletteSaveFooter(gfx::Rect modal,bool place){
 const auto current=std::find_if(storedPalettes_.begin(),storedPalettes_.end(),
   [this](const auto& palette){return palette.id==activeStoredPalette_&&!palette.builtIn;});
 const bool writable=current!=storedPalettes_.end();
 struct Action {PixelButton* button;std::u32string caption;};
 std::vector<Action> actions{
   {discard_,extractionText(*this,"palette.savePng")},
   {keep_,extractionText(*this,"common.close")},
   {paletteSaveNew_,extractionText(*this,"palette.saveAsNew")}};
 if(writable)actions.push_back({paletteSaveCurrent_,extractionFormat(
   extractionText(*this,"palette.saveToCurrent"),unicodeText(current->name))});
 const int available=std::max(1,modal.w-2*DialogLayout::inset);
 struct Item {Action* action;int x,w,h;};
 std::vector<std::vector<Item>> rows(1);
 int used=0;
 for(auto& action:actions){
   const int w=std::min(available,font_.measure(action.caption)+(action.button->iconWithCaption?32:16));
   if(used&&used+DialogLayout::gap+w>available){rows.emplace_back();used=0;}
   const int h=action.button==paletteSaveCurrent_?
     std::max(textControlHeight,int(preferenceLines(font_,action.caption,std::max(1,w-28)).size())*11+8):
     textControlHeight;
   if(used)used+=DialogLayout::gap;
   rows.back().push_back({&action,used,w,h});
   used+=w;
 }
 const auto& colors=paletteSaveSnapshot_;
 const PaletteSavePreviewLayout preview(available,int(std::min(colors.size(),paletteSavePreview_.size())));
 if(place){
   paletteSaveCurrent_->setVisible(writable);
   paletteSaveCurrent_->setEnabled(!colors.empty());
   paletteSaveNew_->setEnabled(!colors.empty());
 }
 int y=place?modal.y2()-DialogLayout::footerInset:0;
 for(auto row=rows.rbegin();row!=rows.rend();++row){
   int height=0;
   for(const auto& item:*row)height=std::max(height,item.h);
   y-=height;
   if(place){
     const int left=modal.x2()-DialogLayout::inset-row->back().x-row->back().w;
     for(const auto& item:*row){
       auto* button=item.action->button;
       button->caption=item.action->caption;
       button->setBounds(toDisplay({left+item.x,y+height-item.h,item.w,item.h}));
     }
   }
   if(std::next(row)!=rows.rend())y-=DialogLayout::gap;
 }
 return preview.countY()+UiSpacing::labelHeight+DialogLayout::group-y+DialogLayout::footerInset;
}
}

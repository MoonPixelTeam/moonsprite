#include "editor.h"
#include "legacy_tools.h"
#include "native_preferences_language.h"

namespace moon::editor {

void Editor::smokeToolRailMatrix() {
  const auto path=assets_.parent_path()/"tool-rail-stage.txt";
  std::ofstream(path,std::ios::trunc)<<"begin\n";
  smoke_=true; homeOpen_=false; documentOpen_=true; pending_=Pending::None;
  replaceDocumentForSmoke(Document(16,12)); setBounds(gfx::Rect(0,0,1280,960)); fitCanvas(); refresh();
  auto require=[&](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
  // Rejected transitions must preserve the active tool and its reset owner.
  runToolCommand("tool.liquify");currentTools().liquifyReset.position=7;
  const auto reset=currentTools().liquifyReset;
  auto preserved=[&]{require(activeRailTool()=="liquify"&&currentTools().liquifyReset.position==reset.position&&currentTools().liquifyReset.identity==reset.identity&&currentTools().liquifyReset.revision==reset.revision,"Rejected tool transition changed active tool/reset baseline");};
  shapeDragging_=true;
  for(const char* command:{"tool.pencil","tool.eraser","tool.hand","tool.rotate","tool.text","tool.slice","tool.move","tool.selection","lasso","polygonLasso","magic","tool.shape","tool.line","tool.curve","tool.magicEraser","tool.smooth","tool.airbrush","tool.fill","tool.fill.gradient","tool.eyedropper","tool.zoom"}){runToolCommand(command);preserved();}
  activateRailTool("selection.brush");preserved();
  useEyedropperTool();preserved();useZoomTool();preserved();useMoveTool();preserved();
  shapeDragging_=false;
  selectionDragging_=true;useMoveTool();preserved();selectionDragging_=false;
  currentDocument().beginStroke({1,1},0xff010203);useTextTool();preserved();currentDocument().cancelStroke();
  gradientPending_=true;runToolCommand("tool.pencil");preserved();runToolCommand("tool.rotate");preserved();gradientPending_=false;
  require(!runToolCommand("tool.unknown"),"Unknown tool command was reported as supported");preserved();
  for(const char* command:{"tool.pencil","tool.fill","tool.fill.gradient","tool.selection","tool.shape","tool.line","tool.eyedropper","tool.zoom","tool.text","tool.move","tool.slice","tool.smooth","tool.airbrush"}){runToolCommand("tool.rotate");runToolCommand(command);require(!currentTools().rotateTool,"Accepted tool transition retained rotate state");}
  runToolCommand("tool.pencil");
  const int priorLocale=runtimePreferences_.index("general.language.Select");
  for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));configurePreferencesLanguage(*this,assets_,locale);for(const auto& group:legacyToolGroups())for(const auto& tool:group)for(const auto* field:{"label","description"}){const auto key=unicodeText(std::string("native.tool.")+tool.id+"."+field);const auto value=preferenceMessage(*this,key);require(!value.empty()&&value!=key,"Tool rail actual localized label/description missing");}toolRail_.front()->hover();const auto expected=preferenceMessage(*this,unicodeText("native.tool."+primaryRailTool(0)+".label"));require(status_.find(expected)==0,"Main rail hover does not use current localized primary tool");}
  runtimePreferences_.set("general.language.Select",std::to_string(priorLocale));configurePreferencesLanguage(*this,assets_,priorLocale);refresh();
  auto choose=[&](std::size_t group,int choice,const char* id){
    showToolGroup(group,true,choice);
    if(activeRailTool()!=id)
      throw std::runtime_error(std::string("tool rail click did not activate ")+id+" actual="+activeRailTool());
  };
  auto groupOf=[&](const char* id){
    for(std::size_t g=0;g<legacyToolGroups().size();++g)
      for(std::size_t i=0;i<legacyToolGroups()[g].size();++i)
        if(std::string(legacyToolGroups()[g][i].id)==id)return std::pair<std::size_t,int>{g,int(i)};
    throw std::runtime_error(std::string("missing legacy tool ")+id);
  };

  // Exercise every default raster entry through the same rail/flyout route used by users.
  for(std::size_t g=0;g<legacyToolGroups().size();++g) {
    const auto& entries=legacyToolGroups()[g];
    for(std::size_t i=0;i<entries.size();++i)
      if(isToolAvailableForSession(entries[i].id)) choose(g,int(i),entries[i].id);
  }
  require(isToolAvailableForSession("fill.bucket") && isToolAvailableForSession("fill.gradient"),"raster fill matrix");
  {auto [g,i]=groupOf("fill.bucket");showToolGroup(g,true,i);useFillTool();}
  require(fillToleranceInput_ && !fillToleranceInput_->hasFlags(ui::HIDDEN) &&
          fillContiguousButton_ && fillConnectivityButton_ && fillReferenceButton_,"bucket controls not connected");
  {auto [g,i]=groupOf("fill.gradient");showToolGroup(g,true,i);useGradientTool();}
  require(gradientType_ && !gradientType_->hasFlags(ui::HIDDEN) && gradientRadialButton_ &&
          gradientTolerance_ && gradientContiguous_ && gradientReference_ && gradientConnectivity_ &&
          gradientDither_ && gradientFreeformButton_ && gradientMode_,"gradient controls not connected");
  {auto [g,i]=groupOf("shape.rectangle");showToolGroup(g,true,i);useShapeTool(ShapeKind::Rectangle);}
  require(currentTools().shapeTool && shapeRoundedButton_ && shapeRatioButton_,"shape controls not connected");
  {auto [g,i]=groupOf("eyedropper");showToolGroup(g,true,i);useEyedropperTool();}
  require(eyedropperSourceButton_ && eyedropperForegroundButton_ && eyedropperBackgroundButton_ &&
          eyedropperReplaceButton_,"eyedropper controls not connected");
  std::ofstream(path,std::ios::app)<<"raster enabled\n";

  // Active mask keeps the legacy broad tool matrix, while special layers retain Magic Eraser's gate.
  smokeAttachedMasks();

  // Tilemap context is exercised by the existing tilemap migration smoke; this rail
  // check records the shared route without fabricating a tilemap layer in the editor.
  std::ofstream(path,std::ios::app)<<"mask enabled\ntilemap route delegated\ncomplete\n";
  replaceDocumentForSmoke(Document()); refresh();
}

}

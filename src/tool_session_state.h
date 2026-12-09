#pragma once
#include "airbrush.h"
#include "universal_brush.h"
#include "brush_dynamics.h"
#include "eyedropper_model.h"
#include "gradient_model.h"
#include "liquify.h"
#include "pattern_brush_library.h"
#include "shape_model.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace moon::workspace {
// Legacy DocumentSession owns these values directly. Gesture jobs, controls,
// shared colors and persisted defaults remain separate. Tab switching selects
// an owner and never copies individual tool settings.
struct TemporaryBrushCapture {int kind=0,mode=0,radius=4;bool rounded=false;std::uint64_t identity=0;};
// workspace-session::BrushProfile: only brush-owned parameters, not tool
// subtypes, selection, perfect-pixel preference or fill-layout settings.
struct BrushToolProfile {
 BrushOptions brush{};double angle{};std::string imageId;std::optional<PatternBrush> image;std::u32string imageName;bool imageTemporary{};
 FillTexture texture=FillTexture::Solid;int textureScale=1;PatternPaintMode paintMode=PatternPaintMode::Paint;
 bool thresholdMode=false,invert=false;int threshold=128,blackPoint=0,whitePoint=255;
 std::array<procedural::Settings,4> proceduralSettings=procedural::defaults();bool antialias=false;int antialiasStrength=20;
 dynamics::Settings dynamics{};
};
struct ToolSessionState {
 bool selectionTool{};
 bool shapeTool{};
 bool eyedropperTool{};
 bool zoomTool{};
 bool gradientTool{};
 bool fillTool{};
 bool handTool{};
 bool eraser{};
 bool moveTool{};
 bool textTool{};
 bool rotateTool{};
 bool smoothTool{};
 bool airbrushTool{};
 bool liquifyTool{};
 bool magicEraserTool{};
 bool sliceMode{};
 int selectionMode{};
 int selectionKind{};
 bool selectionRounded{};
 int selectionCornerRadius=4;
 bool selectionRotSprite{};
 int selectionBrushAngle{};
 WandOptions wandOptions{};
 ShapeKind shapeKind=ShapeKind::Rectangle;
 ShapeKind lineToolKind=ShapeKind::Line,shapeToolKind=ShapeKind::Rectangle;
 bool shapeRounded{};
 bool shapeRatio{};
 int shapeRadius=4;
 double shapeRatioWidth=1;
 double shapeRatioHeight=1;
 int curveAnchorCount=2;
 WandOptions fillOptions{};
 PatternFillOptions fillPattern{};
 PatternBrushSelection fillLibrarySelection{};
 std::u32string fillImageName{};
 bool rememberGradientTool{};
 bool gradientRadial{};
 int gradientDither{};
 WandOptions gradientOptions{};
 std::vector<GradientStop> gradientStops{};
 bool gradientConfirm{};
 bool gradientFreeform{};
 std::array<BrushOptions,2> brushProfiles{};
 std::array<BrushToolProfile,8> toolBrushProfiles{};
 bool toolBrushProfilesInitialized=false,toolBrushProfilesReadable=true;int lastBrushTool=-2,brushProfileOwner=0;
 std::vector<PatternBrush> fillPatternCandidates;

 std::array<InkMode,8> inkProfiles{};
 bool syncInkAcrossTools{};
 bool inkPreferencesReadable=true,dynamicsPreferencesReadable=true;
 std::string pencilImageBrushId{};
 double pencilImageBrushAngle{};
 std::optional<PatternBrush> pencilImageBrush{};
 dynamics::Settings brushDynamics{};
 AirbrushSettings airbrushSettings{};
 liquify::Options liquifyOptions{};
 liquify::ResetState liquifyReset;
 UniversalBrushOptions universalBrush{};
 int smoothStrength=50;
 int smoothAngle{};
 BrushOptions smoothBrush{};
 std::optional<BrushOptions> temporaryBrushReturnProfile{};
 std::optional<BrushToolProfile> patternBrushReturnProfile{};
 std::optional<TemporaryBrushCapture> temporaryBrushCapture;
 bool temporaryBrushActive=false;
 bool moveAutoSelect=true;
 bool magicEraserContiguous{};
};
}

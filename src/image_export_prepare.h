#pragma once
#include "image_export.h"
namespace moon {
// Shared scale/composite preparation; save encoders do not encode PNG first.
StaticImageExport prepareStaticImage(const Document&,StaticImageExportOptions,bool bmp=false);
// Source is a view into the composited pixels; only output rows are expanded.
bool writeScaledPngAtomic(const std::filesystem::path&,const Pixel* source,int width,int height,
                          int stride,int percent,ExportProtection,bool automatic,
                          const std::function<bool()>& cancelled);
}

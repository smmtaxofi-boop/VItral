#pragma once
#include "core/Document.h"

namespace compositor::ui {
std::shared_ptr<const GrayRaster> smartSubject(const Raster&,const std::function<bool()>&);
void renderSmartFilters(Layer&,const std::function<bool()>& cancelled,bool restoreSource=true);
}

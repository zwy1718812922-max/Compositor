#pragma once
#include "raster/brush-profile.h"
#include <QStringList>

namespace compositor {
struct BrushImportResult {
    std::vector<BrushProfile> profiles;
    QStringList notes;
};
// Bounded, read-only decoding. Imported profiles do not change the library
// until the caller accepts a selection in the preview dialog.
BrushImportResult importBrushFile(const QString &path);
}

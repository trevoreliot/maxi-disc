// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelstyle.h"

#include <QImage>

namespace mmm {

// Extracts dominant colours (median-cut quantization) and average perimeter edge colour from
// cover art, feeding defaultLabelStyle().
LabelPaletteData extractLabelPalette(const QImage &image, int numColors = 6);

// Loads cover art from a LabelAlbum (`coverPath`, else `coverData`). Returns a null QImage if none.
QImage loadLabelCoverImage(const LabelAlbum &album);

} // namespace mmm

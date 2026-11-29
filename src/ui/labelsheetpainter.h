// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelgeometry.h"
#include "labellayout.h"
#include "labelstyle.h"

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace mmm {

struct LabelSheetItem
{
    LabelAlbum album;
    std::optional<LabelStyle> style; // nullopt -> auto-derived from cover art palette
    QImage coverImage;               // optional pre-loaded image; else loaded from album.coverPath/coverData
};

struct LabelRenderOptions
{
    SheetConfig config;
    bool showGuides = false; // cut (black), bleed (cyan), safe (magenta dashed) outlines
    int previewDpi = 150;    // 0 = skip QImage page previews
};

struct LabelAlbumWarnings
{
    int albumIndex = 0;
    QString albumLabel;
    QStringList warnings;
};

struct LabelRenderResult
{
    bool ok = false;
    QString pdfPath;
    int pageCount = 0;
    QList<LabelPlacement> placements;
    QList<QImage> previewPages;
    QList<LabelAlbumWarnings> warnings;
    QString error;
};

// Renders MiniDisc label sheets to vector PDF (QPdfWriter) at exact physical mm dimensions
// and to raster QImage page previews using the same QPainter drawing pipeline.
class LabelSheetPainter
{
public:
    static LabelRenderResult renderSheet(const QList<LabelSheetItem> &items,
                                         const QString &pdfPath,
                                         const LabelRenderOptions &options = {});

    // Placeholder labels with bleed/cut/safe guides and 100 mm calibration ruler for checking
    // printer scaling. If `albumCount` <= 0, fills `pages` pages to sheetCapacity().
    static LabelRenderResult renderTestSheet(const QString &pdfPath,
                                             const SheetConfig &cfg = {},
                                             int pages = 2,
                                             int albumCount = 0,
                                             int previewDpi = 150);

    // Crops `src` to aspect ratio `widthMm : heightMm` around (focusX, focusY) and resamples to `dpi`.
    static QImage cropCoverForLabel(const QImage &src,
                                    double widthMm,
                                    double heightMm,
                                    double focusX = 0.5,
                                    double focusY = 0.5,
                                    int dpi = kLabelArtDpi);
};

} // namespace mmm

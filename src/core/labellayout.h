// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelgeometry.h"

#include <QList>

namespace mmm {

enum class LabelLayoutMode
{
    StraightEdge, // 4-up self-contained zoned grid aligned for a 12" straight-edge paper cutter
    Compact,      // MaxRects 2D bin packing with 90° rotation (maximum sheet density)
};

QString labelLayoutModeName(LabelLayoutMode mode);
std::optional<LabelLayoutMode> labelLayoutModeFromName(QStringView name);

struct SheetConfig
{
    Paper paper = Paper::Letter;
    LabelLayoutMode layoutMode = LabelLayoutMode::StraightEdge;
    double margin = 6.0; // printer-safe margin on every page edge, mm
    double gutter = 3.0; // clear space between neighbouring bleed boxes (crop marks go here), mm
    double footer = 12.0; // band at the bottom reserved for the 100 mm ruler and print note, mm

    std::pair<double, double> pageSizeMm() const { return paperSizeMm(paper); }

    LabelRect contentArea() const
    {
        const auto [w, h] = pageSizeMm();
        return {margin, margin, w - 2.0 * margin, h - 2.0 * margin - footer};
    }

    LabelRect footerArea() const
    {
        const auto [w, h] = pageSizeMm();
        return {margin, h - margin - footer, w - 2.0 * margin, footer};
    }
};

struct LabelRequest
{
    LabelKind kind = LabelKind::Disc;
    int album = 0; // index into the run's album list
};

struct LabelPlacement
{
    int page = 0;
    LabelKind kind = LabelKind::Disc;
    int album = 0;
    double x = 0.0; // top-left of the cut box as it sits on the page, mm
    double y = 0.0;
    bool rotated = false; // turned 90° clockwise: label's top edge faces the page's right edge

    LabelSpec spec() const { return labelSpec(kind); }

    LabelRect cut() const
    {
        const LabelSpec s = spec();
        const double cw = rotated ? s.h : s.w;
        const double ch = rotated ? s.w : s.h;
        return {x, y, cw, ch};
    }

    LabelRect bleed() const { return cut().outset(spec().bleed); }
};

QList<LabelRequest> albumLabelRequests(int nAlbums, const QList<LabelKind> &kinds = albumLabelKinds());

// Packs labels onto pages according to `cfg.layoutMode` (StraightEdge zoned grid or Compact MaxRects).
// Returns an empty list if `requests` is empty or a label cannot fit within the content area.
QList<LabelPlacement> packLabels(const QList<LabelRequest> &requests, const SheetConfig &cfg);

int sheetPageCount(const QList<LabelPlacement> &placements);

// Maximum number of albums whose full label sets fit on `pages` pages.
int sheetCapacity(const SheetConfig &cfg, int pages, const QList<LabelKind> &kinds = albumLabelKinds());

} // namespace mmm

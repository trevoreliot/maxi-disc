// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelgeometry.h"

#include <algorithm>
#include <cmath>

namespace mmm {

namespace {

// Cubic Bézier approximation of a quarter circle: 4 * (sqrt(2) - 1) / 3.
constexpr double kQuarterCircleKappa = 0.55228474983079339840;

} // namespace

std::pair<double, double> paperSizeMm(Paper paper)
{
    switch (paper) {
    case Paper::Letter:
        return {215.9, 279.4};
    case Paper::A4:
        return {210.0, 297.0};
    }
    return {215.9, 279.4};
}

QString paperName(Paper paper)
{
    switch (paper) {
    case Paper::Letter:
        return QStringLiteral("letter");
    case Paper::A4:
        return QStringLiteral("a4");
    }
    return QStringLiteral("letter");
}

QString cupsMediaName(Paper paper)
{
    switch (paper) {
    case Paper::Letter:
        return QStringLiteral("Letter");
    case Paper::A4:
        return QStringLiteral("A4");
    }
    return QStringLiteral("Letter");
}

std::optional<Paper> paperFromName(QStringView name)
{
    const QString lower = name.toString().trimmed().toLower();
    if (lower == QLatin1StringView("letter"))
        return Paper::Letter;
    if (lower == QLatin1StringView("a4"))
        return Paper::A4;
    return std::nullopt;
}

std::optional<Paper> paperFromSizeMm(double widthMm, double heightMm, double toleranceMm)
{
    for (const Paper p : {Paper::Letter, Paper::A4}) {
        const auto [pw, ph] = paperSizeMm(p);
        if (std::abs(widthMm - pw) < toleranceMm && std::abs(heightMm - ph) < toleranceMm)
            return p;
    }
    return std::nullopt;
}

LabelSpec labelSpec(LabelKind kind)
{
    switch (kind) {
    case LabelKind::Disc:
        return {LabelKind::Disc, 37.0, 54.0, 1.0, 0.9, 1.35, LabelShape::Disc};
    case LabelKind::DiscSpine:
        return {LabelKind::DiscSpine, 58.5, 3.5, 1.0, 1.5, 0.3, LabelShape::Rect};
    case LabelKind::CaseFront:
        return {LabelKind::CaseFront, 70.0, 50.0, 1.0, 2.0, 2.0, LabelShape::Rect};
    case LabelKind::CaseBack:
        return {LabelKind::CaseBack, 70.0, 50.0, 1.0, 2.0, 2.0, LabelShape::Rect};
    case LabelKind::CaseSpine:
        return {LabelKind::CaseSpine, 60.0, 3.5, 1.0, 1.5, 0.3, LabelShape::Rect};
    }
    return {LabelKind::Disc, 37.0, 54.0, 1.0, 0.9, 1.35, LabelShape::Disc};
}

QString labelKindName(LabelKind kind)
{
    switch (kind) {
    case LabelKind::Disc:
        return QStringLiteral("disc");
    case LabelKind::DiscSpine:
        return QStringLiteral("disc_spine");
    case LabelKind::CaseFront:
        return QStringLiteral("case_front");
    case LabelKind::CaseBack:
        return QStringLiteral("case_back");
    case LabelKind::CaseSpine:
        return QStringLiteral("case_spine");
    }
    return QStringLiteral("disc");
}

QList<LabelKind> albumLabelKinds()
{
    return {
        LabelKind::Disc,
        LabelKind::CaseFront,
        LabelKind::CaseBack,
        LabelKind::DiscSpine,
        LabelKind::CaseSpine,
    };
}

QList<LabelPathOp> rectPath(const LabelRect &r)
{
    return {
        {LabelPathOp::Type::MoveTo, r.x, r.y},
        {LabelPathOp::Type::LineTo, r.x1(), r.y},
        {LabelPathOp::Type::LineTo, r.x1(), r.y1()},
        {LabelPathOp::Type::LineTo, r.x, r.y1()},
        {LabelPathOp::Type::Close},
    };
}

QList<LabelPathOp> discPath(double x, double y, double offset)
{
    const LabelSpec spec = labelSpec(LabelKind::Disc);
    const double d = offset;
    const double x0 = x - d;
    const double y0 = y - d;
    const double x1 = x + spec.w + d;
    const double y1 = y + spec.h + d;
    // Offsetting a 45° chamfer outward by d moves its legs by d * (2 - sqrt(2)).
    const double c = kDiscChamferMm + d * (2.0 - std::sqrt(2.0));
    const double r = std::max(kDiscRadiusMm + d, 0.0);
    const double k = r * kQuarterCircleKappa;

    return {
        {LabelPathOp::Type::MoveTo, x0 + c, y0},
        {LabelPathOp::Type::LineTo, x1 - r, y0},
        // top-right, rounded
        {LabelPathOp::Type::CubicTo, x1 - r + k, y0, x1, y0 + r - k, x1, y0 + r},
        {LabelPathOp::Type::LineTo, x1, y1 - c},
        // bottom-right, chamfered
        {LabelPathOp::Type::LineTo, x1 - c, y1},
        {LabelPathOp::Type::LineTo, x0 + r, y1},
        // bottom-left, rounded
        {LabelPathOp::Type::CubicTo, x0 + r - k, y1, x0, y1 - r + k, x0, y1 - r},
        {LabelPathOp::Type::LineTo, x0, y0 + c},
        // closes top-left chamfer
        {LabelPathOp::Type::Close},
    };
}

QList<LabelPathOp> labelPath(const LabelSpec &spec, double x, double y, double offset)
{
    if (spec.shape == LabelShape::Disc)
        return discPath(x, y, offset);
    return rectPath(LabelRect{x, y, spec.w, spec.h}.outset(offset));
}

LabelRect safeRect(const LabelSpec &spec, double x, double y)
{
    return {x + spec.safeX, y + spec.safeY, spec.w - 2.0 * spec.safeX, spec.h - 2.0 * spec.safeY};
}

int labelArtPxNeeded()
{
    const LabelSpec disc = labelSpec(LabelKind::Disc);
    const LabelSpec front = labelSpec(LabelKind::CaseFront);
    const double longest = std::max(
        std::max(disc.w, disc.h) + 2.0 * disc.bleed,
        std::max(front.w, front.h) + 2.0 * front.bleed);
    return static_cast<int>(std::ceil(longest / 25.4 * static_cast<double>(kLabelArtDpi)));
}

} // namespace mmm

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringView>

#include <optional>
#include <utility>

namespace mmm {

// Every physical dimension for MiniDisc labels, in millimetres.
// Coordinates use top-left origin with y increasing downward (matching physical measurement).
inline constexpr double kMmPerPt = 25.4 / 72.0;
inline constexpr double kDiscChamferMm = 2.12; // leg length of the 45° chamfers
inline constexpr double kDiscRadiusMm = 1.0;   // radius of the two rounded corners
inline constexpr int kLabelArtDpi = 300;

constexpr double mmToPt(double mm)
{
    return mm / kMmPerPt;
}

constexpr double ptToMm(double pt)
{
    return pt * kMmPerPt;
}

struct LabelRect
{
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;

    constexpr double x1() const { return x + w; }
    constexpr double y1() const { return y + h; }

    constexpr LabelRect outset(double d) const
    {
        return {x - d, y - d, w + 2.0 * d, h + 2.0 * d};
    }

    constexpr bool intersects(const LabelRect &o) const
    {
        return x < o.x1() && o.x < x1() && y < o.y1() && o.y < y1();
    }

    constexpr bool contains(const LabelRect &o) const
    {
        return x <= o.x && y <= o.y && o.x1() <= x1() && o.y1() <= y1();
    }

    bool operator==(const LabelRect &o) const = default;
};

enum class Paper
{
    Letter,
    A4,
};

enum class LabelKind
{
    Disc,
    DiscSpine,
    CaseFront,
    CaseBack,
    CaseSpine,
};

enum class LabelShape
{
    Rect,
    Disc, // chamfered top-left/bottom-right, rounded top-right/bottom-left
};

struct LabelSpec
{
    LabelKind kind = LabelKind::Disc;
    double w = 0.0;     // cut width, mm
    double h = 0.0;     // cut height, mm
    double bleed = 0.0; // art extends this far past the cut line on every side, mm
    double safeX = 0.0; // text/important content stays this far inside the cut line, mm
    double safeY = 0.0;
    LabelShape shape = LabelShape::Rect;
};

// Outline path operations in mm (top-left origin, y down).
struct LabelPathOp
{
    enum class Type
    {
        MoveTo,
        LineTo,
        CubicTo,
        Close,
    };

    Type type = Type::MoveTo;
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
    double x3 = 0.0;
    double y3 = 0.0;
};

std::pair<double, double> paperSizeMm(Paper paper);
QString paperName(Paper paper);
QString cupsMediaName(Paper paper);
std::optional<Paper> paperFromName(QStringView name);
std::optional<Paper> paperFromSizeMm(double widthMm, double heightMm, double toleranceMm = 1.0);

LabelSpec labelSpec(LabelKind kind);
QString labelKindName(LabelKind kind);
QList<LabelKind> albumLabelKinds();

QList<LabelPathOp> rectPath(const LabelRect &r);
// Disc label outline with its cut box at (x, y), grown outward by `offset` mm.
// Positive offset gives the bleed path; negative gives the safe path.
QList<LabelPathOp> discPath(double x, double y, double offset = 0.0);
QList<LabelPathOp> labelPath(const LabelSpec &spec, double x, double y, double offset = 0.0);
LabelRect safeRect(const LabelSpec &spec, double x, double y);

// Minimum square cover dimension (px) needed to print every art label at kLabelArtDpi.
int labelArtPxNeeded();

} // namespace mmm

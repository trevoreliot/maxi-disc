// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelsheetpainter.h"

#include "labelfonts.h"
#include "labelpalette.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPen>

#include <algorithm>
#include <cmath>
#include <functional>

namespace mmm {

namespace {

constexpr double kHairlinePt = 0.25;
constexpr double kCropOffsetMm = 0.5;
constexpr int kRulerMm = 100;

constexpr double kMinHScale = 0.80;
constexpr double kSpineMaxPt = 7.5;
constexpr double kSpineMinPt = 5.0;
constexpr double kTrackMaxPt = 7.0;
constexpr double kTrackMinPt = 4.5;
constexpr double kBackTitleMaxPt = 10.0;
constexpr double kBackTitleMinPt = 6.0;
constexpr double kBackMetaPt = 5.5;
constexpr double kPanelTitleMaxPt = 16.0;
constexpr double kPanelTitleMinPt = 7.0;
constexpr double kPanelMetaMaxPt = 8.0;
constexpr double kPanelMetaMinPt = 5.0;
constexpr double kLineSpacing = 1.25;
constexpr double kColumnGapMm = 3.0;
constexpr double kColumnCostPt = 1.0;
constexpr double kPanelArtGapMm = 1.5;

const QString kEllipsis = QStringLiteral("…");

// Device-space coordinate helper: callers work in mm (y down), while fonts stay in true pt.
class MmPainter
{
public:
    MmPainter(QPainter &painter, double dpi)
        : m_p(painter)
        , m_dpi(dpi)
        , m_pxPerMm(dpi / 25.4)
    {
    }

    QPainter &painter() { return m_p; }
    double dpi() const { return m_dpi; }
    double pxPerMm() const { return m_pxPerMm; }

    double toPx(double mm) const { return mm * m_pxPerMm; }
    double toMm(double px) const { return px / m_pxPerMm; }
    double ptToPx(double pt) const { return pt * m_dpi / 72.0; }

    QPointF pt(double xMm, double yMm) const { return {toPx(xMm), toPx(yMm)}; }
    QRectF rect(const LabelRect &r) const { return {toPx(r.x), toPx(r.y), toPx(r.w), toPx(r.h)}; }

    QPainterPath toPainterPath(const QList<LabelPathOp> &ops) const
    {
        QPainterPath path;
        for (const LabelPathOp &op : ops) {
            switch (op.type) {
            case LabelPathOp::Type::MoveTo:
                path.moveTo(pt(op.x1, op.y1));
                break;
            case LabelPathOp::Type::LineTo:
                path.lineTo(pt(op.x1, op.y1));
                break;
            case LabelPathOp::Type::CubicTo:
                path.cubicTo(pt(op.x1, op.y1), pt(op.x2, op.y2), pt(op.x3, op.y3));
                break;
            case LabelPathOp::Type::Close:
                path.closeSubpath();
                break;
            }
        }
        return path;
    }

    void drawLine(double x0, double y0, double x1, double y1)
    {
        m_p.drawLine(pt(x0, y0), pt(x1, y1));
    }

    double widthMm(const QString &text, const QString &fontStem, double sizePt, double hscale = 1.0) const
    {
        const QFont font = LabelFonts::makeFont(fontStem, sizePt);
        const QFontMetricsF fm(font, m_p.device());
        return toMm(fm.horizontalAdvance(text)) * hscale;
    }

    double capMm(const QString &fontStem, double sizePt) const
    {
        const QFont font = LabelFonts::makeFont(fontStem, sizePt);
        const QFontMetricsF fm(font, m_p.device());
        const double cap = fm.capHeight();
        return toMm(cap > 0.0 ? cap : fm.ascent() * 0.72);
    }

    double descentMm(const QString &fontStem, double sizePt) const
    {
        const QFont font = LabelFonts::makeFont(fontStem, sizePt);
        const QFontMetricsF fm(font, m_p.device());
        return toMm(fm.descent());
    }

private:
    QPainter &m_p;
    double m_dpi = 300.0;
    double m_pxPerMm = 300.0 / 25.4;
};

struct TextSegment
{
    QString text;
    QString colorHex;
};

struct TextFit
{
    QString text;
    double sizePt = 7.0;
    double hscale = 1.0;
    bool shortened = false;
};

QString ellipsizeText(const MmPainter &mp,
                      QString text,
                      const QString &fontStem,
                      double sizePt,
                      double hscale,
                      double maxWMm)
{
    if (mp.widthMm(text, fontStem, sizePt, hscale) <= maxWMm + 1e-6)
        return text;
    while (!text.isEmpty()
           && mp.widthMm(text.trimmed() + kEllipsis, fontStem, sizePt, hscale) > maxWMm) {
        text.chop(1);
    }
    return text.trimmed() + kEllipsis;
}

TextFit fitText(const MmPainter &mp,
                const QString &text,
                const QString &fontStem,
                double maxWMm,
                double maxPt,
                double minPt)
{
    // Measure at reference 10 pt to avoid rounding artifacts at 1 pt.
    const double w10 = mp.widthMm(text, fontStem, 10.0);
    if (w10 <= 0.0)
        return {text, maxPt, 1.0, false};
    const double w1 = w10 / 10.0;
    const double size = std::min(maxPt, maxWMm / w1);
    if (size >= minPt)
        return {text, size, 1.0, false};
    const double hscale = maxWMm / (w1 * minPt);
    if (hscale >= kMinHScale)
        return {text, minPt, hscale, false};
    return {ellipsizeText(mp, text, fontStem, minPt, kMinHScale, maxWMm), minPt, kMinHScale, true};
}

enum class TextAlign { Left, Center, Right };

void drawSegments(MmPainter &mp,
                  double xMm,
                  double baselineMm,
                  const QList<TextSegment> &segments,
                  const QString &fontStem,
                  double sizePt,
                  double hscale = 1.0,
                  TextAlign align = TextAlign::Left)
{
    if (align != TextAlign::Left) {
        double totalW = 0.0;
        for (const TextSegment &seg : segments)
            totalW += mp.widthMm(seg.text, fontStem, sizePt, hscale);
        xMm -= (align == TextAlign::Right) ? totalW : totalW / 2.0;
    }

    const QFont font = LabelFonts::makeFont(fontStem, sizePt);
    const QFontMetricsF fm(font, mp.painter().device());

    mp.painter().save();
    mp.painter().translate(mp.pt(xMm, baselineMm));
    if (std::abs(hscale - 1.0) > 1e-4)
        mp.painter().scale(hscale, 1.0);
    mp.painter().setFont(font);
    double cursorPx = 0.0;
    for (const TextSegment &seg : segments) {
        mp.painter().setPen(QColor(seg.colorHex));
        mp.painter().drawText(QPointF(cursorPx, 0.0), seg.text);
        cursorPx += fm.horizontalAdvance(seg.text);
    }
    mp.painter().restore();
}

struct PreparedAlbum
{
    LabelAlbum album;
    LabelStyle style;
    QImage cover;
    QStringList warnings;

    QString cased(const QString &text) const { return style.uppercase ? text.toUpper() : text; }

    void warn(const QString &msg)
    {
        if (!warnings.contains(msg))
            warnings.append(msg);
    }
};

LabelRect bleedBox(LabelKind kind)
{
    const LabelSpec spec = labelSpec(kind);
    return LabelRect{0.0, 0.0, spec.w, spec.h}.outset(spec.bleed);
}

void fillRect(MmPainter &mp, const LabelRect &r, const QString &hexColor)
{
    mp.painter().fillRect(mp.rect(r), QColor(hexColor));
}

void drawArt(MmPainter &mp,
             const QImage &cover,
             const LabelRect &r,
             double focusX = 0.5,
             double focusY = 0.5)
{
    if (cover.isNull())
        return;
    const int targetDpi = static_cast<int>(std::lround(std::min(mp.dpi(), static_cast<double>(kLabelArtDpi))));
    const QImage cropped = LabelSheetPainter::cropCoverForLabel(cover, r.w, r.h, focusX, focusY, std::max(72, targetDpi));
    mp.painter().drawImage(mp.rect(r), cropped);
}

void paintDiscLabel(MmPainter &mp, LabelKind kind, PreparedAlbum &ctx)
{
    const LabelRect box = bleedBox(kind);
    if (!ctx.cover.isNull()) {
        drawArt(mp, ctx.cover, box, ctx.style.discFocus, 0.5);
        return;
    }
    const LabelSpec spec = labelSpec(kind);
    fillRect(mp, box, ctx.style.bg);
    const TextFit f = fitText(mp, ctx.cased(ctx.album.title), ctx.style.titleFont, spec.w - 2.0 * spec.safeX, 12.0, 6.0);
    drawSegments(mp, spec.w / 2.0, spec.h / 2.0, {{f.text, ctx.style.fg}},
                 ctx.style.titleFont, f.sizePt, f.hscale, TextAlign::Center);
}

void paintSpineLabel(MmPainter &mp, LabelKind kind, PreparedAlbum &ctx)
{
    const LabelSpec spec = labelSpec(kind);
    const LabelStyle &s = ctx.style;
    fillRect(mp, bleedBox(kind), s.bg);

    QList<TextSegment> segments;
    if (!ctx.album.spineText.isEmpty()) {
        segments.append({ctx.cased(ctx.album.spineText), s.fg});
    } else {
        segments.append({ctx.cased(ctx.album.artist), s.fg});
        segments.append({QStringLiteral("  %1  ").arg(s.separator), s.accent});
        segments.append({ctx.cased(ctx.album.title), s.fg});
    }

    QString combined;
    for (const TextSegment &seg : segments)
        combined += seg.text;

    const TextFit f = fitText(mp, combined, s.spineFont, spec.w - 2.0 * spec.safeX, kSpineMaxPt, kSpineMinPt);
    if (f.shortened) {
        ctx.warn(QStringLiteral("spine text too long even squeezed ('%1'); set custom spine text").arg(combined));
        segments = {{f.text, s.fg}};
    } else if (f.hscale < 0.999) {
        ctx.warn(QStringLiteral("spine text squeezed to %1% width at %2 pt")
                     .arg(static_cast<int>(std::lround(f.hscale * 100.0)))
                     .arg(f.sizePt, 0, 'g', 3));
    }

    const double baseline = spec.h / 2.0 + mp.capMm(s.spineFont, f.sizePt) / 2.0;
    drawSegments(mp, spec.w / 2.0, baseline, segments, s.spineFont, f.sizePt, f.hscale, TextAlign::Center);
}

void paintFrontPanelText(MmPainter &mp, PreparedAlbum &ctx, const LabelRect &panel)
{
    const LabelStyle &s = ctx.style;
    const QString title = ctx.cased(ctx.album.title);
    QStringList metaParts;
    if (!ctx.album.artist.isEmpty())
        metaParts.append(ctx.album.artist);
    if (!ctx.album.displayYear().isEmpty())
        metaParts.append(ctx.album.displayYear());
    const QString meta = metaParts.join(QStringLiteral(" · "));

    const double cap1 = mp.capMm(s.titleFont, 10.0) / 10.0;
    const double cap2 = mp.capMm(s.textFont, 10.0) / 10.0;
    const double maxTitlePt = cap1 > 0.0 ? std::min(kPanelTitleMaxPt, 0.55 * panel.w / cap1) : kPanelTitleMaxPt;
    const double maxMetaPt = cap2 > 0.0 ? std::min(kPanelMetaMaxPt, 0.25 * panel.w / cap2) : kPanelMetaMaxPt;
    const TextFit f1 = fitText(mp, title, s.titleFont, panel.h, std::max(kPanelTitleMinPt, maxTitlePt), kPanelTitleMinPt);
    const TextFit f2 = fitText(mp, meta, s.textFont, panel.h, std::max(kPanelMetaMinPt, maxMetaPt), kPanelMetaMinPt);
    if (f1.shortened || f2.shortened)
        ctx.warn(QStringLiteral("front panel text shortened; consider front: fill or a shorter title"));

    const double cap1H = mp.capMm(s.titleFont, f1.sizePt);
    const double cap2H = mp.capMm(s.textFont, f2.sizePt);
    const double gap = 0.4 * cap1H;
    const double block = cap1H + gap + cap2H + mp.descentMm(s.textFont, f2.sizePt);
    const double x = panel.x + (panel.w - block) / 2.0;
    const double base1 = x + cap1H;
    const double base2 = base1 + gap + cap2H;

    auto drawRotated = [&](double baseMm, const TextFit &f, const QString &fontStem, const QString &colorHex) {
        if (f.text.isEmpty())
            return;
        const double lengthMm = mp.widthMm(f.text, fontStem, f.sizePt, f.hscale);
        mp.painter().save();
        mp.painter().translate(mp.pt(baseMm, panel.y + (panel.h + lengthMm) / 2.0));
        mp.painter().rotate(-90.0); // reads bottom-to-top, glyph tops point left
        drawSegments(mp, 0.0, 0.0, {{f.text, colorHex}}, fontStem, f.sizePt, f.hscale, TextAlign::Left);
        mp.painter().restore();
    };
    drawRotated(base1, f1, s.titleFont, s.fg);
    drawRotated(base2, f2, s.textFont, s.accent);
}

void paintFrontLabel(MmPainter &mp, LabelKind kind, PreparedAlbum &ctx)
{
    const LabelSpec spec = labelSpec(kind);
    const LabelStyle &s = ctx.style;
    const LabelRect box = bleedBox(kind);
    fillRect(mp, box, s.bg);

    if (!ctx.cover.isNull() && s.front == FrontLayout::Fill) {
        drawArt(mp, ctx.cover, box, 0.5, s.frontFocus);
        return;
    }
    if (ctx.cover.isNull()) {
        paintFrontPanelText(mp, ctx, LabelRect{spec.safeX, spec.safeY, spec.w - 2.0 * spec.safeX, spec.h - 2.0 * spec.safeY});
        return;
    }

    const double side = box.h; // square cover filling the bleed box height (52 mm)
    LabelRect art;
    LabelRect panel;
    if (s.front == FrontLayout::FitLeft) {
        art = {box.x, box.y, side, side};
        panel = {art.x1() + kPanelArtGapMm, spec.safeY,
                 spec.w - spec.safeX - art.x1() - kPanelArtGapMm, spec.h - 2.0 * spec.safeY};
    } else {
        art = {box.x1() - side, box.y, side, side};
        panel = {spec.safeX, spec.safeY,
                 art.x - kPanelArtGapMm - spec.safeX, spec.h - 2.0 * spec.safeY};
    }
    drawArt(mp, ctx.cover, art);
    paintFrontPanelText(mp, ctx, panel);
}

struct BackRow
{
    QString number;
    QString title;
    QString duration;
    bool heading = false;
};

QList<BackRow> buildBackRows(const PreparedAlbum &ctx)
{
    const LabelStyle &s = ctx.style;
    const auto &tracks = ctx.album.tracks;
    bool multiDisc = false;
    if (!tracks.isEmpty()) {
        const int firstDisc = tracks.first().disc;
        for (const LabelTrack &t : tracks) {
            if (t.disc != firstDisc) {
                multiDisc = true;
                break;
            }
        }
    }

    QList<BackRow> rows;
    int currentDisc = -1;
    for (const LabelTrack &t : tracks) {
        if (multiDisc && t.disc != currentDisc) {
            currentDisc = t.disc;
            rows.append({{}, QStringLiteral("DISC %1").arg(currentDisc), {}, true});
        }
        QString num;
        switch (s.numbering) {
        case TrackNumbering::ZeroPadded:
            num = QStringLiteral("%1").arg(t.number, 2, 10, QLatin1Char('0'));
            break;
        case TrackNumbering::Plain:
            num = QStringLiteral("%1.").arg(t.number);
            break;
        case TrackNumbering::None:
            break;
        }
        rows.append({num, t.title, s.durations ? formatLabelDuration(t.durationSec) : QString(), false});
    }
    return rows;
}

double trackTitleRoomMm(const MmPainter &mp, const BackRow &r, const QString &fontStem, double sizePt, double colWMm)
{
    const double numW = r.number.isEmpty() ? 0.0 : mp.widthMm(QStringLiteral("00"), fontStem, sizePt) + 1.2;
    const double durW = r.duration.isEmpty() ? 0.0 : mp.widthMm(r.duration, fontStem, sizePt) + 1.2;
    return std::max(1.0, colWMm - numW - durW);
}

struct BackTrackLayout
{
    int columns = 1;
    double sizePt = kTrackMinPt;
    double hscale = 1.0;
};

std::optional<BackTrackLayout> planBackTracks(const MmPainter &mp,
                                              const QList<BackRow> &rows,
                                              const QString &fontStem,
                                              const LabelRect &area,
                                              const QList<int> &columnChoices)
{
    std::optional<BackTrackLayout> best;
    for (const int n : columnChoices) {
        const double colW = (area.w - static_cast<double>(n - 1) * kColumnGapMm) / static_cast<double>(n);
        for (double size = kTrackMaxPt; size >= kTrackMinPt - 1e-9; size -= 0.25) {
            const double lineMm = ptToMm(size * kLineSpacing);
            const int perCol = static_cast<int>(std::floor(area.h / lineMm));
            if (perCol * n < static_cast<int>(rows.size()))
                continue;
            double worst = 1.0;
            for (const BackRow &r : rows) {
                if (r.heading)
                    continue;
                const double w = std::max(mp.widthMm(r.title, fontStem, size), 1e-6);
                worst = std::min(worst, trackTitleRoomMm(mp, r, fontStem, size, colW) / w);
            }
            const double hscale = std::min(1.0, worst);
            if (hscale >= 0.85) {
                const BackTrackLayout cand{n, size, hscale};
                const double candScore = cand.sizePt - kColumnCostPt * static_cast<double>(cand.columns);
                const double bestScore = best ? (best->sizePt - kColumnCostPt * static_cast<double>(best->columns)) : -1e9;
                if (!best || candScore > bestScore)
                    best = cand;
                break;
            }
        }
    }
    return best;
}

void paintBackLabel(MmPainter &mp, LabelKind kind, PreparedAlbum &ctx)
{
    const LabelSpec spec = labelSpec(kind);
    const LabelStyle &s = ctx.style;
    fillRect(mp, bleedBox(kind), s.bg);

    const double x0 = spec.safeX;
    const double y0 = spec.safeY;
    const double w = spec.w - 2.0 * spec.safeX;

    // Header: album title, then artist · year · total time, then accent rule.
    const TextFit title = fitText(mp, ctx.cased(ctx.album.title), s.titleFont, w, kBackTitleMaxPt, kBackTitleMinPt);
    double y = y0 + mp.capMm(s.titleFont, title.sizePt);
    drawSegments(mp, x0, y, {{title.text, s.fg}}, s.titleFont, title.sizePt, title.hscale);

    double totalSec = 0.0;
    for (const LabelTrack &t : ctx.album.tracks)
        totalSec += std::max(0.0, t.durationSec);
    QStringList metaParts;
    if (!ctx.album.artist.isEmpty())
        metaParts.append(ctx.album.artist);
    if (!ctx.album.displayYear().isEmpty())
        metaParts.append(ctx.album.displayYear());
    if (s.durations) {
        const QString totalStr = formatLabelDuration(totalSec);
        if (!totalStr.isEmpty())
            metaParts.append(totalStr);
    }
    const TextFit meta = fitText(mp, metaParts.join(QStringLiteral(" · ")), s.textFont, w, kBackMetaPt, 4.5);
    y += 1.2 + mp.capMm(s.textFont, meta.sizePt);
    drawSegments(mp, x0, y, {{meta.text, s.accent}}, s.textFont, meta.sizePt, meta.hscale);
    y += mp.descentMm(s.textFont, meta.sizePt) + 0.8;

    mp.painter().save();
    mp.painter().setPen(QPen(QColor(s.accent), mp.ptToPx(0.4)));
    mp.drawLine(x0, y, x0 + w, y);
    mp.painter().restore();
    y += 1.2;

    const QList<BackRow> rows = buildBackRows(ctx);
    if (rows.isEmpty()) {
        ctx.warn(QStringLiteral("no tracks to list on the slipcase back"));
        return;
    }

    const LabelRect area{x0, y, w, spec.h - spec.safeY - y};
    const QList<int> colChoices = (s.columns > 0) ? QList<int>{s.columns} : QList<int>{1, 2, 3};
    BackTrackLayout layout = planBackTracks(mp, rows, s.textFont, area, colChoices)
                                 .value_or(BackTrackLayout{s.columns > 0 ? s.columns : 3, kTrackMinPt, 0.85});

    const double lineMm = ptToMm(layout.sizePt * kLineSpacing);
    const int room = std::max(1, static_cast<int>(std::floor(area.h / lineMm)));
    const int nRows = static_cast<int>(rows.size());
    const int perCol = std::min(room, (nRows + layout.columns - 1) / layout.columns);
    const double colW = (area.w - static_cast<double>(layout.columns - 1) * kColumnGapMm) / static_cast<double>(layout.columns);
    const QString dimColor = mixColor(s.fg, s.bg, 0.35);
    const double numW = mp.widthMm(QStringLiteral("00"), s.textFont, layout.sizePt) + 1.2;

    const int capacity = perCol * layout.columns;
    if (nRows > capacity)
        ctx.warn(QStringLiteral("track list doesn't fit: %1 rows, room for %2").arg(nRows).arg(capacity));
    if (layout.hscale < 0.95) {
        ctx.warn(QStringLiteral("track titles squeezed to %1% width at %2 pt")
                     .arg(static_cast<int>(std::lround(layout.hscale * 100.0)))
                     .arg(layout.sizePt, 0, 'g', 3));
    }

    int shortenedCount = 0;
    const int limit = std::min(nRows, capacity);
    const double capH = mp.capMm(s.textFont, layout.sizePt);
    for (int i = 0; i < limit; ++i) {
        const BackRow &r = rows.at(i);
        const int col = i / perCol;
        const int row = i % perCol;
        const double cx = area.x + static_cast<double>(col) * (colW + kColumnGapMm);
        const double base = area.y + static_cast<double>(row) * lineMm + capH;

        if (r.heading) {
            drawSegments(mp, cx, base, {{r.title, s.accent}}, s.titleFont, layout.sizePt);
            continue;
        }
        const double titleRoom = trackTitleRoomMm(mp, r, s.textFont, layout.sizePt, colW);
        const QString fittedTitle = ellipsizeText(mp, r.title, s.textFont, layout.sizePt, layout.hscale, titleRoom);
        if (fittedTitle.endsWith(kEllipsis) && !r.title.endsWith(kEllipsis))
            ++shortenedCount;

        if (!r.number.isEmpty())
            drawSegments(mp, cx + numW - 1.2, base, {{r.number, s.accent}}, s.textFont, layout.sizePt, 1.0, TextAlign::Right);
        drawSegments(mp, cx + (r.number.isEmpty() ? 0.0 : numW), base, {{fittedTitle, s.fg}},
                     s.textFont, layout.sizePt, layout.hscale);
        if (!r.duration.isEmpty())
            drawSegments(mp, cx + colW, base, {{r.duration, dimColor}}, s.textFont, layout.sizePt, 1.0, TextAlign::Right);
    }

    if (shortenedCount > 0)
        ctx.warn(QStringLiteral("%1 track title(s) shortened with an ellipsis").arg(shortenedCount));
    if (layout.sizePt < kTrackMinPt + 0.5)
        ctx.warn(QStringLiteral("track list set at %1 pt (small); consider dropping durations").arg(layout.sizePt, 0, 'g', 3));
}

void paintAlbumLabel(MmPainter &mp, const LabelPlacement &pl, QList<PreparedAlbum> &albums)
{
    if (pl.album < 0 || pl.album >= static_cast<int>(albums.size()))
        return;
    PreparedAlbum &ctx = albums[pl.album];
    switch (pl.kind) {
    case LabelKind::Disc:
        paintDiscLabel(mp, pl.kind, ctx);
        break;
    case LabelKind::CaseFront:
        paintFrontLabel(mp, pl.kind, ctx);
        break;
    case LabelKind::CaseBack:
        paintBackLabel(mp, pl.kind, ctx);
        break;
    case LabelKind::DiscSpine:
    case LabelKind::CaseSpine:
        paintSpineLabel(mp, pl.kind, ctx);
        break;
    }
}

void paintPlaceholderLabel(MmPainter &mp, const LabelPlacement &pl)
{
    const LabelSpec spec = pl.spec();
    const LabelRect box = bleedBox(pl.kind);
    mp.painter().fillRect(mp.rect(box), QColor(230, 247, 255));

    const double sizePt = spec.h < 10.0 ? 5.0 : 7.0;
    const QString text = QStringLiteral("%1  #%2  %3×%4 mm")
                             .arg(labelKindName(pl.kind))
                             .arg(pl.album + 1)
                             .arg(spec.w, 0, 'g', 4)
                             .arg(spec.h, 0, 'g', 4);
    const QString stem = QStringLiteral("IBMPlexSansCondensed-Regular");
    const double baseline = spec.h / 2.0 + mp.capMm(stem, sizePt) / 2.0;
    drawSegments(mp, spec.w / 2.0, baseline, {{text, QStringLiteral("#8c8c8c")}},
                 stem, sizePt, 1.0, TextAlign::Center);
}

using LabelDrawCallback = std::function<void(MmPainter &, const LabelPlacement &)>;

void drawPlacedLabel(MmPainter &mp, const LabelPlacement &pl, const LabelDrawCallback &drawContent, bool showGuides)
{
    const LabelSpec spec = pl.spec();
    mp.painter().save();
    if (pl.rotated) {
        // Turned 90° clockwise: label top edge sits along the page's right edge of the cut box.
        mp.painter().translate(mp.pt(pl.x + spec.h, pl.y));
        mp.painter().rotate(90.0);
    } else {
        mp.painter().translate(mp.pt(pl.x, pl.y));
    }

    mp.painter().save();
    mp.painter().setClipPath(mp.toPainterPath(labelPath(spec, 0.0, 0.0, spec.bleed)));
    drawContent(mp, pl);
    mp.painter().restore();

    if (showGuides) {
        const double hairlinePx = mp.ptToPx(kHairlinePt);
        mp.painter().setBrush(Qt::NoBrush);
        mp.painter().setPen(QPen(QColor(153, 255, 255), hairlinePx));
        mp.painter().drawPath(mp.toPainterPath(labelPath(spec, 0.0, 0.0, spec.bleed)));

        mp.painter().setPen(QPen(Qt::black, hairlinePx));
        mp.painter().drawPath(mp.toPainterPath(labelPath(spec, 0.0, 0.0, 0.0)));

        QPen safePen(Qt::magenta, hairlinePx, Qt::DashLine);
        mp.painter().setPen(safePen);
        mp.painter().drawRect(mp.rect(safeRect(spec, 0.0, 0.0)));
    }
    mp.painter().restore();
}

void drawCropMarks(MmPainter &mp, const LabelPlacement &pl, double gutterMm)
{
    const double b = pl.spec().bleed;
    const LabelRect cut = pl.cut();
    const double start = b + kCropOffsetMm;
    const double len = std::max((gutterMm - 2.0 * kCropOffsetMm) / 2.0, 0.5);

    mp.painter().save();
    mp.painter().setPen(QPen(Qt::black, mp.ptToPx(kHairlinePt)));
    for (const double x : {cut.x, cut.x1()}) {
        mp.drawLine(x, cut.y - start, x, cut.y - start - len);
        mp.drawLine(x, cut.y1() + start, x, cut.y1() + start + len);
    }
    for (const double y : {cut.y, cut.y1()}) {
        mp.drawLine(cut.x - start, y, cut.x - start - len, y);
        mp.drawLine(cut.x1() + start, y, cut.x1() + start + len, y);
    }
    mp.painter().restore();
}

// In StraightEdge mode, extends crisp registration marks into the outer page margins for
// unobstructed Stage-1 guillotine cuts (top/bottom edges for full-sheet vertical cuts, and
// left/right edges for outer horizontal cuts) so sheets are easy to align on a 12" cutter.
void drawMarginCutMarks(MmPainter &mp,
                        const QList<LabelPlacement> &placements,
                        const SheetConfig &cfg,
                        int pageIndex)
{
    constexpr double kTol = 1e-3;
    constexpr double kEdgeInsetMm = 1.5;

    QList<LabelPlacement> pageItems;
    for (const LabelPlacement &pl : placements) {
        if (pl.page == pageIndex)
            pageItems.append(pl);
    }
    if (pageItems.isEmpty())
        return;

    auto addUnique = [](QList<double> &vals, double v) {
        for (const double existing : vals) {
            if (std::abs(existing - v) < kTol)
                return;
        }
        vals.append(v);
    };

    QList<double> xCuts;
    QList<double> yCuts;
    for (const LabelPlacement &pl : pageItems) {
        const LabelRect cut = pl.cut();
        addUnique(xCuts, cut.x);
        addUnique(xCuts, cut.x1());
        addUnique(yCuts, cut.y);
        addUnique(yCuts, cut.y1());
    }

    const auto [pageW, pageH] = cfg.pageSizeMm();
    Q_UNUSED(pageH);
    const LabelRect area = cfg.contentArea();
    const LabelRect footer = cfg.footerArea();

    mp.painter().save();
    mp.painter().setPen(QPen(Qt::black, mp.ptToPx(kHairlinePt)));

    // Top & bottom page-margin marks for unobstructed full-sheet vertical cuts.
    const double topY0 = kEdgeInsetMm;
    const double topY1 = area.y - kCropOffsetMm;
    const double botY1 = footer.y + 2.0; // stays 1.5 mm above the 100 mm ruler at footer.y + 3.5
    for (const double x : xCuts) {
        bool unobstructed = true;
        double maxBleedY = area.y;
        for (const LabelPlacement &pl : pageItems) {
            const LabelRect cut = pl.cut();
            const LabelRect b = pl.bleed();
            const bool isOwnCut = std::abs(x - cut.x) < kTol || std::abs(x - cut.x1()) < kTol;
            if (!isOwnCut && x > b.x + kTol && x < b.x1() - kTol) {
                unobstructed = false;
                break;
            }
            if (isOwnCut)
                maxBleedY = std::max(maxBleedY, b.y1());
        }
        if (!unobstructed)
            continue;
        if (topY1 - topY0 >= 0.5)
            mp.drawLine(x, topY0, x, topY1);
        const double botY0 = std::max(maxBleedY + kCropOffsetMm, area.y1() - 2.0);
        if (botY1 - botY0 >= 0.5)
            mp.drawLine(x, botY0, x, botY1);
    }

    // Left & right page-margin marks for unobstructed horizontal cuts reaching each outer edge.
    double pageMaxBleedX = 0.0;
    for (const LabelPlacement &pl : pageItems)
        pageMaxBleedX = std::max(pageMaxBleedX, pl.bleed().x1());

    const double leftX0 = kEdgeInsetMm;
    const double leftX1 = area.x - kCropOffsetMm;
    const double rightX1 = pageW - kEdgeInsetMm;
    for (const double y : yCuts) {
        double minOwnBleedX = pageW;
        double maxOwnBleedX = 0.0;
        for (const LabelPlacement &pl : pageItems) {
            const LabelRect cut = pl.cut();
            if (std::abs(y - cut.y) < kTol || std::abs(y - cut.y1()) < kTol) {
                const LabelRect b = pl.bleed();
                minOwnBleedX = std::min(minOwnBleedX, b.x);
                maxOwnBleedX = std::max(maxOwnBleedX, b.x1());
            }
        }

        bool clearLeft = true;
        bool clearRight = true;
        for (const LabelPlacement &pl : pageItems) {
            const LabelRect cut = pl.cut();
            const LabelRect b = pl.bleed();
            const bool isOwnCut = std::abs(y - cut.y) < kTol || std::abs(y - cut.y1()) < kTol;
            if (!isOwnCut && y > b.y + kTol && y < b.y1() - kTol) {
                if (b.x1() <= minOwnBleedX + kTol)
                    clearLeft = false;
                if (b.x >= maxOwnBleedX - kTol)
                    clearRight = false;
            }
        }
        if (clearLeft && leftX1 - leftX0 >= 0.5 && std::abs(minOwnBleedX - area.x) < kTol)
            mp.drawLine(leftX0, y, leftX1, y);
        const double rightX0 = std::max(maxOwnBleedX + kCropOffsetMm, pageW - cfg.margin + kCropOffsetMm);
        if (clearRight && rightX1 - rightX0 >= 0.5 && std::abs(maxOwnBleedX - pageMaxBleedX) < kTol)
            mp.drawLine(rightX0, y, rightX1, y);
    }

    mp.painter().restore();
}

void drawFooter(MmPainter &mp, const SheetConfig &cfg, int pageIndex, int totalPages)
{
    const LabelRect f = cfg.footerArea();
    const double base = f.y + 3.5;

    mp.painter().save();
    mp.painter().setPen(QPen(Qt::black, mp.ptToPx(kHairlinePt)));
    mp.drawLine(f.x, base, f.x + static_cast<double>(kRulerMm), base);
    for (int i = 0; i <= kRulerMm; ++i) {
        const double tick = (i % 10 == 0) ? 2.5 : (i % 5 == 0) ? 1.5 : 0.8;
        mp.drawLine(f.x + static_cast<double>(i), base, f.x + static_cast<double>(i), base + tick);
    }

    const QString stem = QStringLiteral("IBMPlexSansCondensed-Regular");
    for (int i = 0; i <= kRulerMm; i += 10) {
        drawSegments(mp, f.x + static_cast<double>(i), base + 4.6,
                     {{QString::number(i / 10), QStringLiteral("#000000")}},
                     stem, 5.0, 1.0, TextAlign::Center);
    }
    drawSegments(mp, f.x + static_cast<double>(kRulerMm) + 3.0, base + 1.5,
                 {{QStringLiteral("← must measure exactly %1 mm").arg(kRulerMm), QStringLiteral("#000000")}},
                 stem, 5.0);

    const QString note = QStringLiteral("Print at 100% / Actual size, disable \"Fit to Page\" • %1 • %2 • page %3 of %4")
                             .arg(paperName(cfg.paper))
                             .arg(labelLayoutModeName(cfg.layoutMode))
                             .arg(pageIndex + 1)
                             .arg(totalPages);
    drawSegments(mp, f.x, f.y1() - 1.0, {{note, QStringLiteral("#8c8c8c")}}, stem, 6.0);
    mp.painter().restore();
}

void drawPage(MmPainter &mp,
              const QList<LabelPlacement> &placements,
              const SheetConfig &cfg,
              int pageIndex,
              int totalPages,
              const LabelDrawCallback &drawContent,
              bool showGuides)
{
    for (const LabelPlacement &pl : placements) {
        if (pl.page != pageIndex)
            continue;
        drawPlacedLabel(mp, pl, drawContent, showGuides);
        drawCropMarks(mp, pl, cfg.gutter);
    }
    if (cfg.layoutMode == LabelLayoutMode::StraightEdge)
        drawMarginCutMarks(mp, placements, cfg, pageIndex);
    drawFooter(mp, cfg, pageIndex, totalPages);
}

bool renderToTargets(const QList<LabelPlacement> &placements,
                     const SheetConfig &cfg,
                     const QString &pdfPath,
                     bool showGuides,
                     int previewDpi,
                     const LabelDrawCallback &drawContent,
                     LabelRenderResult &result)
{
    LabelFonts::registerBundledFonts();
    const int nPages = std::max(1, sheetPageCount(placements));
    const auto [wMm, hMm] = cfg.pageSizeMm();
    result.pageCount = nPages;
    result.placements = placements;

    if (!pdfPath.isEmpty()) {
        const QFileInfo fi(pdfPath);
        if (!fi.dir().exists() && !fi.dir().mkpath(QStringLiteral("."))) {
            result.error = QStringLiteral("Could not create output directory: %1").arg(fi.dir().path());
            return false;
        }

        QPdfWriter writer(pdfPath);
        writer.setTitle(QStringLiteral("MD Labels"));
        writer.setCreator(QStringLiteral("music-md-manager"));
        writer.setResolution(kLabelArtDpi);
        const QPageSize pageSize(QSizeF(wMm, hMm), QPageSize::Millimeter, paperName(cfg.paper), QPageSize::ExactMatch);
        writer.setPageLayout(QPageLayout(pageSize, QPageLayout::Portrait, QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Millimeter));

        QPainter painter;
        if (!painter.begin(&writer)) {
            result.error = QStringLiteral("Could not write PDF: %1").arg(pdfPath);
            return false;
        }
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        MmPainter mp(painter, static_cast<double>(writer.resolution()));
        for (int i = 0; i < nPages; ++i) {
            if (i > 0)
                writer.newPage();
            drawPage(mp, placements, cfg, i, nPages, drawContent, showGuides);
        }
        painter.end();
        result.pdfPath = pdfPath;
    }

    if (previewDpi > 0) {
        const int imgW = static_cast<int>(std::lround(wMm / 25.4 * static_cast<double>(previewDpi)));
        const int imgH = static_cast<int>(std::lround(hMm / 25.4 * static_cast<double>(previewDpi)));
        const int dpm = static_cast<int>(std::lround(static_cast<double>(previewDpi) / 0.0254));
        result.previewPages.reserve(nPages);
        for (int i = 0; i < nPages; ++i) {
            QImage pageImg(imgW, imgH, QImage::Format_RGB32);
            pageImg.setDotsPerMeterX(dpm);
            pageImg.setDotsPerMeterY(dpm);
            pageImg.fill(Qt::white);

            QPainter painter(&pageImg);
            painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
            MmPainter mp(painter, static_cast<double>(previewDpi));
            drawPage(mp, placements, cfg, i, nPages, drawContent, showGuides);
            painter.end();
            result.previewPages.append(std::move(pageImg));
        }
    }

    result.ok = true;
    return true;
}

} // namespace

QImage LabelSheetPainter::cropCoverForLabel(const QImage &src,
                                            double widthMm,
                                            double heightMm,
                                            double focusX,
                                            double focusY,
                                            int dpi)
{
    if (src.isNull() || widthMm <= 0.0 || heightMm <= 0.0 || dpi <= 0)
        return {};
    const int tw = std::max(1, static_cast<int>(std::lround(widthMm / 25.4 * static_cast<double>(dpi))));
    const int th = std::max(1, static_cast<int>(std::lround(heightMm / 25.4 * static_cast<double>(dpi))));

    const QImage rgb = src.convertToFormat(QImage::Format_RGB888);
    const double sw = static_cast<double>(rgb.width());
    const double sh = static_cast<double>(rgb.height());
    const double targetAspect = static_cast<double>(tw) / static_cast<double>(th);
    const double srcAspect = sw / sh;

    const double fx = std::clamp(focusX, 0.0, 1.0);
    const double fy = std::clamp(focusY, 0.0, 1.0);
    QRect cropRect;
    if (srcAspect > targetAspect) {
        const double cw = sh * targetAspect;
        const double x0 = (sw - cw) * fx;
        cropRect = QRect(static_cast<int>(std::lround(x0)), 0,
                         std::max(1, static_cast<int>(std::lround(cw))), rgb.height());
    } else {
        const double ch = sw / targetAspect;
        const double y0 = (sh - ch) * fy;
        cropRect = QRect(0, static_cast<int>(std::lround(y0)),
                         rgb.width(), std::max(1, static_cast<int>(std::lround(ch))));
    }
    cropRect = cropRect.intersected(rgb.rect());
    return rgb.copy(cropRect).scaled(tw, th, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

LabelRenderResult LabelSheetPainter::renderSheet(const QList<LabelSheetItem> &items,
                                                 const QString &pdfPath,
                                                 const LabelRenderOptions &options)
{
    LabelRenderResult result;
    if (items.isEmpty()) {
        result.error = QStringLiteral("No albums selected.");
        return result;
    }

    QList<PreparedAlbum> prepared;
    prepared.reserve(items.size());
    const int neededPx = labelArtPxNeeded();
    for (const LabelSheetItem &item : items) {
        PreparedAlbum ctx;
        ctx.album = item.album;
        ctx.cover = !item.coverImage.isNull() ? item.coverImage : loadLabelCoverImage(item.album);
        if (ctx.cover.isNull()) {
            ctx.warn(QStringLiteral("no cover art"));
        } else {
            const int shortSide = std::min(ctx.cover.width(), ctx.cover.height());
            if (shortSide < neededPx) {
                ctx.warn(QStringLiteral("low-res cover art (%1 px; need %2 px for 300 dpi)")
                             .arg(shortSide)
                             .arg(neededPx));
            }
        }
        if (item.style) {
            ctx.style = *item.style;
        } else {
            const LabelPaletteData pal = ctx.cover.isNull() ? LabelPaletteData{} : extractLabelPalette(ctx.cover);
            ctx.style = defaultLabelStyle(pal);
        }
        for (const QString &prob : ctx.style.problems())
            ctx.warn(prob);
        prepared.append(std::move(ctx));
    }

    const auto requests = albumLabelRequests(static_cast<int>(prepared.size()));
    const auto placements = packLabels(requests, options.config);
    if (placements.isEmpty()) {
        result.error = QStringLiteral("Labels do not fit on %1 with these margins.").arg(paperName(options.config.paper));
        return result;
    }

    const LabelDrawCallback drawContent = [&prepared](MmPainter &mp, const LabelPlacement &pl) {
        paintAlbumLabel(mp, pl, prepared);
    };
    if (!renderToTargets(placements, options.config, pdfPath, options.showGuides, options.previewDpi, drawContent, result))
        return result;

    for (int i = 0; i < static_cast<int>(prepared.size()); ++i) {
        if (!prepared[i].warnings.isEmpty()) {
            const QString label = prepared[i].album.artist.isEmpty()
                ? prepared[i].album.title
                : QStringLiteral("%1 — %2").arg(prepared[i].album.artist, prepared[i].album.title);
            result.warnings.append({i, label, prepared[i].warnings});
        }
    }
    return result;
}

LabelRenderResult LabelSheetPainter::renderTestSheet(const QString &pdfPath,
                                                     const SheetConfig &cfg,
                                                     int pages,
                                                     int albumCount,
                                                     int previewDpi)
{
    LabelRenderResult result;
    const int n = albumCount > 0 ? albumCount : sheetCapacity(cfg, std::max(1, pages));
    if (n <= 0) {
        result.error = QStringLiteral("No albums fit on %1.").arg(paperName(cfg.paper));
        return result;
    }
    const auto placements = packLabels(albumLabelRequests(n), cfg);
    if (placements.isEmpty()) {
        result.error = QStringLiteral("Could not pack test sheet.");
        return result;
    }
    const LabelDrawCallback drawContent = [](MmPainter &mp, const LabelPlacement &pl) {
        paintPlaceholderLabel(mp, pl);
    };
    renderToTargets(placements, cfg, pdfPath, /*showGuides=*/true, previewDpi, drawContent, result);
    return result;
}

} // namespace mmm

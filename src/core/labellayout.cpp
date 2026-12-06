// SPDX-License-Identifier: GPL-3.0-or-later
#include "labellayout.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace mmm {

namespace {

constexpr double kEps = 1e-6;

using Score = std::pair<double, double>;
using ScoreFn = Score (*)(double fw, double fh, double w, double h, double x, double y);

std::pair<double, double> footprint(const LabelSpec &spec, bool rotated, double gutter)
{
    const double w = spec.w + 2.0 * spec.bleed + gutter;
    const double h = spec.h + 2.0 * spec.bleed + gutter;
    return rotated ? std::pair{h, w} : std::pair{w, h};
}

Score scoreBestShortSide(double fw, double fh, double w, double h, double, double)
{
    return {std::min(fw - w, fh - h), std::max(fw - w, fh - h)};
}

Score scoreBestArea(double fw, double fh, double w, double h, double, double)
{
    return {fw * fh - w * h, std::min(fw - w, fh - h)};
}

Score scoreBottomLeft(double, double, double, double h, double x, double y)
{
    return {y + h, x};
}

QList<LabelRect> splitFreeRect(const LabelRect &f, const LabelRect &r)
{
    QList<LabelRect> parts;
    if (r.x > f.x + kEps)
        parts.append({f.x, f.y, r.x - f.x, f.h});
    if (r.x1() < f.x1() - kEps)
        parts.append({r.x1(), f.y, f.x1() - r.x1(), f.h});
    if (r.y > f.y + kEps)
        parts.append({f.x, f.y, f.w, r.y - f.y});
    if (r.y1() < f.y1() - kEps)
        parts.append({f.x, r.y1(), f.w, f.y1() - r.y1()});
    return parts;
}

class MaxRectsBin
{
public:
    MaxRectsBin(const LabelRect &area, double gutter)
        : m_free{{area.x, area.y, area.w + gutter, area.h + gutter}}
    {
    }

    std::optional<std::pair<Score, LabelRect>> find(double w, double h, ScoreFn score) const
    {
        std::optional<std::pair<Score, LabelRect>> best;
        for (const LabelRect &f : m_free) {
            if (w <= f.w + kEps && h <= f.h + kEps) {
                const Score s = score(f.w, f.h, w, h, f.x, f.y);
                if (!best || s < best->first)
                    best = {s, LabelRect{f.x, f.y, w, h}};
            }
        }
        return best;
    }

    void place(const LabelRect &r)
    {
        QList<LabelRect> next;
        for (const LabelRect &f : m_free) {
            if (f.intersects(r))
                next.append(splitFreeRect(f, r));
            else
                next.append(f);
        }
        QList<LabelRect> pruned;
        pruned.reserve(next.size());
        for (qsizetype i = 0; i < next.size(); ++i) {
            bool dominated = false;
            for (qsizetype j = 0; j < next.size(); ++j) {
                if (i == j)
                    continue;
                if (next[j].contains(next[i]) && (next[j] != next[i] || j < i)) {
                    dominated = true;
                    break;
                }
            }
            if (!dominated)
                pruned.append(next[i]);
        }
        m_free = std::move(pruned);
    }

private:
    QList<LabelRect> m_free;
};

QList<LabelPlacement> runMaxRects(const QList<LabelRequest> &requests, const SheetConfig &cfg, ScoreFn score)
{
    const LabelRect area = cfg.contentArea();
    QList<MaxRectsBin> bins;
    QList<LabelPlacement> placements;
    placements.reserve(requests.size());

    for (const LabelRequest &req : requests) {
        const LabelSpec spec = labelSpec(req.kind);
        int page = 0;
        LabelRect chosenRect;
        bool chosenRotated = false;

        while (true) {
            const bool fresh = (page == bins.size());
            if (fresh)
                bins.append(MaxRectsBin(area, cfg.gutter));

            std::optional<std::pair<Score, LabelRect>> bestChoice;
            bool bestRot = false;
            for (const bool rot : {false, true}) {
                const auto [fw, fh] = footprint(spec, rot, cfg.gutter);
                auto found = bins[page].find(fw, fh, score);
                if (found && (!bestChoice || found->first < bestChoice->first)) {
                    bestChoice = found;
                    bestRot = rot;
                }
            }
            if (bestChoice) {
                chosenRect = bestChoice->second;
                chosenRotated = bestRot;
                break;
            }
            if (fresh)
                return {}; // does not fit on the page with these margins
            ++page;
        }

        bins[page].place(chosenRect);
        placements.append(LabelPlacement{
            .page = page,
            .kind = req.kind,
            .album = req.album,
            .x = chosenRect.x + spec.bleed,
            .y = chosenRect.y + spec.bleed,
            .rotated = chosenRotated,
        });
    }

    return placements;
}

std::pair<int, double> packingCost(const QList<LabelPlacement> &placements)
{
    const int pages = sheetPageCount(placements);
    const int last = pages - 1;
    double used = 0.0;
    for (const LabelPlacement &p : placements) {
        if (p.page == last) {
            const LabelRect b = p.bleed();
            used += b.w * b.h;
        }
    }
    return {pages, used};
}

struct AlbumSlot
{
    int album = 0;
    bool hasFront = false;
    bool hasBack = false;
    bool hasDisc = false;
    bool hasCaseSpine = false;
    bool hasDiscSpine = false;

    bool &flagFor(LabelKind kind)
    {
        switch (kind) {
        case LabelKind::CaseFront:
            return hasFront;
        case LabelKind::CaseBack:
            return hasBack;
        case LabelKind::Disc:
            return hasDisc;
        case LabelKind::CaseSpine:
            return hasCaseSpine;
        case LabelKind::DiscSpine:
            return hasDiscSpine;
        }
        return hasDisc;
    }
};

// 4-up self-contained zoned grid optimized for a 12-inch straight-edge paper cutter:
//   - Left-top:    2×R grid of upright CaseFront (col 1) and CaseBack (col 2)
//   - Left-bottom: 2×R grid of upright CaseSpine (col 1) and DiscSpine (col 2),
//                  with left cut edges collinear with CaseFront and CaseBack
//   - Right:       1×R column of upright Disc labels
// Every full-sheet vertical cut for Cases and Discs clears all other bleed boxes on the page.
QList<LabelPlacement> packStraightEdge(const QList<LabelRequest> &requests, const SheetConfig &cfg)
{
    const LabelRect area = cfg.contentArea();
    if (area.w <= 0.0 || area.h <= 0.0)
        return {};

    QList<AlbumSlot> slots;
    for (const LabelRequest &req : requests) {
        qsizetype target = -1;
        for (qsizetype i = slots.size() - 1; i >= 0; --i) {
            if (slots[i].album == req.album && !slots[i].flagFor(req.kind)) {
                target = i;
                break;
            }
        }
        if (target < 0) {
            slots.append(AlbumSlot{.album = req.album});
            target = slots.size() - 1;
        }
        slots[target].flagFor(req.kind) = true;
    }

    bool anyFront = false;
    bool anyBack = false;
    bool anyDisc = false;
    bool anyCaseSpine = false;
    bool anyDiscSpine = false;
    for (const AlbumSlot &s : slots) {
        anyFront = anyFront || s.hasFront;
        anyBack = anyBack || s.hasBack;
        anyDisc = anyDisc || s.hasDisc;
        anyCaseSpine = anyCaseSpine || s.hasCaseSpine;
        anyDiscSpine = anyDiscSpine || s.hasDiscSpine;
    }

    const bool anyCol1 = anyFront || anyCaseSpine;
    const bool anyCol2 = anyBack || anyDiscSpine;
    const bool anyCases = anyFront || anyBack;
    const bool anySpines = anyCaseSpine || anyDiscSpine;
    const bool anyLeft = anyCol1 || anyCol2;

    const LabelSpec frontSpec = labelSpec(LabelKind::CaseFront);
    const LabelSpec backSpec = labelSpec(LabelKind::CaseBack);
    const LabelSpec discSpec = labelSpec(LabelKind::Disc);
    const LabelSpec caseSpineSpec = labelSpec(LabelKind::CaseSpine);
    const LabelSpec discSpineSpec = labelSpec(LabelKind::DiscSpine);

    const double g = cfg.gutter;
    const double col1W = std::max(anyFront ? (frontSpec.w + 2.0 * frontSpec.bleed) : 0.0,
                                  anyCaseSpine ? (caseSpineSpec.w + 2.0 * caseSpineSpec.bleed) : 0.0);
    const double col2W = std::max(anyBack ? (backSpec.w + 2.0 * backSpec.bleed) : 0.0,
                                  anyDiscSpine ? (discSpineSpec.w + 2.0 * discSpineSpec.bleed) : 0.0);
    const double discW = anyDisc ? (discSpec.w + 2.0 * discSpec.bleed) : 0.0;
    const double caseH = std::max(anyFront ? (frontSpec.h + 2.0 * frontSpec.bleed) : 0.0,
                                  anyBack ? (backSpec.h + 2.0 * backSpec.bleed) : 0.0);
    const double spineH = std::max(anyCaseSpine ? (caseSpineSpec.h + 2.0 * caseSpineSpec.bleed) : 0.0,
                                   anyDiscSpine ? (discSpineSpec.h + 2.0 * discSpineSpec.bleed) : 0.0);
    const double discH = anyDisc ? (discSpec.h + 2.0 * discSpec.bleed) : 0.0;

    const double leftW = (anyCol1 && anyCol2) ? (col1W + g + col2W) : (anyCol1 ? col1W : col2W);
    const double totalW = (anyLeft && anyDisc) ? (leftW + g + discW) : (anyLeft ? leftW : discW);
    if (totalW > area.w + kEps)
        return {};

    int perPage = 0;
    for (int r = 1;; ++r) {
        const double dr = static_cast<double>(r);
        const double casesTotalH = anyCases ? (dr * caseH + (dr - 1.0) * g) : 0.0;
        const double spinesTotalH = anySpines ? (dr * spineH + (dr - 1.0) * g) : 0.0;
        const double leftTotalH = casesTotalH + spinesTotalH + ((anyCases && anySpines) ? g : 0.0);
        const double rightTotalH = anyDisc ? (dr * discH + (dr - 1.0) * g) : 0.0;
        if (std::max(leftTotalH, rightTotalH) > area.h + kEps)
            break;
        perPage = r;
    }
    if (perPage <= 0)
        return {};

    const double col1X = area.x;
    const double col2X = anyCol1 ? (area.x + col1W + g) : area.x;
    const double discX = anyLeft ? (area.x + leftW + g) : area.x;

    QList<LabelPlacement> placements;
    placements.reserve(requests.size());

    const int totalSlots = static_cast<int>(slots.size());
    for (int start = 0, page = 0; start < totalSlots; start += perPage, ++page) {
        const int count = std::min(perPage, totalSlots - start);
        const double spineY0 = area.y + (anyCases ? (static_cast<double>(count) * (caseH + g)) : 0.0);

        for (int row = 0; row < count; ++row) {
            const AlbumSlot &s = slots[start + row];
            const double dRow = static_cast<double>(row);
            const double caseY = area.y + dRow * (caseH + g);
            const double spineY = spineY0 + dRow * (spineH + g);
            const double discY = area.y + dRow * (discH + g);

            if (s.hasFront) {
                placements.append(LabelPlacement{
                    .page = page,
                    .kind = LabelKind::CaseFront,
                    .album = s.album,
                    .x = col1X + frontSpec.bleed,
                    .y = caseY + frontSpec.bleed,
                    .rotated = false,
                });
            }
            if (s.hasBack) {
                placements.append(LabelPlacement{
                    .page = page,
                    .kind = LabelKind::CaseBack,
                    .album = s.album,
                    .x = col2X + backSpec.bleed,
                    .y = caseY + backSpec.bleed,
                    .rotated = false,
                });
            }
            if (s.hasDisc) {
                placements.append(LabelPlacement{
                    .page = page,
                    .kind = LabelKind::Disc,
                    .album = s.album,
                    .x = discX + discSpec.bleed,
                    .y = discY + discSpec.bleed,
                    .rotated = false,
                });
            }
            if (s.hasCaseSpine) {
                placements.append(LabelPlacement{
                    .page = page,
                    .kind = LabelKind::CaseSpine,
                    .album = s.album,
                    .x = col1X + caseSpineSpec.bleed,
                    .y = spineY + caseSpineSpec.bleed,
                    .rotated = false,
                });
            }
            if (s.hasDiscSpine) {
                placements.append(LabelPlacement{
                    .page = page,
                    .kind = LabelKind::DiscSpine,
                    .album = s.album,
                    .x = col2X + discSpineSpec.bleed,
                    .y = spineY + discSpineSpec.bleed,
                    .rotated = false,
                });
            }
        }
    }

    return placements;
}

} // namespace

QString labelLayoutModeName(LabelLayoutMode mode)
{
    switch (mode) {
    case LabelLayoutMode::StraightEdge:
        return QStringLiteral("straight-edge");
    case LabelLayoutMode::Compact:
        return QStringLiteral("compact");
    }
    return QStringLiteral("straight-edge");
}

std::optional<LabelLayoutMode> labelLayoutModeFromName(QStringView name)
{
    const QString lower = name.toString().trimmed().toLower();
    if (lower == QLatin1StringView("straight-edge")
        || lower == QLatin1StringView("straight_edge")
        || lower == QLatin1StringView("straight")) {
        return LabelLayoutMode::StraightEdge;
    }
    if (lower == QLatin1StringView("compact"))
        return LabelLayoutMode::Compact;
    return std::nullopt;
}

QList<LabelRequest> albumLabelRequests(int nAlbums, const QList<LabelKind> &kinds)
{
    QList<LabelRequest> out;
    if (nAlbums <= 0)
        return out;
    out.reserve(static_cast<qsizetype>(nAlbums) * kinds.size());
    for (int a = 0; a < nAlbums; ++a) {
        for (const LabelKind k : kinds)
            out.append({k, a});
    }
    return out;
}

QList<LabelPlacement> packLabels(const QList<LabelRequest> &requests, const SheetConfig &cfg)
{
    if (requests.isEmpty())
        return {};

    if (cfg.layoutMode == LabelLayoutMode::StraightEdge)
        return packStraightEdge(requests, cfg);

    using SortKeyFn = double (*)(const LabelRequest &);
    constexpr SortKeyFn kSortKeys[] = {
        [](const LabelRequest &r) {
            const LabelSpec s = labelSpec(r.kind);
            return -s.w * s.h; // largest area first
        },
        [](const LabelRequest &r) {
            const LabelSpec s = labelSpec(r.kind);
            return -std::max(s.w, s.h); // longest side first
        },
        [](const LabelRequest &r) {
            const LabelSpec s = labelSpec(r.kind);
            return -std::min(s.w, s.h); // widest short side first
        },
    };
    constexpr ScoreFn kScores[] = {scoreBestShortSide, scoreBestArea, scoreBottomLeft};

    QList<LabelPlacement> best;
    std::pair<int, double> bestCost{};
    bool hasBest = false;

    for (const SortKeyFn sortKey : kSortKeys) {
        QList<LabelRequest> sorted = requests;
        std::stable_sort(sorted.begin(), sorted.end(), [sortKey](const LabelRequest &a, const LabelRequest &b) {
            return sortKey(a) < sortKey(b);
        });
        for (const ScoreFn score : kScores) {
            QList<LabelPlacement> candidate = runMaxRects(sorted, cfg, score);
            if (candidate.size() != sorted.size())
                continue;
            const auto cost = packingCost(candidate);
            if (!hasBest || cost < bestCost) {
                best = std::move(candidate);
                bestCost = cost;
                hasBest = true;
            }
        }
    }

    return best;
}

int sheetPageCount(const QList<LabelPlacement> &placements)
{
    int maxPage = -1;
    for (const LabelPlacement &p : placements)
        maxPage = std::max(maxPage, p.page);
    return maxPage + 1;
}

int sheetCapacity(const SheetConfig &cfg, int pages, const QList<LabelKind> &kinds)
{
    if (pages <= 0 || kinds.isEmpty())
        return 0;
    int n = 0;
    while (true) {
        const auto packed = packLabels(albumLabelRequests(n + 1, kinds), cfg);
        if (packed.isEmpty() || sheetPageCount(packed) > pages)
            break;
        ++n;
    }
    return n;
}

} // namespace mmm

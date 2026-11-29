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

} // namespace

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

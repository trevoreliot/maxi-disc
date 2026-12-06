// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelgeometry.h"
#include "labellayout.h"
#include "labelstyle.h"

#include <QTest>

#include <cmath>

using namespace mmm;

class LabelLayoutTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void geometrySpecs()
    {
        QCOMPARE(labelArtPxNeeded(), 851);

        const auto [lw, lh] = paperSizeMm(Paper::Letter);
        QVERIFY(std::abs(lw - 215.9) < 1e-6);
        QVERIFY(std::abs(lh - 279.4) < 1e-6);
        const auto [aw, ah] = paperSizeMm(Paper::A4);
        QVERIFY(std::abs(aw - 210.0) < 1e-6);
        QVERIFY(std::abs(ah - 297.0) < 1e-6);

        QCOMPARE(paperFromName(QStringLiteral("LETTER")), Paper::Letter);
        QCOMPARE(paperFromName(QStringLiteral("a4")), Paper::A4);
        QVERIFY(!paperFromName(QStringLiteral("legal")).has_value());
        QCOMPARE(paperFromSizeMm(215.8, 279.5), Paper::Letter);
        QCOMPARE(paperFromSizeMm(210.2, 296.8), Paper::A4);

        const LabelSpec disc = labelSpec(LabelKind::Disc);
        QCOMPARE(disc.w, 37.0);
        QCOMPARE(disc.h, 54.0);
        QCOMPARE(disc.shape, LabelShape::Disc);

        const auto cutOps = discPath(0.0, 0.0, 0.0);
        const auto bleedOps = discPath(0.0, 0.0, 1.0);
        QCOMPARE(cutOps.size(), 9);
        QCOMPARE(bleedOps.size(), 9);
        // Bleed top-left chamfer starts at x0 + c with x0 = -1 and c = 2.12 + (2 - sqrt(2)).
        const double expectedX = -1.0 + kDiscChamferMm + (2.0 - std::sqrt(2.0));
        QVERIFY(std::abs(bleedOps.first().x1 - expectedX) < 1e-6);
        QVERIFY(std::abs(bleedOps.first().y1 - (-1.0)) < 1e-6);
        QCOMPARE(labelLayoutModeName(LabelLayoutMode::StraightEdge), QStringLiteral("straight-edge"));
        QCOMPARE(labelLayoutModeName(LabelLayoutMode::Compact), QStringLiteral("compact"));
        QCOMPARE(labelLayoutModeFromName(QStringLiteral("STRAIGHT-EDGE")), LabelLayoutMode::StraightEdge);
        QCOMPARE(labelLayoutModeFromName(QStringLiteral("straight_edge")), LabelLayoutMode::StraightEdge);
        QCOMPARE(labelLayoutModeFromName(QStringLiteral("compact")), LabelLayoutMode::Compact);
        QVERIFY(!labelLayoutModeFromName(QStringLiteral("unknown")).has_value());
    }

    void packingCapacitiesAndBounds()
    {
        auto verifyBoundsAndGutters = [](const QList<LabelPlacement> &placements, const SheetConfig &cfg) {
            const LabelRect content = cfg.contentArea();
            for (qsizetype i = 0; i < placements.size(); ++i) {
                const LabelRect bi = placements[i].bleed();
                QVERIFY2(bi.x >= content.x - 1e-5 && bi.y >= content.y - 1e-5
                             && bi.x1() <= content.x1() + 1e-5 && bi.y1() <= content.y1() + 1e-5,
                         "Bleed box must stay inside printer-safe content area");

                for (qsizetype j = i + 1; j < placements.size(); ++j) {
                    if (placements[i].page != placements[j].page)
                        continue;
                    const LabelRect bj = placements[j].bleed();
                    const double dx = std::max(bi.x - bj.x1(), bj.x - bi.x1());
                    const double dy = std::max(bi.y - bj.y1(), bj.y - bi.y1());
                    QVERIFY2(std::max(dx, dy) >= cfg.gutter - 1e-5,
                             "Labels on same page must keep full gutter between bleed boxes");
                }
            }
        };

        // Compact (MaxRects): 8 on Letter, 9 on A4 across 2 pages.
        SheetConfig letterCompact;
        letterCompact.paper = Paper::Letter;
        letterCompact.layoutMode = LabelLayoutMode::Compact;
        QCOMPARE(sheetCapacity(letterCompact, 2), 8);

        SheetConfig a4Compact;
        a4Compact.paper = Paper::A4;
        a4Compact.layoutMode = LabelLayoutMode::Compact;
        QCOMPARE(sheetCapacity(a4Compact, 2), 9);

        for (const auto &[paper, albums] : QList<std::pair<Paper, int>>{{Paper::Letter, 8}, {Paper::A4, 9}}) {
            SheetConfig cfg;
            cfg.paper = paper;
            cfg.layoutMode = LabelLayoutMode::Compact;
            const auto reqs = albumLabelRequests(albums);
            const auto placements = packLabels(reqs, cfg);
            QCOMPARE(placements.size(), reqs.size());
            QCOMPARE(sheetPageCount(placements), 2);
            verifyBoundsAndGutters(placements, cfg);
        }

        // StraightEdge (default): 4 self-contained albums/page (8 across 2 pages) on both Letter and A4.
        for (const Paper paper : {Paper::Letter, Paper::A4}) {
            SheetConfig cfg;
            cfg.paper = paper;
            QCOMPARE(cfg.layoutMode, LabelLayoutMode::StraightEdge);
            QCOMPARE(sheetCapacity(cfg, 1), 4);
            QCOMPARE(sheetCapacity(cfg, 2), 8);

            // 1..4 albums fit on 1 page, 5..8 fit on 2 pages, 9 spills to 3 pages.
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(1), cfg)), 1);
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(3), cfg)), 1);
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(4), cfg)), 1);
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(5), cfg)), 2);
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(8), cfg)), 2);
            QCOMPARE(sheetPageCount(packLabels(albumLabelRequests(9), cfg)), 3);

            const auto reqs = albumLabelRequests(8);
            const auto placements = packLabels(reqs, cfg);
            QCOMPARE(placements.size(), reqs.size());
            QCOMPARE(sheetPageCount(placements), 2);
            verifyBoundsAndGutters(placements, cfg);

            // Invariants: zero rotations, every album's 5 labels stay on the same page,
            // spine left cut edges align collinearly with CaseFront/CaseBack left edges,
            // and all 6 Case/Disc vertical cut lines clear every other bleed box on the page.
            for (const LabelPlacement &p : placements) {
                QVERIFY(!p.rotated);
                QCOMPARE(p.page, p.album / 4);
            }

            const LabelRect content = cfg.contentArea();
            const double col1CutX = content.x + 1.0;
            const double col2CutX = content.x + 76.0;
            for (int page = 0; page < 2; ++page) {
                QList<LabelPlacement> pageItems;
                for (const LabelPlacement &p : placements) {
                    if (p.page == page)
                        pageItems.append(p);
                }
                for (const LabelPlacement &p : pageItems) {
                    if (p.kind == LabelKind::CaseFront || p.kind == LabelKind::CaseSpine)
                        QVERIFY(std::abs(p.cut().x - col1CutX) < 1e-6);
                    if (p.kind == LabelKind::CaseBack || p.kind == LabelKind::DiscSpine)
                        QVERIFY(std::abs(p.cut().x - col2CutX) < 1e-6);

                    // Every Case and Disc vertical cut line must be a clean full-sheet guillotine cut.
                    if (p.kind == LabelKind::CaseFront || p.kind == LabelKind::CaseBack || p.kind == LabelKind::Disc) {
                        for (const double x : {p.cut().x, p.cut().x1()}) {
                            for (const LabelPlacement &other : pageItems) {
                                const LabelRect oc = other.cut();
                                const LabelRect ob = other.bleed();
                                const bool ownCut = std::abs(x - oc.x) < 1e-5 || std::abs(x - oc.x1()) < 1e-5;
                                QVERIFY2(ownCut || x <= ob.x + 1e-5 || x >= ob.x1() - 1e-5,
                                         "Full-sheet vertical cut must not cross another label's bleed box");
                            }
                        }
                    }
                }
            }
        }

        // Empty requests -> empty result; impossible margins -> empty result (both modes).
        for (const LabelLayoutMode mode : {LabelLayoutMode::StraightEdge, LabelLayoutMode::Compact}) {
            SheetConfig cfg;
            cfg.layoutMode = mode;
            QVERIFY(packLabels({}, cfg).isEmpty());
            cfg.margin = 100.0;
            QVERIFY(packLabels(albumLabelRequests(1), cfg).isEmpty());
        }
    }

    void styleContrastAndSerialization()
    {
        QVERIFY(isValidHexColor(QStringLiteral("#1a2b3c")));
        QVERIFY(!isValidHexColor(QStringLiteral("#12345")));
        QVERIFY(!isValidHexColor(QStringLiteral("123456")));
        QVERIFY(!isValidHexColor(QStringLiteral("#gggggg")));

        QVERIFY(std::abs(contrastRatio(QStringLiteral("#ffffff"), QStringLiteral("#000000")) - 21.0) < 0.05);
        QVERIFY(std::abs(contrastRatio(QStringLiteral("#808080"), QStringLiteral("#808080")) - 1.0) < 1e-6);

        // Default style guarantees WCAG contrast even on tricky mid-tone backgrounds.
        for (const QString &edge : {QStringLiteral("#0f0f12"), QStringLiteral("#f5f2eb"), QStringLiteral("#777777")}) {
            LabelPaletteData pal;
            pal.edgeHex = edge;
            pal.colors = {
                {QStringLiteral("#cc3322"), 0.5},
                {QStringLiteral("#2255aa"), 0.3},
                {QStringLiteral("#eedd44"), 0.2},
            };
            const LabelStyle s = defaultLabelStyle(pal);
            QVERIFY2(s.problems().isEmpty(), qPrintable(s.problems().join(QStringLiteral("; "))));
            QVERIFY(contrastRatio(s.fg, s.bg) >= kMinContrastText - 1e-6);
            QVERIFY(contrastRatio(s.accent, s.bg) >= kMinContrastAccent - 1e-6);
        }

        // JSON round-trip.
        LabelStyle orig;
        orig.bg = QStringLiteral("#151315");
        orig.fg = QStringLiteral("#e8e4dc");
        orig.accent = QStringLiteral("#c9a45c");
        orig.spineFont = QStringLiteral("CrimsonText-SemiBold");
        orig.titleFont = QStringLiteral("CrimsonText-Bold");
        orig.textFont = QStringLiteral("IBMPlexSansCondensed-Regular");
        orig.uppercase = false;
        orig.separator = QStringLiteral("—");
        orig.front = FrontLayout::Fill;
        orig.frontFocus = 0.25;
        orig.discFocus = 0.75;
        orig.numbering = TrackNumbering::Plain;
        orig.durations = false;
        orig.columns = 2;

        QString err;
        const auto parsed = LabelStyle::fromJson(orig.toJson(), &err);
        QVERIFY2(parsed.has_value(), qPrintable(err));
        QCOMPARE(parsed->bg, orig.bg);
        QCOMPARE(parsed->fg, orig.fg);
        QCOMPARE(parsed->accent, orig.accent);
        QCOMPARE(parsed->spineFont, orig.spineFont);
        QCOMPARE(parsed->uppercase, orig.uppercase);
        QCOMPARE(parsed->front, orig.front);
        QCOMPARE(parsed->frontFocus, orig.frontFocus);
        QCOMPARE(parsed->discFocus, orig.discFocus);
        QCOMPARE(parsed->numbering, orig.numbering);
        QCOMPARE(parsed->durations, orig.durations);
        QCOMPARE(parsed->columns, orig.columns);

        // Unknown JSON key rejected.
        QJsonObject bad = orig.toJson();
        bad.insert(QStringLiteral("bogus_key"), 123);
        QVERIFY(!LabelStyle::fromJson(bad, &err).has_value());
        QVERIFY(err.contains(QStringLiteral("bogus_key")));

        // Problems detected for bad font and low contrast.
        LabelStyle broken;
        broken.spineFont = QStringLiteral("NotARealFont");
        QVERIFY(!broken.problems().isEmpty());

        LabelStyle lowContrast;
        lowContrast.bg = QStringLiteral("#444444");
        lowContrast.fg = QStringLiteral("#555555");
        lowContrast.accent = QStringLiteral("#484848");
        QCOMPARE(lowContrast.problems().size(), 2);

        QCOMPARE(formatLabelDuration(0.0), QString());
        QCOMPARE(formatLabelDuration(65.0), QStringLiteral("1:05"));
        QCOMPARE(formatLabelDuration(3661.0), QStringLiteral("1:01:01"));
    }
};

QTEST_GUILESS_MAIN(LabelLayoutTest)
#include "tst_labellayout.moc"

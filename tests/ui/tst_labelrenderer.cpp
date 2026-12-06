// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelfonts.h"
#include "labelpalette.h"
#include "labelsheetpainter.h"

#include <QColor>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <optional>
#include <utility>

using namespace mmm;

namespace {

// Parses the first /MediaBox [x0 y0 x1 y1] from raw PDF bytes and returns (widthMm, heightMm).
std::optional<std::pair<double, double>> parsePdfMediaBoxMm(const QString &pdfPath)
{
    QFile f(pdfPath);
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QByteArray bytes = f.readAll();
    if (!bytes.startsWith("%PDF-"))
        return std::nullopt;
    const QString text = QString::fromLatin1(bytes);
    const QRegularExpression re(QStringLiteral(
        "/MediaBox\\s*\\[\\s*([0-9.+-]+)\\s+([0-9.+-]+)\\s+([0-9.+-]+)\\s+([0-9.+-]+)\\s*\\]"));
    const QRegularExpressionMatch m = re.match(text);
    if (!m.hasMatch())
        return std::nullopt;
    const double x0 = m.captured(1).toDouble();
    const double y0 = m.captured(2).toDouble();
    const double x1 = m.captured(3).toDouble();
    const double y1 = m.captured(4).toDouble();
    return std::pair{ptToMm(x1 - x0), ptToMm(y1 - y0)};
}

bool imageHasNonWhitePixels(const QImage &img)
{
    if (img.isNull())
        return false;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < rgb.height(); y += 4) {
        for (int x = 0; x < rgb.width(); x += 4) {
            if (rgb.pixel(x, y) != qRgb(255, 255, 255))
                return true;
        }
    }
    return false;
}

QImage makeTestCover(int size, const QColor &leftColor, const QColor &rightColor, const QColor &borderColor)
{
    QImage img(size, size, QImage::Format_RGB888);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (x < 6 || y < 6 || x >= size - 6 || y >= size - 6)
                img.setPixelColor(x, y, borderColor);
            else
                img.setPixelColor(x, y, x < size / 2 ? leftColor : rightColor);
        }
    }
    return img;
}

} // namespace

class LabelRendererTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void registersAllBundledOflFonts()
    {
        const int count = LabelFonts::registerBundledFonts();
        const QStringList expected = bundledLabelFontStems();
        QCOMPARE(count, expected.size());
        QCOMPARE(LabelFonts::registeredStems(), expected);
    }

    void extractsPaletteAndCropsCover()
    {
        const QImage cover = makeTestCover(200, QColor(200, 30, 30), QColor(30, 60, 200), QColor(20, 20, 25));
        const LabelPaletteData pal = extractLabelPalette(cover, 6);
        QVERIFY(pal.isValid());
        QVERIFY(!pal.colors.isEmpty());
        // Edge colour should be close to dark border (20, 20, 25).
        const auto edgeRgb = parseHexRgb(pal.edgeHex);
        QVERIFY(edgeRgb.has_value());
        QVERIFY((*edgeRgb)[0] < 40 && (*edgeRgb)[1] < 40 && (*edgeRgb)[2] < 45);

        // Disc bleed box is 39 x 56 mm -> 461 x 661 px at 300 dpi.
        const QImage leftCrop = LabelSheetPainter::cropCoverForLabel(cover, 39.0, 56.0, 0.0, 0.5, 300);
        const QImage rightCrop = LabelSheetPainter::cropCoverForLabel(cover, 39.0, 56.0, 1.0, 0.5, 300);
        QCOMPARE(leftCrop.width(), 461);
        QCOMPARE(leftCrop.height(), 661);
        // Focus 0.0 keeps left (red), focus 1.0 keeps right (blue).
        QVERIFY(leftCrop.pixelColor(230, 330).red() > 150);
        QVERIFY(rightCrop.pixelColor(230, 330).blue() > 150);
    }

    void rendersTestSheetWithExactMediaBox()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        for (const auto &[paper, expectedW, expectedH] :
             QList<std::tuple<Paper, double, double>>{{Paper::Letter, 215.9, 279.4}, {Paper::A4, 210.0, 297.0}}) {
            for (const LabelLayoutMode mode : {LabelLayoutMode::StraightEdge, LabelLayoutMode::Compact}) {
                SheetConfig cfg;
                cfg.paper = paper;
                cfg.layoutMode = mode;
                const QString pdfPath = tmp.filePath(
                    QStringLiteral("%1-%2-test.pdf").arg(paperName(paper), labelLayoutModeName(mode)));
                const auto res = LabelSheetPainter::renderTestSheet(pdfPath, cfg, /*pages=*/2, /*albumCount=*/0, /*previewDpi=*/150);
                QVERIFY2(res.ok, qPrintable(res.error));
                QCOMPARE(res.pageCount, 2);
                QCOMPARE(res.previewPages.size(), 2);
                QVERIFY(imageHasNonWhitePixels(res.previewPages[0]));
                QVERIFY(imageHasNonWhitePixels(res.previewPages[1]));

                // StraightEdge extends Stage-1 vertical cut marks into the top outer margin (y = 1.5..5.5 mm).
                if (mode == LabelLayoutMode::StraightEdge) {
                    const QImage rgb = res.previewPages[0].convertToFormat(QImage::Format_RGB32);
                    const int pxY = static_cast<int>(std::lround(3.0 / 25.4 * 150.0)); // y = 3.0 mm (inside top margin)
                    bool sawTopMarginMark = false;
                    for (int x = 0; x < rgb.width(); ++x) {
                        if (rgb.pixel(x, pxY) != qRgb(255, 255, 255)) {
                            sawTopMarginMark = true;
                            break;
                        }
                    }
                    QVERIFY2(sawTopMarginMark, "StraightEdge must draw extended Stage-1 crop marks in the top margin");
                }

                // QPdfWriter rounds /MediaBox to integer PDF points (1 pt = 0.353 mm, so <= 0.18 mm).
                const auto box = parsePdfMediaBoxMm(pdfPath);
                QVERIFY2(box.has_value(), "Generated PDF must contain a readable /MediaBox");
                QVERIFY2(std::abs(box->first - expectedW) < 0.2,
                         qPrintable(QStringLiteral("width %1 != %2").arg(box->first).arg(expectedW)));
                QVERIFY2(std::abs(box->second - expectedH) < 0.2,
                         qPrintable(QStringLiteral("height %1 != %2").arg(box->second).arg(expectedH)));
            }
        }
    }

    void rendersAlbumBatchAndCollectsWarnings()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        // Album 1: high-res cover, normal tracks, fit-left auto style.
        LabelSheetItem item1;
        item1.album.artist = QStringLiteral("Radiohead");
        item1.album.title = QStringLiteral("Kid A");
        item1.album.year = QStringLiteral("2000");
        for (int i = 1; i <= 10; ++i)
            item1.album.tracks.append({1, i, QStringLiteral("Track %1").arg(i), 210.0});
        item1.coverImage = makeTestCover(900, QColor(180, 40, 30), QColor(30, 30, 35), QColor(15, 15, 18));

        // Album 2: low-res cover, multi-disc, very long spine text, Fill front layout.
        LabelSheetItem item2;
        item2.album.artist = QStringLiteral("An Exceptionally Long Progressive Rock Band Name");
        item2.album.title = QStringLiteral("Symphonic Concept Album With An Extraordinarily Verbose Subtitle");
        item2.album.year = QStringLiteral("1974");
        for (int d = 1; d <= 2; ++d) {
            for (int t = 1; t <= 8; ++t)
                item2.album.tracks.append({d, t, QStringLiteral("Movement %1.%2").arg(d).arg(t), 305.0});
        }
        item2.coverImage = makeTestCover(400, QColor(40, 120, 180), QColor(200, 180, 60), QColor(30, 50, 70));
        LabelStyle style2;
        style2.front = FrontLayout::Fill;
        style2.frontFocus = 0.2;
        style2.discFocus = 0.8;
        item2.style = style2;

        // Album 3: no cover art, fit-right style.
        LabelSheetItem item3;
        item3.album.artist = QStringLiteral("Boards of Canada");
        item3.album.title = QStringLiteral("Geogaddi");
        item3.album.year = QStringLiteral("2002");
        item3.album.tracks.append({1, 1, QStringLiteral("Ready Lets Go"), 59.0});
        LabelStyle style3;
        style3.front = FrontLayout::FitRight;
        item3.style = style3;

        LabelRenderOptions opts;
        opts.config.paper = Paper::Letter;
        opts.showGuides = true;
        opts.previewDpi = 150;

        const QString pdfPath = tmp.filePath(QStringLiteral("batch.pdf"));
        const auto res = LabelSheetPainter::renderSheet({item1, item2, item3}, pdfPath, opts);
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.pageCount, 1);
        QCOMPARE(res.previewPages.size(), 1);
        QVERIFY(imageHasNonWhitePixels(res.previewPages[0]));

        const auto box = parsePdfMediaBoxMm(pdfPath);
        QVERIFY(box.has_value());
        QVERIFY(std::abs(box->first - 215.9) < 0.05);
        QVERIFY(std::abs(box->second - 279.4) < 0.05);

        // Expect warnings on album 2 (low-res + spine) and album 3 (no cover art), none on album 1.
        bool sawLowRes = false;
        bool sawNoArt = false;
        bool sawSpine = false;
        for (const auto &w : res.warnings) {
            QVERIFY(w.albumIndex != 0);
            for (const QString &msg : w.warnings) {
                if (msg.contains(QStringLiteral("low-res")))
                    sawLowRes = true;
                if (msg.contains(QStringLiteral("no cover art")))
                    sawNoArt = true;
                if (msg.contains(QStringLiteral("spine text")))
                    sawSpine = true;
            }
        }
        QVERIFY(sawLowRes);
        QVERIFY(sawNoArt);
        QVERIFY(sawSpine);
    }
};

QTEST_MAIN(LabelRendererTest)
#include "tst_labelrenderer.moc"

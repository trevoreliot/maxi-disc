// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelfolderscanner.h"
#include "labelgeometry.h"
#include "labellayout.h"
#include "labelprinter.h"
#include "labelsheetpainter.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextStream>

namespace {

int printUsageError(QTextStream &err, const QString &msg)
{
    err << "mmm-labels: " << msg << "\n";
    return 2;
}

bool savePreviews(const QList<QImage> &pages, const QString &dirPath, QTextStream &out, QTextStream &err)
{
    if (dirPath.isEmpty())
        return true;
    const QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        err << "Could not create preview directory: " << dirPath << "\n";
        return false;
    }
    for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
        const QString file = dir.filePath(QStringLiteral("labels-proof-%1.png").arg(i + 1));
        if (!pages.at(i).save(file, "PNG")) {
            err << "Could not save preview: " << file << "\n";
            return false;
        }
        out << "Saved preview: " << file << "\n";
    }
    return true;
}

int handlePrint(const QString &pdfPath,
                const mmm::LabelPrintOptions &opts,
                bool doPrint,
                bool dryRun,
                QTextStream &out,
                QTextStream &err)
{
    if (!doPrint && !dryRun)
        return 0;
    const QString cmd = mmm::LabelPrinter::formatShellCommand(pdfPath, opts);
    if (dryRun) {
        out << "Dry run: " << cmd << "\n";
        return 0;
    }
    out << "Printing: " << cmd << "\n";
    const mmm::LabelPrintResult res = mmm::LabelPrinter::printPdf(pdfPath, opts);
    if (!res.ok) {
        err << "Print failed: " << res.error << "\n";
        return 1;
    }
    if (!res.output.isEmpty())
        out << res.output << "\n";
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("mmm-labels"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Generate print-ready MiniDisc label PDFs and print at true 100% scale via CUPS lp.\n"
        "Commands:\n"
        "  testsheet   Render placeholder labels with guides and 100 mm calibration ruler\n"
        "  render      Render label sheet from one or more album folders\n"
        "  printers    List available CUPS printers and system default"));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("testsheet | render | printers"));
    parser.addPositionalArgument(QStringLiteral("folders"), QStringLiteral("Album folder(s) for 'render'"),
                                 QStringLiteral("[folders...]"));

    const QCommandLineOption paperOpt(QStringLiteral("paper"), QStringLiteral("Paper size: letter or a4 (default: letter)"),
                                      QStringLiteral("size"), QStringLiteral("letter"));
    const QCommandLineOption layoutOpt(QStringLiteral("layout"),
                                       QStringLiteral("Sheet layout: straight-edge or compact (default: straight-edge)"),
                                       QStringLiteral("mode"), QStringLiteral("straight-edge"));
    const QCommandLineOption pagesOpt(QStringLiteral("pages"), QStringLiteral("Number of pages for testsheet (default: 2)"),
                                      QStringLiteral("n"), QStringLiteral("2"));
    const QCommandLineOption albumsOpt(QStringLiteral("albums"), QStringLiteral("Exact number of albums for testsheet"),
                                       QStringLiteral("n"), QStringLiteral("0"));
    const QCommandLineOption guidesOpt(QStringLiteral("guides"), QStringLiteral("Draw cut, bleed, and safe guides"));
    const QCommandLineOption outOpt({QStringLiteral("o"), QStringLiteral("out")},
                                    QStringLiteral("Output PDF path (default: testsheet.pdf or labels.pdf)"),
                                    QStringLiteral("file"));
    const QCommandLineOption previewOpt(QStringLiteral("preview-dir"), QStringLiteral("Also save 150 dpi PNG proofs to DIR"),
                                        QStringLiteral("dir"));
    const QCommandLineOption printOpt(QStringLiteral("print"), QStringLiteral("Send the generated PDF to CUPS via lp"));
    const QCommandLineOption printerOpt(QStringLiteral("printer"), QStringLiteral("CUPS printer name (default: system default)"),
                                        QStringLiteral("name"));
    const QCommandLineOption grayOpt(QStringLiteral("gray"), QStringLiteral("Print in grayscale (plain-paper proof)"));
    const QCommandLineOption copiesOpt(QStringLiteral("copies"), QStringLiteral("Number of copies (default: 1)"),
                                       QStringLiteral("n"), QStringLiteral("1"));
    const QCommandLineOption dryRunOpt(QStringLiteral("dry-run"), QStringLiteral("Show the lp command without printing"));

    parser.addOptions({paperOpt, layoutOpt, pagesOpt, albumsOpt, guidesOpt, outOpt, previewOpt,
                       printOpt, printerOpt, grayOpt, copiesOpt, dryRunOpt});
    parser.process(app);

    QTextStream out(stdout);
    QTextStream err(stderr);

    const QStringList pos = parser.positionalArguments();
    if (pos.isEmpty())
        return printUsageError(err, QStringLiteral("missing command (use: testsheet, render, or printers)"));

    const QString cmd = pos.first();
    if (cmd == QLatin1StringView("printers")) {
        const auto disc = mmm::LabelPrinter::discoverPrinters();
        if (!disc.error.isEmpty()) {
            err << disc.error << "\n";
            return 1;
        }
        if (disc.printers.isEmpty()) {
            out << "No CUPS printers found.\n";
            return 0;
        }
        for (const QString &p : disc.printers) {
            out << p << (p == disc.defaultPrinter ? QStringLiteral("  (default)") : QString()) << "\n";
        }
        return 0;
    }

    const auto paper = mmm::paperFromName(parser.value(paperOpt));
    if (!paper)
        return printUsageError(err, QStringLiteral("invalid --paper value (expected letter or a4)"));

    const auto layoutMode = mmm::labelLayoutModeFromName(parser.value(layoutOpt));
    if (!layoutMode)
        return printUsageError(err, QStringLiteral("invalid --layout value (expected straight-edge or compact)"));

    bool copiesOk = false;
    const int copies = parser.value(copiesOpt).toInt(&copiesOk);
    if (!copiesOk || copies < 1)
        return printUsageError(err, QStringLiteral("--copies must be >= 1"));

    mmm::LabelPrintOptions printOpts;
    printOpts.paper = *paper;
    printOpts.printer = parser.value(printerOpt);
    printOpts.copies = copies;
    printOpts.grayscale = parser.isSet(grayOpt);

    const QString previewDir = parser.value(previewOpt);
    const int previewDpi = previewDir.isEmpty() ? 0 : 150;

    if (cmd == QLatin1StringView("testsheet")) {
        bool pagesOk = false;
        bool albumsOk = false;
        const int pages = parser.value(pagesOpt).toInt(&pagesOk);
        const int albums = parser.value(albumsOpt).toInt(&albumsOk);
        if (!pagesOk || pages < 1)
            return printUsageError(err, QStringLiteral("--pages must be >= 1"));
        if (!albumsOk || albums < 0)
            return printUsageError(err, QStringLiteral("--albums must be >= 0"));

        const QString pdfPath = parser.isSet(outOpt) ? parser.value(outOpt) : QStringLiteral("testsheet.pdf");
        mmm::SheetConfig cfg;
        cfg.paper = *paper;
        cfg.layoutMode = *layoutMode;
        const auto res = mmm::LabelSheetPainter::renderTestSheet(pdfPath, cfg, pages, albums, previewDpi);
        if (!res.ok) {
            err << "Render failed: " << res.error << "\n";
            return 1;
        }
        out << "Wrote " << QFileInfo(res.pdfPath).absoluteFilePath()
            << " (" << res.pageCount << " page(s), " << mmm::paperName(*paper)
            << ", " << mmm::labelLayoutModeName(*layoutMode) << ")\n";
        if (!savePreviews(res.previewPages, previewDir, out, err))
            return 1;
        return handlePrint(res.pdfPath, printOpts, parser.isSet(printOpt), parser.isSet(dryRunOpt), out, err);
    }

    if (cmd == QLatin1StringView("render")) {
        const QStringList folders = pos.mid(1);
        if (folders.isEmpty())
            return printUsageError(err, QStringLiteral("'render' requires one or more album folders"));

        QList<mmm::LabelSheetItem> items;
        items.reserve(folders.size());
        for (const QString &folder : folders) {
            if (!QFileInfo(folder).isDir())
                return printUsageError(err, QStringLiteral("not a directory: %1").arg(folder));
            mmm::LabelSheetItem item;
            item.album = mmm::LabelFolderScanner::readAlbumFolder(folder);
            items.append(std::move(item));
        }

        const QString pdfPath = parser.isSet(outOpt) ? parser.value(outOpt) : QStringLiteral("labels.pdf");
        mmm::LabelRenderOptions opts;
        opts.config.paper = *paper;
        opts.config.layoutMode = *layoutMode;
        opts.showGuides = parser.isSet(guidesOpt);
        opts.previewDpi = previewDpi;

        const auto res = mmm::LabelSheetPainter::renderSheet(items, pdfPath, opts);
        if (!res.ok) {
            err << "Render failed: " << res.error << "\n";
            return 1;
        }
        out << "Wrote " << QFileInfo(res.pdfPath).absoluteFilePath()
            << " (" << items.size() << " album(s), " << res.pageCount << " page(s), " << mmm::paperName(*paper)
            << ", " << mmm::labelLayoutModeName(*layoutMode) << ")\n";
        for (const auto &w : res.warnings) {
            for (const QString &msg : w.warnings)
                out << "  warning [" << w.albumLabel << "]: " << msg << "\n";
        }
        if (!savePreviews(res.previewPages, previewDir, out, err))
            return 1;
        return handlePrint(res.pdfPath, printOpts, parser.isSet(printOpt), parser.isSet(dryRunOpt), out, err);
    }

    return printUsageError(err, QStringLiteral("unknown command: %1").arg(cmd));
}

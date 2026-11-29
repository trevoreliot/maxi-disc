// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelgeometry.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace mmm {

struct LabelPrintOptions
{
    Paper paper = Paper::Letter;
    QString printer;      // empty = CUPS system default
    int copies = 1;
    bool grayscale = false; // plain-paper proof: print-color-mode=monochrome + ColorModel=Gray
};

struct LabelPrinterPrograms
{
    QString lp = QStringLiteral("lp");
    QString lpstat = QStringLiteral("lpstat");
    QHash<QString, QString> extraEnv;
    int timeoutMs = 30'000;
};

struct LabelPrinterDiscovery
{
    QStringList printers;
    QString defaultPrinter;
    QString error;
};

struct LabelPrintResult
{
    bool ok = false;
    QString output;
    QString error;
    QStringList args;
};

// Runs CUPS `lp` directly to print MiniDisc label PDFs at true 100% physical scale.
// CUPS defaults to `print-scaling=auto`, which shrinks full-page PDFs by ~3% even when a
// PDF viewer or print dialog says "Actual size". Passing `-o print-scaling=none` and
// `-o fit-to-page=false` directly to `lp` keeps the 100 mm calibration ruler exact.
// Synchronous methods should only be called from worker threads or CLI tools.
class LabelPrinter
{
public:
    static QStringList buildLpArgs(const QString &pdfPath, const LabelPrintOptions &options);
    static QString formatShellCommand(const QString &pdfPath,
                                      const LabelPrintOptions &options,
                                      const QString &lpProgram = QStringLiteral("lp"));

    static QString parseDefaultPrinter(const QString &lpstatDOutput);
    static QStringList parseAvailablePrinters(const QString &lpstatAOutput);

    static LabelPrinterDiscovery discoverPrinters(const LabelPrinterPrograms &programs = {});
    static LabelPrintResult printPdf(const QString &pdfPath,
                                     const LabelPrintOptions &options,
                                     const LabelPrinterPrograms &programs = {});
};

} // namespace mmm

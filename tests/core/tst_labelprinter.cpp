// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelprinter.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace mmm;

namespace {

QString writeExecutableScript(const QDir &dir, const QString &name, const QByteArray &content)
{
    const QString path = dir.filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return {};
    f.write(content);
    f.close();
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                     | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                     | QFileDevice::ReadOther | QFileDevice::ExeOther);
    return path;
}

} // namespace

class LabelPrinterTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void buildsExactLpArgs()
    {
        LabelPrintOptions opts;
        opts.paper = Paper::Letter;
        opts.printer = QStringLiteral("Canon_G600");
        opts.copies = 2;
        opts.grayscale = true;

        const QStringList args = LabelPrinter::buildLpArgs(QStringLiteral("/tmp/my labels.pdf"), opts);
        const QStringList expected = {
            QStringLiteral("-d"), QStringLiteral("Canon_G600"),
            QStringLiteral("-o"), QStringLiteral("media=Letter"),
            QStringLiteral("-o"), QStringLiteral("print-scaling=none"),
            QStringLiteral("-o"), QStringLiteral("fit-to-page=false"),
            QStringLiteral("-o"), QStringLiteral("print-color-mode=monochrome"),
            QStringLiteral("-o"), QStringLiteral("ColorModel=Gray"),
            QStringLiteral("-n"), QStringLiteral("2"),
            QStringLiteral("--"), QStringLiteral("/tmp/my labels.pdf"),
        };
        QCOMPARE(args, expected);

        const QString cmd = LabelPrinter::formatShellCommand(QStringLiteral("/tmp/my labels.pdf"), opts);
        QVERIFY(cmd.startsWith(QStringLiteral("lp -d Canon_G600 -o media=Letter -o print-scaling=none -o fit-to-page=false")));
        QVERIFY(cmd.endsWith(QStringLiteral("-- '/tmp/my labels.pdf'")));

        // Default printer, A4, color, 1 copy -> no -d, no gray options, no -n.
        LabelPrintOptions a4Opts;
        a4Opts.paper = Paper::A4;
        const QStringList a4Args = LabelPrinter::buildLpArgs(QStringLiteral("labels.pdf"), a4Opts);
        QVERIFY(!a4Args.contains(QStringLiteral("-d")));
        QVERIFY(!a4Args.contains(QStringLiteral("-n")));
        QVERIFY(a4Args.contains(QStringLiteral("media=A4")));
        QVERIFY(!a4Args.contains(QStringLiteral("ColorModel=Gray")));
    }

    void parsesLpstatOutput()
    {
        const QString lpstatD = QStringLiteral("system default destination: Canon_G600\n");
        QCOMPARE(LabelPrinter::parseDefaultPrinter(lpstatD), QStringLiteral("Canon_G600"));
        QCOMPARE(LabelPrinter::parseDefaultPrinter(QStringLiteral("no system default destination\n")), QString());

        const QString lpstatA = QStringLiteral(
            "Canon_G600 accepting requests since Thu 28 Nov 2026\n"
            "Brother_HL accepting requests since Thu 28 Nov 2026\n");
        QCOMPARE(LabelPrinter::parseAvailablePrinters(lpstatA),
                 QStringList({QStringLiteral("Canon_G600"), QStringLiteral("Brother_HL")}));
    }

    void runsFakeLpAndLpstatScripts()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());

        const QString argLog = dir.filePath(QStringLiteral("lp-args.txt"));
        const QString fakePdf = dir.filePath(QStringLiteral("sheet.pdf"));
        {
            QFile pdf(fakePdf);
            QVERIFY(pdf.open(QIODevice::WriteOnly));
            pdf.write("%PDF-1.4\n");
        }

        const QByteArray lpstatScript =
            "#!/bin/sh\n"
            "if [ \"$1\" = \"-a\" ]; then\n"
            "  echo 'Canon_G600 accepting requests since always'\n"
            "  echo 'Office_Laser accepting requests since always'\n"
            "elif [ \"$1\" = \"-d\" ]; then\n"
            "  echo 'system default destination: Canon_G600'\n"
            "fi\n";
        const QByteArray lpScript =
            "#!/bin/sh\n"
            "printf '%s\\n' \"$@\" > \"$MMM_LP_LOG\"\n"
            "echo 'request id is Canon_G600-42 (1 file(s))'\n";

        LabelPrinterPrograms progs;
        progs.lpstat = writeExecutableScript(dir, QStringLiteral("fake-lpstat"), lpstatScript);
        progs.lp = writeExecutableScript(dir, QStringLiteral("fake-lp"), lpScript);
        progs.extraEnv.insert(QStringLiteral("MMM_LP_LOG"), argLog);
        QVERIFY(!progs.lpstat.isEmpty());
        QVERIFY(!progs.lp.isEmpty());

        const auto disc = LabelPrinter::discoverPrinters(progs);
        QVERIFY2(disc.error.isEmpty(), qPrintable(disc.error));
        QCOMPARE(disc.defaultPrinter, QStringLiteral("Canon_G600"));
        QCOMPARE(disc.printers, QStringList({QStringLiteral("Canon_G600"), QStringLiteral("Office_Laser")}));

        LabelPrintOptions opts;
        opts.paper = Paper::Letter;
        opts.printer = QStringLiteral("Canon_G600");
        opts.grayscale = true;
        const auto res = LabelPrinter::printPdf(fakePdf, opts, progs);
        QVERIFY2(res.ok, qPrintable(res.error));
        QVERIFY(res.output.contains(QStringLiteral("Canon_G600-42")));

        QFile logFile(argLog);
        QVERIFY(logFile.open(QIODevice::ReadOnly));
        const QString logged = QString::fromUtf8(logFile.readAll());
        QVERIFY(logged.contains(QStringLiteral("print-scaling=none")));
        QVERIFY(logged.contains(QStringLiteral("fit-to-page=false")));
        QVERIFY(logged.contains(QStringLiteral("media=Letter")));
        QVERIFY(logged.contains(QStringLiteral("ColorModel=Gray")));
        QVERIFY(logged.contains(fakePdf));

        // Missing file rejected without invoking lp.
        const auto missing = LabelPrinter::printPdf(dir.filePath(QStringLiteral("nope.pdf")), opts, progs);
        QVERIFY(!missing.ok);
        QVERIFY(!missing.error.isEmpty());

        // Non-zero lp exit surfaces stderr.
        progs.lp = writeExecutableScript(dir, QStringLiteral("fail-lp"),
                                         "#!/bin/sh\necho 'lp: Printer offline' >&2\nexit 1\n");
        const auto failed = LabelPrinter::printPdf(fakePdf, opts, progs);
        QVERIFY(!failed.ok);
        QVERIFY(failed.error.contains(QStringLiteral("Printer offline")));
    }
};

QTEST_GUILESS_MAIN(LabelPrinterTest)
#include "tst_labelprinter.moc"

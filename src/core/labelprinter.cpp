// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelprinter.h"

#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>

#include <algorithm>

namespace mmm {

namespace {

QProcessEnvironment makeEnv(const QHash<QString, QString> &extraEnv)
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (auto it = extraEnv.constBegin(); it != extraEnv.constEnd(); ++it)
        env.insert(it.key(), it.value());
    return env;
}

QString shellQuote(const QString &arg)
{
    if (arg.isEmpty())
        return QStringLiteral("''");
    bool safe = true;
    for (const QChar ch : arg) {
        const ushort u = ch.unicode();
        const bool ok = (u >= u'a' && u <= u'z') || (u >= u'A' && u <= u'Z') || (u >= u'0' && u <= u'9')
            || u == u'-' || u == u'_' || u == u'.' || u == u'/' || u == u'=' || u == u':' || u == u'+'
            || u == u',';
        if (!ok) {
            safe = false;
            break;
        }
    }
    if (safe)
        return arg;
    QString quoted = arg;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

struct ProcessOutcome
{
    bool started = false;
    bool timedOut = false;
    bool crashed = false;
    int exitCode = -1;
    QString stdoutText;
    QString stderrText;
    QString startError;
};

ProcessOutcome runCommand(const QString &program,
                          const QStringList &args,
                          const LabelPrinterPrograms &programs)
{
    ProcessOutcome out;
    QProcess proc;
    proc.setProcessEnvironment(makeEnv(programs.extraEnv));
    proc.start(program, args);
    if (!proc.waitForStarted(std::min(programs.timeoutMs, 5'000))) {
        out.startError = proc.errorString();
        return out;
    }
    out.started = true;
    if (!proc.waitForFinished(programs.timeoutMs)) {
        out.timedOut = true;
        proc.kill();
        proc.waitForFinished(1'000);
    }
    out.crashed = (proc.exitStatus() == QProcess::CrashExit);
    out.exitCode = proc.exitCode();
    out.stdoutText = QString::fromUtf8(proc.readAllStandardOutput());
    out.stderrText = QString::fromUtf8(proc.readAllStandardError());
    return out;
}

} // namespace

QStringList LabelPrinter::buildLpArgs(const QString &pdfPath, const LabelPrintOptions &options)
{
    QStringList args;
    const QString printer = options.printer.trimmed();
    if (!printer.isEmpty())
        args << QStringLiteral("-d") << printer;

    args << QStringLiteral("-o") << QStringLiteral("media=%1").arg(cupsMediaName(options.paper))
         << QStringLiteral("-o") << QStringLiteral("print-scaling=none")
         << QStringLiteral("-o") << QStringLiteral("fit-to-page=false");

    if (options.grayscale) {
        // print-color-mode is standard IPP; ColorModel is the common PPD option (e.g. Canon G600).
        // CUPS printers ignore options they don't recognise.
        args << QStringLiteral("-o") << QStringLiteral("print-color-mode=monochrome")
             << QStringLiteral("-o") << QStringLiteral("ColorModel=Gray");
    }

    if (options.copies > 1)
        args << QStringLiteral("-n") << QString::number(options.copies);

    args << QStringLiteral("--") << pdfPath;
    return args;
}

QString LabelPrinter::formatShellCommand(const QString &pdfPath,
                                         const LabelPrintOptions &options,
                                         const QString &lpProgram)
{
    QStringList parts;
    parts.append(shellQuote(lpProgram));
    const QStringList args = buildLpArgs(pdfPath, options);
    for (const QString &a : args)
        parts.append(shellQuote(a));
    return parts.join(QLatin1Char(' '));
}

QString LabelPrinter::parseDefaultPrinter(const QString &lpstatDOutput)
{
    const QStringList lines = lpstatDOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QString name = line.mid(colon + 1).trimmed();
        if (!name.isEmpty())
            return name;
    }
    return {};
}

QStringList LabelPrinter::parseAvailablePrinters(const QString &lpstatAOutput)
{
    QStringList printers;
    const QStringList lines = lpstatAOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        qsizetype end = 0;
        while (end < line.size() && !line.at(end).isSpace())
            ++end;
        const QString name = line.left(end);
        if (!name.isEmpty() && !printers.contains(name))
            printers.append(name);
    }
    return printers;
}

LabelPrinterDiscovery LabelPrinter::discoverPrinters(const LabelPrinterPrograms &programs)
{
    LabelPrinterDiscovery out;
    const ProcessOutcome listRes = runCommand(programs.lpstat, {QStringLiteral("-a")}, programs);
    if (!listRes.started) {
        out.error = QStringLiteral("Could not run %1: %2").arg(programs.lpstat, listRes.startError);
        return out;
    }
    if (listRes.exitCode == 0 && !listRes.crashed && !listRes.timedOut)
        out.printers = parseAvailablePrinters(listRes.stdoutText);

    const ProcessOutcome defRes = runCommand(programs.lpstat, {QStringLiteral("-d")}, programs);
    if (defRes.started && defRes.exitCode == 0 && !defRes.crashed && !defRes.timedOut) {
        out.defaultPrinter = parseDefaultPrinter(defRes.stdoutText);
        if (!out.defaultPrinter.isEmpty() && !out.printers.contains(out.defaultPrinter))
            out.printers.prepend(out.defaultPrinter);
    }

    if (out.printers.isEmpty() && listRes.exitCode != 0) {
        const QString msg = listRes.stderrText.trimmed();
        out.error = !msg.isEmpty() ? msg : QStringLiteral("No CUPS printers found.");
    }
    return out;
}

LabelPrintResult LabelPrinter::printPdf(const QString &pdfPath,
                                        const LabelPrintOptions &options,
                                        const LabelPrinterPrograms &programs)
{
    LabelPrintResult result;
    result.args = buildLpArgs(pdfPath, options);

    if (options.copies < 1) {
        result.error = QStringLiteral("Copies must be at least 1.");
        return result;
    }
    const QFileInfo fi(pdfPath);
    if (!fi.exists() || !fi.isFile()) {
        result.error = QStringLiteral("PDF file does not exist: %1").arg(pdfPath);
        return result;
    }

    const ProcessOutcome proc = runCommand(programs.lp, result.args, programs);
    if (!proc.started) {
        result.error = QStringLiteral("Could not run %1: %2").arg(programs.lp, proc.startError);
        return result;
    }
    if (proc.timedOut) {
        result.error = QStringLiteral("%1 timed out.").arg(programs.lp);
        return result;
    }
    if (proc.crashed) {
        result.error = QStringLiteral("%1 crashed.").arg(programs.lp);
        return result;
    }

    result.output = proc.stdoutText.trimmed();
    if (proc.exitCode != 0) {
        const QString err = proc.stderrText.trimmed();
        result.error = !err.isEmpty() ? err
                                      : QStringLiteral("%1 failed with exit code %2.").arg(programs.lp).arg(proc.exitCode);
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace mmm

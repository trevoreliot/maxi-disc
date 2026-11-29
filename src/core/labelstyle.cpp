// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelstyle.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace mmm {

namespace {

int hexDigit(QChar ch)
{
    const ushort c = ch.unicode();
    if (c >= u'0' && c <= u'9')
        return static_cast<int>(c - u'0');
    if (c >= u'a' && c <= u'f')
        return static_cast<int>(c - u'a' + 10);
    if (c >= u'A' && c <= u'F')
        return static_cast<int>(c - u'A' + 10);
    return -1;
}

double linearizeChannel(int v)
{
    const double s = static_cast<double>(v) / 255.0;
    return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}

// HSL vividness: saturation * (1 - |lightness - 0.5|).
double vividness(QStringView hex)
{
    const auto rgbOpt = parseHexRgb(hex);
    if (!rgbOpt)
        return 0.0;
    const double r = static_cast<double>((*rgbOpt)[0]) / 255.0;
    const double g = static_cast<double>((*rgbOpt)[1]) / 255.0;
    const double b = static_cast<double>((*rgbOpt)[2]) / 255.0;
    const double maxC = std::max({r, g, b});
    const double minC = std::min({r, g, b});
    const double l = (maxC + minC) / 2.0;
    double s = 0.0;
    if (maxC != minC) {
        const double d = maxC - minC;
        s = l > 0.5 ? d / (2.0 - maxC - minC) : d / (maxC + minC);
    }
    return s * (1.0 - std::abs(l - 0.5));
}

} // namespace

QString frontLayoutName(FrontLayout layout)
{
    switch (layout) {
    case FrontLayout::FitLeft:
        return QStringLiteral("fit-left");
    case FrontLayout::FitRight:
        return QStringLiteral("fit-right");
    case FrontLayout::Fill:
        return QStringLiteral("fill");
    }
    return QStringLiteral("fit-left");
}

std::optional<FrontLayout> frontLayoutFromName(QStringView name)
{
    const QString s = name.toString().trimmed();
    if (s == QLatin1StringView("fit-left"))
        return FrontLayout::FitLeft;
    if (s == QLatin1StringView("fit-right"))
        return FrontLayout::FitRight;
    if (s == QLatin1StringView("fill"))
        return FrontLayout::Fill;
    return std::nullopt;
}

QString trackNumberingName(TrackNumbering numbering)
{
    switch (numbering) {
    case TrackNumbering::ZeroPadded:
        return QStringLiteral("01");
    case TrackNumbering::Plain:
        return QStringLiteral("1");
    case TrackNumbering::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("01");
}

std::optional<TrackNumbering> trackNumberingFromName(QStringView name)
{
    const QString s = name.toString().trimmed();
    if (s == QLatin1StringView("01"))
        return TrackNumbering::ZeroPadded;
    if (s == QLatin1StringView("1"))
        return TrackNumbering::Plain;
    if (s == QLatin1StringView("none"))
        return TrackNumbering::None;
    return std::nullopt;
}

QStringList bundledLabelFontStems()
{
    return {
        QStringLiteral("BarlowCondensed-Bold"),
        QStringLiteral("BarlowCondensed-ExtraBold"),
        QStringLiteral("BarlowCondensed-Medium"),
        QStringLiteral("BarlowCondensed-Regular"),
        QStringLiteral("BarlowCondensed-SemiBold"),
        QStringLiteral("BebasNeue-Regular"),
        QStringLiteral("CrimsonText-Bold"),
        QStringLiteral("CrimsonText-Italic"),
        QStringLiteral("CrimsonText-Regular"),
        QStringLiteral("CrimsonText-SemiBold"),
        QStringLiteral("IBMPlexSansCondensed-Bold"),
        QStringLiteral("IBMPlexSansCondensed-Italic"),
        QStringLiteral("IBMPlexSansCondensed-Medium"),
        QStringLiteral("IBMPlexSansCondensed-Regular"),
        QStringLiteral("IBMPlexSansCondensed-SemiBold"),
        QStringLiteral("SpaceMono-Bold"),
        QStringLiteral("SpaceMono-Regular"),
    };
}

bool isValidHexColor(QStringView hex)
{
    if (hex.size() != 7 || hex.at(0) != QLatin1Char('#'))
        return false;
    for (qsizetype i = 1; i < 7; ++i) {
        if (hexDigit(hex.at(i)) < 0)
            return false;
    }
    return true;
}

std::optional<std::array<int, 3>> parseHexRgb(QStringView hex)
{
    if (!isValidHexColor(hex))
        return std::nullopt;
    const int r = hexDigit(hex.at(1)) * 16 + hexDigit(hex.at(2));
    const int g = hexDigit(hex.at(3)) * 16 + hexDigit(hex.at(4));
    const int b = hexDigit(hex.at(5)) * 16 + hexDigit(hex.at(6));
    return std::array<int, 3>{r, g, b};
}

QString toHexColor(int r, int g, int b)
{
    const auto clamp = [](int v) { return std::clamp(v, 0, 255); };
    return QStringLiteral("#%1%2%3")
        .arg(clamp(r), 2, 16, QLatin1Char('0'))
        .arg(clamp(g), 2, 16, QLatin1Char('0'))
        .arg(clamp(b), 2, 16, QLatin1Char('0'));
}

double relativeLuminance(QStringView hex)
{
    const auto rgbOpt = parseHexRgb(hex);
    if (!rgbOpt)
        return 0.0;
    const double r = linearizeChannel((*rgbOpt)[0]);
    const double g = linearizeChannel((*rgbOpt)[1]);
    const double b = linearizeChannel((*rgbOpt)[2]);
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double contrastRatio(QStringView a, QStringView b)
{
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    const double hi = std::max(la, lb);
    const double lo = std::min(la, lb);
    return (hi + 0.05) / (lo + 0.05);
}

QString mixColor(QStringView a, QStringView b, double t)
{
    const auto rgbA = parseHexRgb(a);
    const auto rgbB = parseHexRgb(b);
    if (!rgbA || !rgbB)
        return a.toString();
    const auto lerp = [t](int x, int y) {
        return static_cast<int>(std::lround(static_cast<double>(x) + static_cast<double>(y - x) * t));
    };
    return toHexColor(lerp((*rgbA)[0], (*rgbB)[0]), lerp((*rgbA)[1], (*rgbB)[1]), lerp((*rgbA)[2], (*rgbB)[2]));
}

LabelStyle defaultLabelStyle(const LabelPaletteData &palette)
{
    LabelStyle style;
    if (!palette.isValid() || !isValidHexColor(palette.edgeHex))
        return style;

    QString bg = palette.edgeHex;
    const QString lightFg = QStringLiteral("#f4f4f4");
    const QString darkFg = QStringLiteral("#141414");
    QString fg = contrastRatio(lightFg, bg) >= contrastRatio(darkFg, bg) ? lightFg : darkFg;
    const bool light = (fg == lightFg);
    if (contrastRatio(fg, bg) < kMinContrastText)
        fg = light ? QStringLiteral("#ffffff") : QStringLiteral("#000000");

    const QString targetBg = light ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
    for (int step = 0; step < 30 && contrastRatio(fg, bg) < kMinContrastText; ++step)
        bg = mixColor(bg, targetBg, 0.1);

    QString bestAccent;
    double bestVivid = -1.0;
    for (const LabelPaletteColor &c : palette.colors) {
        if (!isValidHexColor(c.hex))
            continue;
        if (contrastRatio(c.hex, bg) >= kMinContrastAccent) {
            const double v = vividness(c.hex);
            if (v > bestVivid) {
                bestVivid = v;
                bestAccent = c.hex;
            }
        }
    }
    if (bestAccent.isEmpty()) {
        const QString fallback = mixColor(fg, bg, 0.3);
        bestAccent = contrastRatio(fallback, bg) >= kMinContrastAccent ? fallback : fg;
    }

    style.bg = bg;
    style.fg = fg;
    style.accent = bestAccent;
    return style;
}

QJsonObject LabelStyle::toJson() const
{
    return QJsonObject{
        {QStringLiteral("bg"), bg},
        {QStringLiteral("fg"), fg},
        {QStringLiteral("accent"), accent},
        {QStringLiteral("spine_font"), spineFont},
        {QStringLiteral("title_font"), titleFont},
        {QStringLiteral("text_font"), textFont},
        {QStringLiteral("uppercase"), uppercase},
        {QStringLiteral("separator"), separator},
        {QStringLiteral("front"), frontLayoutName(front)},
        {QStringLiteral("front_focus"), frontFocus},
        {QStringLiteral("disc_focus"), discFocus},
        {QStringLiteral("numbering"), trackNumberingName(numbering)},
        {QStringLiteral("durations"), durations},
        {QStringLiteral("columns"), columns},
    };
}

std::optional<LabelStyle> LabelStyle::fromJson(const QJsonObject &obj, QString *error)
{
    static const QSet<QString> kKnown = {
        QStringLiteral("bg"),          QStringLiteral("fg"),         QStringLiteral("accent"),
        QStringLiteral("spine_font"),  QStringLiteral("title_font"), QStringLiteral("text_font"),
        QStringLiteral("uppercase"),   QStringLiteral("separator"),  QStringLiteral("front"),
        QStringLiteral("front_focus"), QStringLiteral("disc_focus"), QStringLiteral("numbering"),
        QStringLiteral("durations"),   QStringLiteral("columns"),
    };
    QStringList unknown;
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (!kKnown.contains(it.key()))
            unknown.append(it.key());
    }
    if (!unknown.isEmpty()) {
        unknown.sort();
        if (error)
            *error = QStringLiteral("unknown style keys: %1").arg(unknown.join(QStringLiteral(", ")));
        return std::nullopt;
    }

    LabelStyle s;
    auto readStr = [&](const QString &k, QString &dst) {
        if (obj.contains(k) && obj.value(k).isString())
            dst = obj.value(k).toString();
    };
    readStr(QStringLiteral("bg"), s.bg);
    readStr(QStringLiteral("fg"), s.fg);
    readStr(QStringLiteral("accent"), s.accent);
    readStr(QStringLiteral("spine_font"), s.spineFont);
    readStr(QStringLiteral("title_font"), s.titleFont);
    readStr(QStringLiteral("text_font"), s.textFont);
    readStr(QStringLiteral("separator"), s.separator);
    if (obj.contains(QStringLiteral("uppercase")) && obj.value(QStringLiteral("uppercase")).isBool())
        s.uppercase = obj.value(QStringLiteral("uppercase")).toBool();
    if (obj.contains(QStringLiteral("durations")) && obj.value(QStringLiteral("durations")).isBool())
        s.durations = obj.value(QStringLiteral("durations")).toBool();
    if (obj.contains(QStringLiteral("front_focus")) && obj.value(QStringLiteral("front_focus")).isDouble())
        s.frontFocus = obj.value(QStringLiteral("front_focus")).toDouble();
    if (obj.contains(QStringLiteral("disc_focus")) && obj.value(QStringLiteral("disc_focus")).isDouble())
        s.discFocus = obj.value(QStringLiteral("disc_focus")).toDouble();
    if (obj.contains(QStringLiteral("columns")) && obj.value(QStringLiteral("columns")).isDouble())
        s.columns = obj.value(QStringLiteral("columns")).toInt();
    if (obj.contains(QStringLiteral("front")) && obj.value(QStringLiteral("front")).isString()) {
        const auto parsed = frontLayoutFromName(obj.value(QStringLiteral("front")).toString());
        if (!parsed) {
            if (error)
                *error = QStringLiteral("invalid front layout: %1").arg(obj.value(QStringLiteral("front")).toString());
            return std::nullopt;
        }
        s.front = *parsed;
    }
    if (obj.contains(QStringLiteral("numbering")) && obj.value(QStringLiteral("numbering")).isString()) {
        const auto parsed = trackNumberingFromName(obj.value(QStringLiteral("numbering")).toString());
        if (!parsed) {
            if (error)
                *error = QStringLiteral("invalid numbering: %1").arg(obj.value(QStringLiteral("numbering")).toString());
            return std::nullopt;
        }
        s.numbering = *parsed;
    }
    return s;
}

QStringList LabelStyle::problems(const QStringList &availableFonts) const
{
    QStringList out;
    auto checkFont = [&](const QString &field, const QString &value) {
        if (!availableFonts.contains(value))
            out.append(QStringLiteral("%1 '%2' is not in bundled fonts").arg(field, value));
    };
    checkFont(QStringLiteral("spine_font"), spineFont);
    checkFont(QStringLiteral("title_font"), titleFont);
    checkFont(QStringLiteral("text_font"), textFont);

    auto checkHex = [&](const QString &field, const QString &value) {
        if (!isValidHexColor(value))
            out.append(QStringLiteral("%1 '%2' is not a #rrggbb colour").arg(field, value));
    };
    checkHex(QStringLiteral("bg"), bg);
    checkHex(QStringLiteral("fg"), fg);
    checkHex(QStringLiteral("accent"), accent);

    if (columns < 0 || columns > 3)
        out.append(QStringLiteral("columns must be 0 (auto) to 3"));
    if (frontFocus < 0.0 || frontFocus > 1.0)
        out.append(QStringLiteral("front_focus must be between 0 and 1"));
    if (discFocus < 0.0 || discFocus > 1.0)
        out.append(QStringLiteral("disc_focus must be between 0 and 1"));

    if (out.isEmpty()) {
        const double fgRatio = contrastRatio(fg, bg);
        if (fgRatio < kMinContrastText)
            out.append(QStringLiteral("fg/bg contrast %1:1 is below %2:1")
                           .arg(fgRatio, 0, 'f', 1)
                           .arg(kMinContrastText, 0, 'f', 1));
        const double accRatio = contrastRatio(accent, bg);
        if (accRatio < kMinContrastAccent)
            out.append(QStringLiteral("accent/bg contrast %1:1 is below %2:1")
                           .arg(accRatio, 0, 'f', 1)
                           .arg(kMinContrastAccent, 0, 'f', 1));
    }
    return out;
}

QString formatLabelDuration(double seconds)
{
    if (seconds <= 0.0)
        return {};
    const qint64 s = static_cast<qint64>(std::llround(seconds));
    if (s <= 0)
        return {};
    const qint64 h = s / 3600;
    const qint64 rem = s % 3600;
    const qint64 m = rem / 60;
    const qint64 sec = rem % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(sec, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(sec, 2, 10, QLatin1Char('0'));
}

} // namespace mmm

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <array>
#include <optional>

namespace mmm {

inline constexpr double kMinContrastText = 4.5;   // WCAG AA
inline constexpr double kMinContrastAccent = 3.0;

struct LabelTrack
{
    int disc = 1;
    int number = 0;
    QString title;
    double durationSec = 0.0;
};

struct LabelAlbum
{
    QString artist;
    QString title;
    QString year;
    QString originalYear; // preferred over `year` when present
    QString spineText;    // optional override for "ARTIST · ALBUM" on both spines
    QString folderPath;
    QString coverPath;    // path to folder art (or external image)
    QByteArray coverData; // embedded art bytes when no folder coverPath is used
    QList<LabelTrack> tracks;

    QString displayYear() const { return !originalYear.isEmpty() ? originalYear : year; }
    bool hasCover() const { return !coverPath.isEmpty() || !coverData.isEmpty(); }
};

struct LabelPaletteColor
{
    QString hex;
    double share = 0.0;
};

struct LabelPaletteData
{
    QList<LabelPaletteColor> colors;
    QString edgeHex;

    bool isValid() const { return !edgeHex.isEmpty(); }
};

enum class FrontLayout
{
    FitLeft,
    FitRight,
    Fill,
};

enum class TrackNumbering
{
    ZeroPadded, // "01"
    Plain,      // "1."
    None,       // ""
};

// File stems of the 17 static SIL OFL fonts bundled under assets/fonts/.
QStringList bundledLabelFontStems();

struct LabelStyle
{
    QString bg = QStringLiteral("#111111");
    QString fg = QStringLiteral("#f0f0f0");
    QString accent = QStringLiteral("#d4a017");
    QString spineFont = QStringLiteral("BarlowCondensed-SemiBold");
    QString titleFont = QStringLiteral("BarlowCondensed-Bold");
    QString textFont = QStringLiteral("IBMPlexSansCondensed-Regular");
    bool uppercase = true;
    QString separator = QStringLiteral("·");
    FrontLayout front = FrontLayout::FitLeft;
    double frontFocus = 0.5; // vertical crop focus (0 top, 1 bottom) when front == Fill
    double discFocus = 0.5;  // horizontal crop focus (0 left, 1 right) for 37x54 disc label
    TrackNumbering numbering = TrackNumbering::ZeroPadded;
    bool durations = true;
    int columns = 0; // 0 = auto (1–3), or explicit 1..3

    QJsonObject toJson() const;
    static std::optional<LabelStyle> fromJson(const QJsonObject &obj, QString *error = nullptr);
    QStringList problems(const QStringList &availableFonts = bundledLabelFontStems()) const;
};

QString frontLayoutName(FrontLayout layout);
std::optional<FrontLayout> frontLayoutFromName(QStringView name);
QString trackNumberingName(TrackNumbering numbering);
std::optional<TrackNumbering> trackNumberingFromName(QStringView name);

// --- Colour utilities (WCAG 2.1 contrast & RGB mixing) ---
bool isValidHexColor(QStringView hex);
std::optional<std::array<int, 3>> parseHexRgb(QStringView hex);
QString toHexColor(int r, int g, int b);
double relativeLuminance(QStringView hex);
double contrastRatio(QStringView a, QStringView b);
QString mixColor(QStringView a, QStringView b, double t);

// Derives a readable default style from a cover's extracted palette (WCAG >= 4.5:1 text, >= 3:1 accent).
LabelStyle defaultLabelStyle(const LabelPaletteData &palette);

// Format duration in seconds as "M:SS" or "H:MM:SS" (empty when <= 0).
QString formatLabelDuration(double seconds);

} // namespace mmm

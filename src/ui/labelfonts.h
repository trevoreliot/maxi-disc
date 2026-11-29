// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFont>
#include <QString>
#include <QStringList>

namespace mmm {

// Loads and resolves the 17 bundled static SIL OFL fonts embedded via Qt resources
// (`assets/fonts/`). Thread-safe and idempotent.
class LabelFonts
{
public:
    // Registers all bundled TTFs with QFontDatabase (once). Returns number of font files loaded.
    static int registerBundledFonts();

    // Returns the list of bundled font stems that loaded successfully.
    static QStringList registeredStems();

    // Builds a QFont for a bundled stem (e.g. "BarlowCondensed-SemiBold") at `pointSize`.
    // Falls back to "BarlowCondensed-Regular" or sans-serif if unknown.
    static QFont makeFont(const QString &stem, double pointSize);
};

} // namespace mmm

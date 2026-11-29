// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelfonts.h"

#include <QFontDatabase>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>

static void initLabelFontResources()
{
    Q_INIT_RESOURCE(mmm_label_fonts);
}

namespace {

struct FontSpec
{
    const char *stem;
    const char *resourcePath;
    QFont::Weight weight;
    bool italic;
};

constexpr FontSpec kFontSpecs[] = {
    {"BarlowCondensed-Regular", ":/mmm/fonts/barlowcondensed/BarlowCondensed-Regular.ttf", QFont::Normal, false},
    {"BarlowCondensed-Medium", ":/mmm/fonts/barlowcondensed/BarlowCondensed-Medium.ttf", QFont::Medium, false},
    {"BarlowCondensed-SemiBold", ":/mmm/fonts/barlowcondensed/BarlowCondensed-SemiBold.ttf", QFont::DemiBold, false},
    {"BarlowCondensed-Bold", ":/mmm/fonts/barlowcondensed/BarlowCondensed-Bold.ttf", QFont::Bold, false},
    {"BarlowCondensed-ExtraBold", ":/mmm/fonts/barlowcondensed/BarlowCondensed-ExtraBold.ttf", QFont::ExtraBold, false},
    {"BebasNeue-Regular", ":/mmm/fonts/bebasneue/BebasNeue-Regular.ttf", QFont::Normal, false},
    {"CrimsonText-Regular", ":/mmm/fonts/crimsontext/CrimsonText-Regular.ttf", QFont::Normal, false},
    {"CrimsonText-Italic", ":/mmm/fonts/crimsontext/CrimsonText-Italic.ttf", QFont::Normal, true},
    {"CrimsonText-SemiBold", ":/mmm/fonts/crimsontext/CrimsonText-SemiBold.ttf", QFont::DemiBold, false},
    {"CrimsonText-Bold", ":/mmm/fonts/crimsontext/CrimsonText-Bold.ttf", QFont::Bold, false},
    {"IBMPlexSansCondensed-Regular", ":/mmm/fonts/ibmplexsanscondensed/IBMPlexSansCondensed-Regular.ttf", QFont::Normal, false},
    {"IBMPlexSansCondensed-Italic", ":/mmm/fonts/ibmplexsanscondensed/IBMPlexSansCondensed-Italic.ttf", QFont::Normal, true},
    {"IBMPlexSansCondensed-Medium", ":/mmm/fonts/ibmplexsanscondensed/IBMPlexSansCondensed-Medium.ttf", QFont::Medium, false},
    {"IBMPlexSansCondensed-SemiBold", ":/mmm/fonts/ibmplexsanscondensed/IBMPlexSansCondensed-SemiBold.ttf", QFont::DemiBold, false},
    {"IBMPlexSansCondensed-Bold", ":/mmm/fonts/ibmplexsanscondensed/IBMPlexSansCondensed-Bold.ttf", QFont::Bold, false},
    {"SpaceMono-Regular", ":/mmm/fonts/spacemono/SpaceMono-Regular.ttf", QFont::Normal, false},
    {"SpaceMono-Bold", ":/mmm/fonts/spacemono/SpaceMono-Bold.ttf", QFont::Bold, false},
};

struct LoadedFont
{
    QString family;
    QFont::Weight weight = QFont::Normal;
    bool italic = false;
};

struct Registry
{
    QMutex mutex;
    bool initialized = false;
    QHash<QString, LoadedFont> fonts;
    QStringList stems;
};

Registry &registry()
{
    static Registry r;
    return r;
}

void ensureLoadedLocked(Registry &r)
{
    if (r.initialized)
        return;
    initLabelFontResources();
    for (const FontSpec &spec : kFontSpecs) {
        const QString stem = QString::fromLatin1(spec.stem);
        const QString path = QString::fromLatin1(spec.resourcePath);
        const int id = QFontDatabase::addApplicationFont(path);
        if (id < 0)
            continue;
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (families.isEmpty())
            continue;
        r.fonts.insert(stem, LoadedFont{families.first(), spec.weight, spec.italic});
        r.stems.append(stem);
    }
    r.stems.sort();
    r.initialized = true;
}

} // namespace

namespace mmm {

int LabelFonts::registerBundledFonts()
{
    Registry &r = registry();
    const QMutexLocker lock(&r.mutex);
    ensureLoadedLocked(r);
    return static_cast<int>(r.fonts.size());
}

QStringList LabelFonts::registeredStems()
{
    Registry &r = registry();
    const QMutexLocker lock(&r.mutex);
    ensureLoadedLocked(r);
    return r.stems;
}

QFont LabelFonts::makeFont(const QString &stem, double pointSize)
{
    Registry &r = registry();
    LoadedFont loaded;
    bool found = false;
    {
        const QMutexLocker lock(&r.mutex);
        ensureLoadedLocked(r);
        auto it = r.fonts.constFind(stem);
        if (it == r.fonts.constEnd())
            it = r.fonts.constFind(QStringLiteral("BarlowCondensed-Regular"));
        if (it != r.fonts.constEnd()) {
            loaded = it.value();
            found = true;
        }
    }

    QFont font;
    if (found) {
        font.setFamily(loaded.family);
        font.setWeight(loaded.weight);
        font.setItalic(loaded.italic);
    } else {
        font.setStyleHint(QFont::SansSerif);
    }
    font.setPointSizeF(pointSize);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

} // namespace mmm

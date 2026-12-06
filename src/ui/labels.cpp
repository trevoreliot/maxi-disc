// SPDX-License-Identifier: GPL-3.0-or-later
#include "labels.h"

#include "apppaths.h"
#include "database.h"
#include "labelfonts.h"
#include "labelpalette.h"
#include "library.h"
#include "libraryquery.h"
#include "tagreader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QMetaObject>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>

#include <algorithm>

// ============================================================================
// LabelBatchModel
// ============================================================================

LabelBatchModel::LabelBatchModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int LabelBatchModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant LabelBatchModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_entries.size()))
        return {};
    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case KeyRole:
        return e.key;
    case TitleRole:
        return e.album.title;
    case ArtistRole:
        return e.album.artist;
    case YearRole:
        return e.album.displayYear();
    case TrackCountRole:
        return static_cast<int>(e.album.tracks.size());
    case ArtPxRole:
        return e.artPx;
    case HasArtRole:
        return e.artPx > 0;
    case LowResArtRole:
        return e.artPx > 0 && e.artPx < mmm::labelArtPxNeeded();
    case SourceKindRole:
        return e.sourceKind;
    case WarningsRole:
        return e.warnings;
    case AlbumIdRole:
        return e.libraryAlbumId;
    case HasCustomStyleRole:
        return e.hasCustomStyle;
    }
    return {};
}

QHash<int, QByteArray> LabelBatchModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {YearRole, "year"},
        {TrackCountRole, "trackCount"},
        {ArtPxRole, "artPx"},
        {HasArtRole, "hasArt"},
        {LowResArtRole, "lowResArt"},
        {SourceKindRole, "sourceKind"},
        {WarningsRole, "warnings"},
        {AlbumIdRole, "albumId"},
        {HasCustomStyleRole, "hasCustomStyle"},
    };
}

void LabelBatchModel::setCurrentIndex(int index)
{
    const int clamped = m_entries.isEmpty() ? -1 : std::clamp(index, 0, static_cast<int>(m_entries.size()) - 1);
    if (clamped == m_currentIndex)
        return;
    m_currentIndex = clamped;
    Q_EMIT currentIndexChanged();
}

bool LabelBatchModel::containsKey(const QString &key) const
{
    for (const Entry &e : m_entries) {
        if (e.key == key)
            return true;
    }
    return false;
}

void LabelBatchModel::appendEntry(Entry entry)
{
    const int row = static_cast<int>(m_entries.size());
    beginInsertRows({}, row, row);
    m_entries.append(std::move(entry));
    endInsertRows();
    Q_EMIT countChanged();
    if (m_currentIndex < 0)
        setCurrentIndex(0);
}

bool LabelBatchModel::removeAt(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size()))
        return false;
    beginRemoveRows({}, index, index);
    m_entries.removeAt(index);
    endRemoveRows();
    Q_EMIT countChanged();
    if (m_entries.isEmpty())
        setCurrentIndex(-1);
    else if (m_currentIndex >= static_cast<int>(m_entries.size()))
        setCurrentIndex(static_cast<int>(m_entries.size()) - 1);
    return true;
}

bool LabelBatchModel::moveRowItem(int from, int to)
{
    const int n = static_cast<int>(m_entries.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return false;
    const int dest = to > from ? to + 1 : to;
    if (!beginMoveRows({}, from, from, {}, dest))
        return false;
    m_entries.move(from, to);
    endMoveRows();
    if (m_currentIndex == from)
        setCurrentIndex(to);
    return true;
}

void LabelBatchModel::clear()
{
    if (m_entries.isEmpty())
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    Q_EMIT countChanged();
    setCurrentIndex(-1);
}

void LabelBatchModel::setWarningsByAlbum(const QList<mmm::LabelAlbumWarnings> &warnings)
{
    for (Entry &e : m_entries)
        e.warnings.clear();
    for (const auto &w : warnings) {
        if (w.albumIndex >= 0 && w.albumIndex < static_cast<int>(m_entries.size()))
            m_entries[w.albumIndex].warnings = w.warnings;
    }
    if (!m_entries.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(static_cast<int>(m_entries.size()) - 1), {WarningsRole});
    }
}

QVariantMap LabelBatchModel::get(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_entries.size()))
        return {};
    const Entry &e = m_entries.at(row);
    return {
        {QStringLiteral("key"), e.key},
        {QStringLiteral("title"), e.album.title},
        {QStringLiteral("artist"), e.album.artist},
        {QStringLiteral("year"), e.album.displayYear()},
        {QStringLiteral("trackCount"), static_cast<int>(e.album.tracks.size())},
        {QStringLiteral("artPx"), e.artPx},
        {QStringLiteral("hasArt"), e.artPx > 0},
        {QStringLiteral("lowResArt"), e.artPx > 0 && e.artPx < mmm::labelArtPxNeeded()},
        {QStringLiteral("sourceKind"), e.sourceKind},
        {QStringLiteral("warnings"), e.warnings},
        {QStringLiteral("albumId"), e.libraryAlbumId},
        {QStringLiteral("hasCustomStyle"), e.hasCustomStyle},
    };
}

LabelBatchModel::Entry *LabelBatchModel::entryAt(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size()))
        return nullptr;
    return &m_entries[index];
}

const LabelBatchModel::Entry *LabelBatchModel::entryAt(int index) const
{
    if (index < 0 || index >= static_cast<int>(m_entries.size()))
        return nullptr;
    return &m_entries[index];
}

void LabelBatchModel::notifyEntryChanged(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size()))
        return;
    const QModelIndex idx = this->index(index);
    Q_EMIT dataChanged(idx, idx);
}

// ============================================================================
// LabelFolderModel
// ============================================================================

LabelFolderModel::LabelFolderModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int LabelFolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant LabelFolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_rows.size()))
        return {};
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case IsArtistRole:
        return r.isArtist;
    case NameRole:
        return r.name;
    case ArtistRole:
        return r.artist;
    case FolderPathRole:
        return r.folderPath;
    case AlbumCountRole:
        return r.albumCount;
    case ExpandedRole:
        return r.expanded;
    }
    return {};
}

QHash<int, QByteArray> LabelFolderModel::roleNames() const
{
    return {
        {IsArtistRole, "isArtist"},
        {NameRole, "name"},
        {ArtistRole, "artist"},
        {FolderPathRole, "folderPath"},
        {AlbumCountRole, "albumCount"},
        {ExpandedRole, "expanded"},
    };
}

void LabelFolderModel::setCurrentIndex(int index)
{
    const int clamped = m_rows.isEmpty() ? -1 : std::clamp(index, 0, static_cast<int>(m_rows.size()) - 1);
    if (clamped == m_currentIndex)
        return;
    m_currentIndex = clamped;
    Q_EMIT currentIndexChanged();
}

void LabelFolderModel::setFilterText(const QString &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    Q_EMIT filterTextChanged();
    rebuildRows();
}

void LabelFolderModel::setArtists(QList<mmm::LabelArtistFolder> artists)
{
    m_artists = std::move(artists);
    m_expanded.clear();
    m_totalAlbums = 0;
    for (const auto &a : m_artists)
        m_totalAlbums += static_cast<int>(a.albumFolders.size());
    rebuildRows();
    Q_EMIT dataUpdated();
}

void LabelFolderModel::toggleArtist(int row)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()) || !m_rows.at(row).isArtist)
        return;
    const QString artist = m_rows.at(row).artist;
    if (m_expanded.contains(artist))
        m_expanded.remove(artist);
    else
        m_expanded.insert(artist);
    rebuildRows();
    // Keep cursor on the toggled artist row.
    for (int i = 0; i < static_cast<int>(m_rows.size()); ++i) {
        if (m_rows.at(i).isArtist && m_rows.at(i).artist == artist) {
            setCurrentIndex(i);
            break;
        }
    }
}

QVariantMap LabelFolderModel::get(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return {};
    const Row &r = m_rows.at(row);
    return {
        {QStringLiteral("isArtist"), r.isArtist},
        {QStringLiteral("name"), r.name},
        {QStringLiteral("artist"), r.artist},
        {QStringLiteral("folderPath"), r.folderPath},
        {QStringLiteral("albumCount"), r.albumCount},
        {QStringLiteral("expanded"), r.expanded},
    };
}

void LabelFolderModel::rebuildRows()
{
    const QString needle = m_filter.trimmed().toLower();
    QList<Row> next;
    for (const auto &a : m_artists) {
        const bool artistMatches = needle.isEmpty() || a.artist.toLower().contains(needle);
        QList<QString> matchingAlbums;
        for (const QString &folder : a.albumFolders) {
            const QString albumName = QFileInfo(folder).fileName();
            if (artistMatches || albumName.toLower().contains(needle))
                matchingAlbums.append(folder);
        }
        if (matchingAlbums.isEmpty())
            continue;
        const bool expanded = !needle.isEmpty() || m_expanded.contains(a.artist);
        next.append(Row{
            .isArtist = true,
            .name = a.artist,
            .artist = a.artist,
            .folderPath = {},
            .albumCount = static_cast<int>(matchingAlbums.size()),
            .expanded = expanded,
        });
        if (expanded) {
            for (const QString &folder : matchingAlbums) {
                next.append(Row{
                    .isArtist = false,
                    .name = QFileInfo(folder).fileName(),
                    .artist = a.artist,
                    .folderPath = folder,
                    .albumCount = 0,
                    .expanded = false,
                });
            }
        }
    }

    beginResetModel();
    m_rows = std::move(next);
    endResetModel();
    Q_EMIT countChanged();
    if (m_rows.isEmpty())
        setCurrentIndex(-1);
    else if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_rows.size()))
        setCurrentIndex(0);
}

// ============================================================================
// LabelLibraryModel
// ============================================================================

LabelLibraryModel::LabelLibraryModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int LabelLibraryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant LabelLibraryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_rows.size()))
        return {};
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case IsArtistRole:
        return r.isArtist;
    case NameRole:
        return r.name;
    case ArtistRole:
        return r.artist;
    case ArtistIdRole:
        return static_cast<int>(r.artistId);
    case AlbumIdRole:
        return static_cast<int>(r.albumId);
    case YearRole:
        return r.year;
    case TrackCountRole:
        return r.trackCount;
    case HasArtRole:
        return r.hasArt;
    case AlbumCountRole:
        return r.albumCount;
    case ExpandedRole:
        return r.expanded;
    }
    return {};
}

QHash<int, QByteArray> LabelLibraryModel::roleNames() const
{
    return {
        {IsArtistRole, "isArtist"},
        {NameRole, "name"},
        {ArtistRole, "artist"},
        {ArtistIdRole, "artistId"},
        {AlbumIdRole, "albumId"},
        {YearRole, "year"},
        {TrackCountRole, "trackCount"},
        {HasArtRole, "hasArt"},
        {AlbumCountRole, "albumCount"},
        {ExpandedRole, "expanded"},
    };
}

void LabelLibraryModel::setCurrentIndex(int index)
{
    const int clamped = m_rows.isEmpty() ? -1 : std::clamp(index, 0, static_cast<int>(m_rows.size()) - 1);
    if (clamped == m_currentIndex)
        return;
    m_currentIndex = clamped;
    Q_EMIT currentIndexChanged();
}

void LabelLibraryModel::setFilterText(const QString &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    Q_EMIT filterTextChanged();
    rebuildRows();
}

void LabelLibraryModel::setGroups(QList<ArtistGroup> groups)
{
    m_groups = std::move(groups);
    m_totalAlbums = 0;
    for (const auto &g : m_groups)
        m_totalAlbums += static_cast<int>(g.albums.size());
    rebuildRows();
    Q_EMIT dataUpdated();
}

void LabelLibraryModel::toggleArtist(int row)
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()) || !m_rows.at(row).isArtist)
        return;
    const qint64 artistId = m_rows.at(row).artistId;
    if (m_expanded.contains(artistId))
        m_expanded.remove(artistId);
    else
        m_expanded.insert(artistId);
    rebuildRows();
    for (int i = 0; i < static_cast<int>(m_rows.size()); ++i) {
        if (m_rows.at(i).isArtist && m_rows.at(i).artistId == artistId) {
            setCurrentIndex(i);
            break;
        }
    }
}

QVariantMap LabelLibraryModel::get(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_rows.size()))
        return {};
    const Row &r = m_rows.at(row);
    return {
        {QStringLiteral("isArtist"), r.isArtist},
        {QStringLiteral("name"), r.name},
        {QStringLiteral("artist"), r.artist},
        {QStringLiteral("artistId"), static_cast<int>(r.artistId)},
        {QStringLiteral("albumId"), static_cast<int>(r.albumId)},
        {QStringLiteral("year"), r.year},
        {QStringLiteral("trackCount"), r.trackCount},
        {QStringLiteral("hasArt"), r.hasArt},
        {QStringLiteral("albumCount"), r.albumCount},
        {QStringLiteral("expanded"), r.expanded},
    };
}

void LabelLibraryModel::rebuildRows()
{
    const QString needle = m_filter.trimmed().toLower();
    QList<Row> next;
    for (const auto &g : m_groups) {
        const bool artistMatches = needle.isEmpty() || g.artist.toLower().contains(needle);
        QList<AlbumEntry> matching;
        for (const auto &a : g.albums) {
            if (artistMatches || a.title.toLower().contains(needle))
                matching.append(a);
        }
        if (matching.isEmpty())
            continue;
        const bool expanded = !needle.isEmpty() || m_expanded.contains(g.artistId);
        next.append(Row{
            .isArtist = true,
            .name = g.artist,
            .artist = g.artist,
            .artistId = g.artistId,
            .albumId = 0,
            .year = 0,
            .trackCount = 0,
            .hasArt = false,
            .albumCount = static_cast<int>(matching.size()),
            .expanded = expanded,
        });
        if (expanded) {
            for (const auto &a : matching) {
                next.append(Row{
                    .isArtist = false,
                    .name = a.title,
                    .artist = g.artist,
                    .artistId = g.artistId,
                    .albumId = a.id,
                    .year = a.year,
                    .trackCount = a.trackCount,
                    .hasArt = a.hasArt,
                    .albumCount = 0,
                    .expanded = false,
                });
            }
        }
    }

    beginResetModel();
    m_rows = std::move(next);
    endResetModel();
    Q_EMIT countChanged();
    if (m_rows.isEmpty())
        setCurrentIndex(-1);
    else if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_rows.size()))
        setCurrentIndex(0);
}

// ============================================================================
// Labels singleton
// ============================================================================

namespace {

void initEntryStyle(LabelBatchModel::Entry &entry)
{
    entry.autoStyle = entry.coverImage.isNull()
        ? mmm::LabelStyle{}
        : mmm::defaultLabelStyle(mmm::extractLabelPalette(entry.coverImage));
    entry.style = entry.autoStyle;
    entry.hasCustomStyle = false;
}

LabelBatchModel::Entry buildEntryFromLibraryAlbum(const mmm::Database &db, qint64 albumId)
{
    LabelBatchModel::Entry entry;
    const mmm::LibraryQuery q(db);
    const auto albumOpt = q.album(albumId);
    if (!albumOpt)
        return entry;
    const mmm::AlbumRow &row = *albumOpt;

    entry.key = QStringLiteral("album:%1").arg(row.id);
    entry.sourceKind = QStringLiteral("library");
    entry.libraryAlbumId = static_cast<int>(row.id);
    entry.album.artist = row.artist;
    entry.album.title = row.title;
    if (row.year > 0)
        entry.album.year = QString::number(row.year);
    entry.album.coverPath = row.coverPath;

    const auto tracks = q.albumTracks(albumId);
    entry.album.tracks.reserve(tracks.size());
    for (const mmm::TrackRow &t : tracks) {
        if (entry.album.folderPath.isEmpty() && !t.path.isEmpty())
            entry.album.folderPath = QFileInfo(t.path).absolutePath();
        entry.album.tracks.append(mmm::LabelTrack{
            .disc = t.discNumber > 0 ? t.discNumber : 1,
            .number = t.trackNumber,
            .title = t.title,
            .durationSec = static_cast<double>(t.durationMs) / 1000.0,
        });
    }

    if (entry.album.coverPath.isEmpty() && !row.artTrackPath.isEmpty()) {
        if (const auto pic = mmm::TagReader::readCover(row.artTrackPath); pic && !pic->data.isEmpty())
            entry.album.coverData = pic->data;
    }
    entry.coverImage = mmm::loadLabelCoverImage(entry.album);
    if (!entry.coverImage.isNull())
        entry.artPx = std::min(entry.coverImage.width(), entry.coverImage.height());
    initEntryStyle(entry);
    return entry;
}

LabelBatchModel::Entry buildEntryFromPlaylist(const mmm::Database &db, qint64 playlistId)
{
    LabelBatchModel::Entry entry;
    const mmm::LibraryQuery q(db);
    QString playlistName;
    for (const auto &p : q.playlists()) {
        if (p.id == playlistId) {
            playlistName = p.name;
            break;
        }
    }
    if (playlistName.isEmpty())
        return entry;

    entry.key = QStringLiteral("playlist:%1").arg(playlistId);
    entry.sourceKind = QStringLiteral("library");
    entry.album.artist = QStringLiteral("Mix Disc");
    entry.album.title = playlistName;

    const auto tracks = q.playlistTracks(playlistId);
    entry.album.tracks.reserve(tracks.size());
    int num = 1;
    for (const mmm::TrackRow &t : tracks) {
        const QString title = t.artist.isEmpty() ? t.title : QStringLiteral("%1 — %2").arg(t.artist, t.title);
        entry.album.tracks.append(mmm::LabelTrack{
            .disc = 1,
            .number = num++,
            .title = title,
            .durationSec = static_cast<double>(t.durationMs) / 1000.0,
        });
        if (!entry.album.hasCover()) {
            if (!t.coverPath.isEmpty()) {
                entry.album.coverPath = t.coverPath;
            } else if (t.hasEmbeddedArt && !t.path.isEmpty()) {
                if (const auto pic = mmm::TagReader::readCover(t.path); pic && !pic->data.isEmpty())
                    entry.album.coverData = pic->data;
            }
        }
    }
    entry.coverImage = mmm::loadLabelCoverImage(entry.album);
    if (!entry.coverImage.isNull())
        entry.artPx = std::min(entry.coverImage.width(), entry.coverImage.height());
    initEntryStyle(entry);
    return entry;
}

} // namespace

Labels *Labels::s_instance = nullptr;

Labels::Labels(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
{
    if (m_options.workDir.isEmpty())
        m_options.workDir = QDir(mmm::AppPaths::coverCacheDir()).filePath(QStringLiteral("../labels"));
    m_options.workDir = QDir::cleanPath(m_options.workDir);
    m_pool.setMaxThreadCount(2);

    s_instance = this;
    // Register bundled OFL fonts once on the GUI thread before QML windows exist so worker
    // thread renders never trigger QFontDatabase::fontDatabaseChanged / invalidateFontData.
    mmm::LabelFonts::registerBundledFonts();
    loadSettings();
    updateCapacity();

    m_renderDebounce.setSingleShot(true);
    m_renderDebounce.setInterval(120);
    connect(&m_renderDebounce, &QTimer::timeout, this, &Labels::startRender);

    connect(&m_batch, &LabelBatchModel::countChanged, this, &Labels::batchSummaryChanged);
    connect(&m_batch, &LabelBatchModel::countChanged, this, &Labels::selectedStyleChanged);
    connect(&m_batch, &LabelBatchModel::currentIndexChanged, this, &Labels::selectedStyleChanged);
    connect(this, &Labels::paperChanged, this, &Labels::batchSummaryChanged);
    connect(this, &Labels::layoutModeChanged, this, &Labels::batchSummaryChanged);
    connect(this, &Labels::paperChanged, this, &Labels::lpCommandPreviewChanged);
    connect(this, &Labels::printOptionsChanged, this, &Labels::lpCommandPreviewChanged);
    connect(this, &Labels::previewChanged, this, &Labels::lpCommandPreviewChanged);
    connect(this, &Labels::previewChanged, this, &Labels::currentPageUrlChanged);
    connect(this, &Labels::currentPageChanged, this, &Labels::currentPageUrlChanged);

    if (m_options.discoverPrintersOnStart)
        refreshPrinters();

    if (auto *lib = Library::instance()) {
        connect(lib, &Library::changed, this, &Labels::refreshLibraryTree);
        connect(lib, &Library::changed, this, &Labels::refreshBatchLibraryCovers);
    }
    refreshLibraryTree();
}

Labels::~Labels()
{
    m_pool.waitForDone();
    if (s_instance == this)
        s_instance = nullptr;
}

Labels *Labels::create(QQmlEngine *engine, QJSEngine *)
{
    Q_ASSERT_X(s_instance, "Labels::create", "Construct Labels before loading QML");
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    Q_UNUSED(engine);
    return s_instance;
}

void Labels::loadSettings()
{
    if (!m_options.persistSettings)
        return;
    QSettings s;
    const QString paperStr = s.value(QStringLiteral("labels/paper"), QStringLiteral("letter")).toString();
    m_paper = mmm::paperFromName(paperStr).value_or(mmm::Paper::Letter);
    const QString layoutStr = s.value(QStringLiteral("labels/layoutMode"), QStringLiteral("straight-edge")).toString();
    m_layoutMode = mmm::labelLayoutModeFromName(layoutStr).value_or(mmm::LabelLayoutMode::StraightEdge);
    m_selectedPrinter = s.value(QStringLiteral("labels/printer")).toString();
    m_grayscale = s.value(QStringLiteral("labels/grayscale"), false).toBool();
    const QString savedRoot = s.value(QStringLiteral("labels/folderRoot")).toString();
    if (!savedRoot.isEmpty() && QFileInfo(savedRoot).isDir())
        setFolderRoot(savedRoot);
}

void Labels::saveSettings()
{
    if (!m_options.persistSettings)
        return;
    QSettings s;
    s.setValue(QStringLiteral("labels/paper"), mmm::paperName(m_paper));
    s.setValue(QStringLiteral("labels/layoutMode"), mmm::labelLayoutModeName(m_layoutMode));
    s.setValue(QStringLiteral("labels/printer"), m_selectedPrinter);
    s.setValue(QStringLiteral("labels/grayscale"), m_grayscale);
    s.setValue(QStringLiteral("labels/folderRoot"), m_folderRoot);
}

QString Labels::slotSummary() const
{
    const int n = m_batch.count();
    const int cap = capacity();
    if (m_testSheetMode)
        return QStringLiteral("Test sheet · %1 (%2 slots)").arg(paperName()).arg(cap);
    return QStringLiteral("%1 / %2 albums · %3").arg(n).arg(cap).arg(paperName());
}

void Labels::updateCapacity()
{
    mmm::SheetConfig cfg;
    cfg.paper = m_paper;
    cfg.layoutMode = m_layoutMode;
    const int cap = mmm::sheetCapacity(cfg, 2);
    if (cap != m_capacity) {
        m_capacity = cap;
        Q_EMIT capacityChanged();
    }
}

void Labels::setPaper(int index)
{
    const mmm::Paper next = (index == 1) ? mmm::Paper::A4 : mmm::Paper::Letter;
    if (next == m_paper)
        return;
    m_paper = next;
    updateCapacity();
    saveSettings();
    Q_EMIT paperChanged();
    scheduleRender();
}

void Labels::setLayoutMode(int index)
{
    const mmm::LabelLayoutMode next = (index == 1)
        ? mmm::LabelLayoutMode::Compact
        : mmm::LabelLayoutMode::StraightEdge;
    if (next == m_layoutMode)
        return;
    m_layoutMode = next;
    updateCapacity();
    saveSettings();
    Q_EMIT layoutModeChanged();
    scheduleRender();
}

void Labels::setFolderRootUrl(const QUrl &url)
{
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (!path.isEmpty())
        setFolderRoot(path);
}

void Labels::setFolderRoot(const QString &path)
{
    const QString clean = QDir::cleanPath(path.trimmed());
    if (clean.isEmpty())
        return;
    if (clean != m_folderRoot) {
        m_folderRoot = clean;
        saveSettings();
        Q_EMIT folderRootChanged();
    }
    const int gen = ++m_folderScanGen;
    m_scanningFolder = true;
    Q_EMIT scanningFolderChanged();

    m_pool.start([this, clean, gen] {
        auto artists = mmm::LabelFolderScanner::scanMusicRoot(clean);
        QMetaObject::invokeMethod(this, [this, gen, artists = std::move(artists)]() mutable {
            if (gen != m_folderScanGen)
                return;
            m_scanningFolder = false;
            Q_EMIT scanningFolderChanged();
            m_folderModel.setArtists(std::move(artists));
        }, Qt::QueuedConnection);
    });
}

void Labels::toggleLibraryArtist(int row)
{
    m_libraryModel.toggleArtist(row);
}

void Labels::refreshLibraryTree()
{
    if (m_options.databasePath.isEmpty())
        return;
    const int gen = ++m_libraryLoadGen;
    const QString dbPath = m_options.databasePath;
    m_pool.start([this, gen, dbPath] {
        mmm::Database db;
        QString err;
        if (!db.open(dbPath, &err))
            return;
        const mmm::LibraryQuery q(db);
        // albums(0, 0) is sorted by artist sort name, then year, then title.
        const auto rows = q.albums(0, 0);
        QList<LabelLibraryModel::ArtistGroup> groups;
        for (const mmm::AlbumRow &a : rows) {
            if (groups.isEmpty() || groups.last().artistId != a.artistId) {
                groups.append(LabelLibraryModel::ArtistGroup{
                    .artistId = a.artistId,
                    .artist = a.artist.isEmpty() ? QStringLiteral("Unknown Artist") : a.artist,
                    .albums = {},
                });
            }
            groups.last().albums.append(LabelLibraryModel::AlbumEntry{
                .id = a.id,
                .title = a.title,
                .year = a.year,
                .trackCount = a.trackCount,
                .hasArt = !a.coverPath.isEmpty() || !a.artTrackPath.isEmpty(),
            });
        }
        QMetaObject::invokeMethod(this, [this, gen, groups = std::move(groups)]() mutable {
            if (gen != m_libraryLoadGen)
                return;
            m_libraryModel.setGroups(std::move(groups));
        }, Qt::QueuedConnection);
    });
}

void Labels::toggleFolderArtist(int row)
{
    m_folderModel.toggleArtist(row);
}

void Labels::setShowGuides(bool on)
{
    if (on == m_showGuides)
        return;
    m_showGuides = on;
    Q_EMIT renderOptionsChanged();
    scheduleRender();
}

void Labels::setCurrentPage(int page)
{
    const int maxPage = std::max(0, m_pageCount - 1);
    const int clamped = std::clamp(page, 0, maxPage);
    if (clamped == m_currentPage)
        return;
    m_currentPage = clamped;
    Q_EMIT currentPageChanged();
}

void Labels::setSelectedPrinter(const QString &printer)
{
    const QString trimmed = printer.trimmed();
    if (trimmed == m_selectedPrinter)
        return;
    m_selectedPrinter = trimmed;
    saveSettings();
    Q_EMIT printOptionsChanged();
}

void Labels::setGrayscale(bool gray)
{
    if (gray == m_grayscale)
        return;
    m_grayscale = gray;
    saveSettings();
    Q_EMIT printOptionsChanged();
}

void Labels::setCopies(int n)
{
    const int clamped = std::clamp(n, 1, 20);
    if (clamped == m_copies)
        return;
    m_copies = clamped;
    Q_EMIT printOptionsChanged();
}

mmm::LabelPrintOptions Labels::currentPrintOptions() const
{
    mmm::LabelPrintOptions opts;
    opts.paper = m_paper;
    opts.printer = m_selectedPrinter;
    opts.copies = m_copies;
    opts.grayscale = m_grayscale;
    return opts;
}

QString Labels::pdfOutputPath() const
{
    const QString fileName = m_testSheetMode ? QStringLiteral("testsheet.pdf") : QStringLiteral("labels.pdf");
    return QDir(m_options.workDir).filePath(fileName);
}

QString Labels::lpCommandPreview() const
{
    const QString target = !m_currentPdfPath.isEmpty() ? m_currentPdfPath : pdfOutputPath();
    return mmm::LabelPrinter::formatShellCommand(target, currentPrintOptions(), m_options.printerPrograms.lp);
}

void Labels::addLibraryAlbum(int albumId)
{
    addLibraryItem(QStringLiteral("album"), albumId);
}

void Labels::addLibraryItem(const QString &kind, int id)
{
    if (id <= 0 || m_options.databasePath.isEmpty())
        return;
    const QString dbPath = m_options.databasePath;
    m_pool.start([this, dbPath, kind, id] {
        mmm::Database db;
        QString dbErr;
        if (!db.open(dbPath, &dbErr)) {
            QMetaObject::invokeMethod(this, [this, dbErr] {
                setError(dbErr);
            }, Qt::QueuedConnection);
            return;
        }
        const mmm::LibraryQuery q(db);
        QList<qint64> albumIds;
        if (kind == QLatin1StringView("album")) {
            albumIds.append(id);
        } else if (kind == QLatin1StringView("artist")) {
            for (const auto &a : q.albums(id, 0))
                albumIds.append(a.id);
        } else if (kind == QLatin1StringView("genre")) {
            for (const auto &a : q.albums(0, id))
                albumIds.append(a.id);
        }

        QList<LabelBatchModel::Entry> loaded;
        if (kind == QLatin1StringView("playlist")) {
            auto entry = buildEntryFromPlaylist(db, id);
            if (!entry.key.isEmpty())
                loaded.append(std::move(entry));
        } else {
            loaded.reserve(albumIds.size());
            for (const qint64 aid : albumIds) {
                auto entry = buildEntryFromLibraryAlbum(db, aid);
                if (!entry.key.isEmpty())
                    loaded.append(std::move(entry));
            }
        }

        QMetaObject::invokeMethod(this, [this, loaded = std::move(loaded)]() mutable {
            int added = 0;
            int skipped = 0;
            for (auto &entry : loaded) {
                if (m_batch.containsKey(entry.key)) {
                    ++skipped;
                    continue;
                }
                m_batch.appendEntry(std::move(entry));
                ++added;
            }
            if (added > 0) {
                if (m_testSheetMode) {
                    m_testSheetMode = false;
                    Q_EMIT testSheetModeChanged();
                    Q_EMIT batchSummaryChanged();
                }
                scheduleRender();
                const QString msg = added == 1 ? QStringLiteral("Added 1 album to MD Labels")
                                               : QStringLiteral("Added %1 albums to MD Labels").arg(added);
                Q_EMIT notice(msg, false);
            } else if (skipped > 0) {
                Q_EMIT notice(QStringLiteral("Already in label batch"), false);
            }
        }, Qt::QueuedConnection);
    });
}

void Labels::addFolderAlbum(const QString &folderPath, const QString &artistName, const QString &albumName)
{
    const QString clean = QDir::cleanPath(folderPath.trimmed());
    if (clean.isEmpty())
        return;
    const QString key = QStringLiteral("folder:%1").arg(clean);
    if (m_batch.containsKey(key)) {
        Q_EMIT notice(QStringLiteral("Already in label batch"), false);
        return;
    }

    m_pool.start([this, clean, key, artistName, albumName] {
        LabelBatchModel::Entry entry;
        entry.key = key;
        entry.sourceKind = QStringLiteral("folder");
        entry.album = mmm::LabelFolderScanner::readAlbumFolder(clean, artistName, albumName);
        entry.coverImage = mmm::loadLabelCoverImage(entry.album);
        if (!entry.coverImage.isNull())
            entry.artPx = std::min(entry.coverImage.width(), entry.coverImage.height());
        initEntryStyle(entry);

        QMetaObject::invokeMethod(this, [this, entry = std::move(entry)]() mutable {
            if (m_batch.containsKey(entry.key)) {
                Q_EMIT notice(QStringLiteral("Already in label batch"), false);
                return;
            }
            const QString title = entry.album.title;
            m_batch.appendEntry(std::move(entry));
            if (m_testSheetMode) {
                m_testSheetMode = false;
                Q_EMIT testSheetModeChanged();
                Q_EMIT batchSummaryChanged();
            }
            scheduleRender();
            Q_EMIT notice(QStringLiteral("Added “%1” to MD Labels").arg(title), false);
        }, Qt::QueuedConnection);
    });
}

void Labels::removeAt(int index)
{
    if (!m_batch.removeAt(index))
        return;
    if (!m_testSheetMode)
        scheduleRender();
}

void Labels::moveItem(int from, int to)
{
    if (!m_batch.moveRowItem(from, to))
        return;
    if (!m_testSheetMode)
        scheduleRender();
}

void Labels::clearBatch()
{
    m_batch.clear();
    if (!m_testSheetMode)
        scheduleRender();
}

QString Labels::pageImageUrl(int pageIndex) const
{
    if (m_previewRevision <= 0 || pageIndex < 0 || pageIndex >= m_pageCount)
        return {};
    return QStringLiteral("image://labelpreview/%1/%2").arg(m_previewRevision).arg(pageIndex);
}

void Labels::renderNow()
{
    startRender();
}

void Labels::previewTestSheet()
{
    if (!m_testSheetMode) {
        m_testSheetMode = true;
        Q_EMIT testSheetModeChanged();
        Q_EMIT batchSummaryChanged();
    }
    startRender();
}

void Labels::exitTestSheet()
{
    if (!m_testSheetMode)
        return;
    m_testSheetMode = false;
    Q_EMIT testSheetModeChanged();
    Q_EMIT batchSummaryChanged();
    scheduleRender();
}

bool Labels::savePdfAs(const QUrl &destUrl)
{
    const QString dest = destUrl.isLocalFile() ? destUrl.toLocalFile() : destUrl.toString();
    if (dest.isEmpty() || m_currentPdfPath.isEmpty() || !QFileInfo::exists(m_currentPdfPath)) {
        setError(QStringLiteral("No rendered PDF to save."));
        return false;
    }
    if (QFile::exists(dest) && !QFile::remove(dest)) {
        setError(QStringLiteral("Could not overwrite %1").arg(dest));
        return false;
    }
    if (!QFile::copy(m_currentPdfPath, dest)) {
        setError(QStringLiteral("Could not save PDF to %1").arg(dest));
        return false;
    }
    setStatus(QStringLiteral("Saved PDF to %1").arg(dest));
    Q_EMIT notice(QStringLiteral("Saved PDF"), false);
    return true;
}

void Labels::scheduleRender()
{
    m_renderDebounce.stop();
    startRender();
}

void Labels::scheduleRenderDebounced()
{
    m_renderDebounce.start();
}

void Labels::startRender()
{
    const int gen = ++m_renderGen;
    if (!m_testSheetMode && m_batch.count() == 0) {
        m_previewStore->clear();
        m_rendering = false;
        m_pageCount = 0;
        m_currentPage = 0;
        m_currentPdfPath.clear();
        m_warnings.clear();
        Q_EMIT renderingChanged();
        Q_EMIT currentPageChanged();
        Q_EMIT previewChanged();
        return;
    }

    m_rendering = true;
    Q_EMIT renderingChanged();
    clearError();

    const bool testMode = m_testSheetMode;
    const QString outPath = pdfOutputPath();
    mmm::LabelRenderOptions opts;
    opts.config.paper = m_paper;
    opts.config.layoutMode = m_layoutMode;
    opts.showGuides = m_showGuides;
    opts.previewDpi = 150;

    QList<mmm::LabelSheetItem> items;
    if (!testMode) {
        const auto &entries = m_batch.entries();
        items.reserve(entries.size());
        for (const auto &e : entries) {
            items.append(mmm::LabelSheetItem{
                .album = e.album,
                .style = e.style,
                .coverImage = e.coverImage,
            });
        }
    }

    // Qt's Fontconfig font engine (QFontEngineMultiFontConfig) is GUI-thread-only; running
    // QPainter/QFontMetricsF on a QThreadPool thread leaks thread-local FcPattern caches.
    // Heavy I/O (DB, TagReader, folder scanning, cover decoding, lp/lpstat) runs on m_pool;
    // painting the sheet itself (~20 ms) runs queued on the GUI thread so rapid edits coalesce.
    QTimer::singleShot(0, this, [this, gen, testMode, outPath, opts, items = std::move(items)]() mutable {
        if (gen != m_renderGen)
            return;
        mmm::LabelRenderResult res = testMode
            ? mmm::LabelSheetPainter::renderTestSheet(outPath, opts.config, /*pages=*/2, /*albumCount=*/0, opts.previewDpi)
            : mmm::LabelSheetPainter::renderSheet(items, outPath, opts);

        m_rendering = false;
        Q_EMIT renderingChanged();

        if (!res.ok) {
            setError(res.error);
            return;
        }

        const int rev = m_previewRevision + 1;
        m_previewStore->setPages(rev, std::move(res.previewPages));
        m_previewRevision = rev;
        m_pageCount = res.pageCount;
        m_currentPdfPath = res.pdfPath;

        QStringList flatWarnings;
        if (!testMode) {
            m_batch.setWarningsByAlbum(res.warnings);
            for (const auto &aw : res.warnings) {
                for (const QString &msg : aw.warnings)
                    flatWarnings.append(QStringLiteral("%1: %2").arg(aw.albumLabel, msg));
            }
        }
        m_warnings = std::move(flatWarnings);

        if (m_currentPage >= m_pageCount) {
            m_currentPage = std::max(0, m_pageCount - 1);
            Q_EMIT currentPageChanged();
        }
        Q_EMIT previewChanged();
    });
}

void Labels::refreshPrinters()
{
    const auto progs = m_options.printerPrograms;
    m_pool.start([this, progs] {
        auto disc = mmm::LabelPrinter::discoverPrinters(progs);
        QMetaObject::invokeMethod(this, [this, disc = std::move(disc)]() mutable {
            m_printers = std::move(disc.printers);
            m_defaultPrinter = std::move(disc.defaultPrinter);
            if (!m_selectedPrinter.isEmpty() && !m_printers.contains(m_selectedPrinter)) {
                m_selectedPrinter.clear();
                Q_EMIT printOptionsChanged();
            }
            Q_EMIT printersChanged();
        }, Qt::QueuedConnection);
    });
}

void Labels::printCurrent()
{
    if (m_printing || m_rendering)
        return;
    if (m_currentPdfPath.isEmpty() || !QFileInfo::exists(m_currentPdfPath)) {
        setError(QStringLiteral("Add albums or open the test sheet before printing."));
        return;
    }

    m_printing = true;
    Q_EMIT printingChanged();
    clearError();

    const QString pdf = m_currentPdfPath;
    const auto opts = currentPrintOptions();
    const auto progs = m_options.printerPrograms;

    m_pool.start([this, pdf, opts, progs] {
        const auto res = mmm::LabelPrinter::printPdf(pdf, opts, progs);
        QMetaObject::invokeMethod(this, [this, res] {
            m_printing = false;
            Q_EMIT printingChanged();
            if (!res.ok) {
                setError(res.error);
                Q_EMIT notice(res.error, true);
                return;
            }
            const QString msg = !res.output.isEmpty() ? res.output : QStringLiteral("Sent to printer via lp");
            setStatus(msg);
            Q_EMIT notice(msg, false);
        }, Qt::QueuedConnection);
    });
}

void Labels::clearError()
{
    if (m_errorString.isEmpty())
        return;
    m_errorString.clear();
    Q_EMIT errorStringChanged();
}

void Labels::setError(const QString &msg)
{
    m_errorString = msg;
    Q_EMIT errorStringChanged();
}

void Labels::setStatus(const QString &msg)
{
    m_statusMessage = msg;
    Q_EMIT statusMessageChanged();
}

// ============================================================================
// L3: Per-album styling, crop controls, cover refresh, and MiniDisc disc labels
// ============================================================================

bool Labels::hasSelectedAlbum() const
{
    return m_batch.entryAt(m_batch.currentIndex()) != nullptr;
}

int Labels::selectedAlbumId() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->libraryAlbumId : 0;
}

QString Labels::selectedAlbumLabel() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return {};
    return e->album.artist.isEmpty() ? e->album.title
                                     : QStringLiteral("%1 — %2").arg(e->album.title, e->album.artist);
}

bool Labels::selectedNeedsArt() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e && (e->artPx <= 0 || e->artPx < mmm::labelArtPxNeeded());
}

bool Labels::selectedHasCustomStyle() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e && e->hasCustomStyle;
}

QString Labels::selectedSpineText() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->album.spineText : QString();
}

void Labels::setSelectedSpineText(const QString &text)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->album.spineText == text)
        return;
    e->album.spineText = text;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

int Labels::selectedFrontLayout() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return 0;
    switch (e->style.front) {
    case mmm::FrontLayout::FitLeft: return 0;
    case mmm::FrontLayout::FitRight: return 1;
    case mmm::FrontLayout::Fill: return 2;
    }
    return 0;
}

void Labels::setSelectedFrontLayout(int layout)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return;
    const auto next = layout == 1 ? mmm::FrontLayout::FitRight
                    : layout == 2 ? mmm::FrontLayout::Fill
                                  : mmm::FrontLayout::FitLeft;
    if (e->style.front == next)
        return;
    e->style.front = next;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

double Labels::selectedDiscFocus() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.discFocus : 0.5;
}

void Labels::setSelectedDiscFocus(double focus)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const double clamped = std::clamp(focus, 0.0, 1.0);
    if (!e || std::abs(e->style.discFocus - clamped) < 1e-4)
        return;
    e->style.discFocus = clamped;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

double Labels::selectedFrontFocus() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.frontFocus : 0.5;
}

void Labels::setSelectedFrontFocus(double focus)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const double clamped = std::clamp(focus, 0.0, 1.0);
    if (!e || std::abs(e->style.frontFocus - clamped) < 1e-4)
        return;
    e->style.frontFocus = clamped;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

int Labels::selectedColumns() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.columns : 0;
}

void Labels::setSelectedColumns(int cols)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const int clamped = std::clamp(cols, 0, 3);
    if (!e || e->style.columns == clamped)
        return;
    e->style.columns = clamped;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

bool Labels::selectedDurations() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.durations : true;
}

void Labels::setSelectedDurations(bool on)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->style.durations == on)
        return;
    e->style.durations = on;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

bool Labels::selectedUppercase() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.uppercase : true;
}

void Labels::setSelectedUppercase(bool on)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->style.uppercase == on)
        return;
    e->style.uppercase = on;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

int Labels::selectedNumbering() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return 0;
    switch (e->style.numbering) {
    case mmm::TrackNumbering::ZeroPadded: return 0;
    case mmm::TrackNumbering::Plain: return 1;
    case mmm::TrackNumbering::None: return 2;
    }
    return 0;
}

void Labels::setSelectedNumbering(int numbering)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return;
    const auto next = numbering == 1 ? mmm::TrackNumbering::Plain
                    : numbering == 2 ? mmm::TrackNumbering::None
                                     : mmm::TrackNumbering::ZeroPadded;
    if (e->style.numbering == next)
        return;
    e->style.numbering = next;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

QString Labels::selectedSpineFont() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.spineFont : QString();
}

void Labels::setSelectedSpineFont(const QString &font)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->style.spineFont == font || !mmm::bundledLabelFontStems().contains(font))
        return;
    e->style.spineFont = font;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

QString Labels::selectedTitleFont() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.titleFont : QString();
}

void Labels::setSelectedTitleFont(const QString &font)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->style.titleFont == font || !mmm::bundledLabelFontStems().contains(font))
        return;
    e->style.titleFont = font;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

QString Labels::selectedTextFont() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.textFont : QString();
}

void Labels::setSelectedTextFont(const QString &font)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e || e->style.textFont == font || !mmm::bundledLabelFontStems().contains(font))
        return;
    e->style.textFont = font;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

QString Labels::selectedBg() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.bg : QString();
}

void Labels::setSelectedBg(const QString &hex)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const QString trimmed = hex.trimmed();
    if (!e || !mmm::isValidHexColor(trimmed) || e->style.bg == trimmed)
        return;
    e->style.bg = trimmed;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

QString Labels::selectedFg() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.fg : QString();
}

void Labels::setSelectedFg(const QString &hex)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const QString trimmed = hex.trimmed();
    if (!e || !mmm::isValidHexColor(trimmed) || e->style.fg == trimmed)
        return;
    e->style.fg = trimmed;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

QString Labels::selectedAccent() const
{
    const auto *e = m_batch.entryAt(m_batch.currentIndex());
    return e ? e->style.accent : QString();
}

void Labels::setSelectedAccent(const QString &hex)
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    const QString trimmed = hex.trimmed();
    if (!e || !mmm::isValidHexColor(trimmed) || e->style.accent == trimmed)
        return;
    e->style.accent = trimmed;
    e->hasCustomStyle = true;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRenderDebounced();
}

void Labels::resetSelectedStyle()
{
    auto *e = m_batch.entryAt(m_batch.currentIndex());
    if (!e)
        return;
    e->style = e->autoStyle;
    e->album.spineText.clear();
    e->hasCustomStyle = false;
    m_batch.notifyEntryChanged(m_batch.currentIndex());
    Q_EMIT selectedStyleChanged();
    scheduleRender();
}

void Labels::addCustomDisc(const QString &title, const QString &artist, const QVariantList &tracks)
{
    const QString cleanTitle = title.trimmed().isEmpty() ? QStringLiteral("Untitled MiniDisc") : title.trimmed();
    const QString cleanArtist = artist.trimmed().isEmpty() ? QStringLiteral("MiniDisc") : artist.trimmed();
    const QString key = QStringLiteral("minidisc:%1:%2").arg(cleanArtist, cleanTitle);

    LabelBatchModel::Entry entry;
    entry.key = key;
    entry.sourceKind = QStringLiteral("minidisc");
    entry.album.title = cleanTitle;
    entry.album.artist = cleanArtist;

    int num = 1;
    entry.album.tracks.reserve(tracks.size());
    for (const QVariant &v : tracks) {
        const QVariantMap m = v.toMap();
        const QString tTitle = m.value(QStringLiteral("title")).toString().trimmed();
        double durSec = m.value(QStringLiteral("durationSec")).toDouble();
        if (durSec <= 0.0)
            durSec = m.value(QStringLiteral("durationMs")).toDouble() / 1000.0;
        entry.album.tracks.append(mmm::LabelTrack{
            .disc = 1,
            .number = num++,
            .title = tTitle.isEmpty() ? QStringLiteral("Track %1").arg(num - 1) : tTitle,
            .durationSec = durSec,
        });
    }
    initEntryStyle(entry);

    if (m_batch.containsKey(entry.key)) {
        Q_EMIT notice(QStringLiteral("Already in label batch"), false);
        return;
    }
    m_batch.appendEntry(std::move(entry));
    if (m_testSheetMode) {
        m_testSheetMode = false;
        Q_EMIT testSheetModeChanged();
        Q_EMIT batchSummaryChanged();
    }
    scheduleRender();
    Q_EMIT notice(QStringLiteral("Added “%1” to MD Labels").arg(cleanTitle), false);
}

void Labels::refreshBatchLibraryCovers()
{
    if (m_options.databasePath.isEmpty())
        return;
    QList<int> albumIds;
    for (const auto &e : m_batch.entries()) {
        if (e.libraryAlbumId > 0)
            albumIds.append(e.libraryAlbumId);
    }
    if (albumIds.isEmpty())
        return;

    const QString dbPath = m_options.databasePath;
    m_pool.start([this, dbPath, albumIds] {
        mmm::Database db;
        QString err;
        if (!db.open(dbPath, &err))
            return;
        QList<LabelBatchModel::Entry> refreshed;
        refreshed.reserve(albumIds.size());
        for (const int aid : albumIds) {
            auto e = buildEntryFromLibraryAlbum(db, aid);
            if (!e.key.isEmpty())
                refreshed.append(std::move(e));
        }
        QMetaObject::invokeMethod(this, [this, refreshed = std::move(refreshed)]() mutable {
            bool changed = false;
            for (auto &fresh : refreshed) {
                for (int i = 0; i < m_batch.count(); ++i) {
                    auto *existing = m_batch.entryAt(i);
                    if (!existing || existing->key != fresh.key)
                        continue;
                    if (existing->artPx != fresh.artPx || existing->album.coverPath != fresh.album.coverPath
                        || existing->album.coverData != fresh.album.coverData
                        || existing->album.title != fresh.album.title
                        || existing->album.artist != fresh.album.artist) {
                        const QString savedSpine = existing->album.spineText;
                        existing->album = fresh.album;
                        existing->album.spineText = savedSpine;
                        existing->coverImage = fresh.coverImage;
                        existing->artPx = fresh.artPx;
                        existing->autoStyle = fresh.autoStyle;
                        if (!existing->hasCustomStyle)
                            existing->style = fresh.autoStyle;
                        m_batch.notifyEntryChanged(i);
                        changed = true;
                    }
                    break;
                }
            }
            if (changed) {
                Q_EMIT selectedStyleChanged();
                if (!m_testSheetMode)
                    scheduleRender();
            }
        }, Qt::QueuedConnection);
    });
}

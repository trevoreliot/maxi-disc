// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelfolderscanner.h"
#include "labelgeometry.h"
#include "labelpreviewprovider.h"
#include "labelprinter.h"
#include "labelsheetpainter.h"

#include <QAbstractListModel>
#include <QImage>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;

// Albums queued for the current MiniDisc label sheet.
class LabelBatchModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Labels")
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)

public:
    enum Roles {
        KeyRole = Qt::UserRole + 1,
        TitleRole,
        ArtistRole,
        YearRole,
        TrackCountRole,
        ArtPxRole,
        HasArtRole,
        LowResArtRole,
        SourceKindRole,
        WarningsRole,
        AlbumIdRole,
        HasCustomStyleRole,
    };

    struct Entry
    {
        QString key;
        QString sourceKind; // "library", "folder", or "minidisc"
        int libraryAlbumId = 0;
        mmm::LabelAlbum album;
        mmm::LabelStyle autoStyle;
        mmm::LabelStyle style;
        bool hasCustomStyle = false;
        QImage coverImage;
        int artPx = 0; // min(width, height), 0 if none
        QStringList warnings;
    };

    explicit LabelBatchModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_entries.size()); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);

    bool containsKey(const QString &key) const;
    void appendEntry(Entry entry);
    bool removeAt(int index);
    bool moveRowItem(int from, int to);
    void clear();
    void setWarningsByAlbum(const QList<mmm::LabelAlbumWarnings> &warnings);
    const QList<Entry> &entries() const { return m_entries; }
    Entry *entryAt(int index);
    const Entry *entryAt(int index) const;
    void notifyEntryChanged(int index);
    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void countChanged();
    void currentIndexChanged();

private:
    QList<Entry> m_entries;
    int m_currentIndex = -1;
};

// Flat collapsible artist -> album folder list for picking albums from disk (<root>/<artist>/<album>).
class LabelFolderModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Labels")
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged FINAL)
    Q_PROPERTY(int artistCount READ artistCount NOTIFY dataUpdated FINAL)
    Q_PROPERTY(int albumCount READ albumCount NOTIFY dataUpdated FINAL)

public:
    enum Roles {
        IsArtistRole = Qt::UserRole + 1,
        NameRole,
        ArtistRole,
        FolderPathRole,
        AlbumCountRole,
        ExpandedRole,
    };

    explicit LabelFolderModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_rows.size()); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QString filterText() const { return m_filter; }
    void setFilterText(const QString &filter);
    int artistCount() const { return static_cast<int>(m_artists.size()); }
    int albumCount() const { return m_totalAlbums; }

    void setArtists(QList<mmm::LabelArtistFolder> artists);
    void toggleArtist(int row);
    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void countChanged();
    void currentIndexChanged();
    void filterTextChanged();
    void dataUpdated();

private:
    struct Row
    {
        bool isArtist = false;
        QString name;
        QString artist;
        QString folderPath;
        int albumCount = 0;
        bool expanded = false;
    };

    void rebuildRows();

    QList<mmm::LabelArtistFolder> m_artists;
    QSet<QString> m_expanded;
    QString m_filter;
    QList<Row> m_rows;
    int m_totalAlbums = 0;
    int m_currentIndex = -1;
};

// Flat collapsible artist -> album tree backed by the Music Library database.
class LabelLibraryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Labels")
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged FINAL)
    Q_PROPERTY(int artistCount READ artistCount NOTIFY dataUpdated FINAL)
    Q_PROPERTY(int albumCount READ albumCount NOTIFY dataUpdated FINAL)

public:
    enum Roles {
        IsArtistRole = Qt::UserRole + 1,
        NameRole,
        ArtistRole,
        ArtistIdRole,
        AlbumIdRole,
        YearRole,
        TrackCountRole,
        HasArtRole,
        AlbumCountRole,
        ExpandedRole,
    };

    struct AlbumEntry
    {
        qint64 id = 0;
        QString title;
        int year = 0;
        int trackCount = 0;
        bool hasArt = false;
    };

    struct ArtistGroup
    {
        qint64 artistId = 0;
        QString artist;
        QList<AlbumEntry> albums;
    };

    explicit LabelLibraryModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_rows.size()); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QString filterText() const { return m_filter; }
    void setFilterText(const QString &filter);
    int artistCount() const { return static_cast<int>(m_groups.size()); }
    int albumCount() const { return m_totalAlbums; }

    void setGroups(QList<ArtistGroup> groups);
    void toggleArtist(int row);
    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void countChanged();
    void currentIndexChanged();
    void filterTextChanged();
    void dataUpdated();

private:
    struct Row
    {
        bool isArtist = false;
        QString name;
        QString artist;
        qint64 artistId = 0;
        qint64 albumId = 0;
        int year = 0;
        int trackCount = 0;
        bool hasArt = false;
        int albumCount = 0;
        bool expanded = false;
    };

    void rebuildRows();

    QList<ArtistGroup> m_groups;
    QSet<qint64> m_expanded;
    QString m_filter;
    QList<Row> m_rows;
    int m_totalAlbums = 0;
    int m_currentIndex = -1;
};

// QML singleton backing Screen 4 ("4  MD Labels"): album selection (Library DB or disk folder),
// batch management, background PDF + 150 dpi preview rendering, and true-size CUPS `lp` printing.
// Construct before the QML engine (main.cpp, tst_qml's Setup).
class Labels : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(LabelBatchModel *batch READ batch CONSTANT FINAL)
    Q_PROPERTY(LabelLibraryModel *libraryModel READ libraryModel CONSTANT FINAL)
    Q_PROPERTY(LabelFolderModel *folderModel READ folderModel CONSTANT FINAL)
    Q_PROPERTY(int paper READ paper WRITE setPaper NOTIFY paperChanged FINAL)
    Q_PROPERTY(int layoutMode READ layoutMode WRITE setLayoutMode NOTIFY layoutModeChanged FINAL)
    Q_PROPERTY(int capacity READ capacity NOTIFY capacityChanged FINAL)
    Q_PROPERTY(QString paperName READ paperName NOTIFY paperChanged FINAL)
    Q_PROPERTY(QString slotSummary READ slotSummary NOTIFY batchSummaryChanged FINAL)
    Q_PROPERTY(QString folderRoot READ folderRoot WRITE setFolderRoot NOTIFY folderRootChanged FINAL)
    Q_PROPERTY(bool scanningFolder READ scanningFolder NOTIFY scanningFolderChanged FINAL)
    Q_PROPERTY(bool showGuides READ showGuides WRITE setShowGuides NOTIFY renderOptionsChanged FINAL)
    Q_PROPERTY(bool testSheetMode READ testSheetMode NOTIFY testSheetModeChanged FINAL)
    Q_PROPERTY(bool rendering READ rendering NOTIFY renderingChanged FINAL)
    Q_PROPERTY(int previewRevision READ previewRevision NOTIFY previewChanged FINAL)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY previewChanged FINAL)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged FINAL)
    Q_PROPERTY(QString currentPageUrl READ currentPageUrl NOTIFY currentPageUrlChanged FINAL)
    Q_PROPERTY(QString currentPdfPath READ currentPdfPath NOTIFY previewChanged FINAL)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY previewChanged FINAL)
    Q_PROPERTY(QStringList printers READ printers NOTIFY printersChanged FINAL)
    Q_PROPERTY(QString defaultPrinter READ defaultPrinter NOTIFY printersChanged FINAL)
    Q_PROPERTY(QString selectedPrinter READ selectedPrinter WRITE setSelectedPrinter NOTIFY printOptionsChanged FINAL)
    Q_PROPERTY(bool grayscale READ grayscale WRITE setGrayscale NOTIFY printOptionsChanged FINAL)
    Q_PROPERTY(int copies READ copies WRITE setCopies NOTIFY printOptionsChanged FINAL)
    Q_PROPERTY(bool printing READ printing NOTIFY printingChanged FINAL)
    Q_PROPERTY(QString lpCommandPreview READ lpCommandPreview NOTIFY lpCommandPreviewChanged FINAL)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged FINAL)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged FINAL)

    // L3: Per-album styling & crop controls for the currently selected batch row.
    Q_PROPERTY(QStringList availableFonts READ availableFonts CONSTANT FINAL)
    Q_PROPERTY(bool hasSelectedAlbum READ hasSelectedAlbum NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(int selectedAlbumId READ selectedAlbumId NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedAlbumLabel READ selectedAlbumLabel NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(bool selectedNeedsArt READ selectedNeedsArt NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(bool selectedHasCustomStyle READ selectedHasCustomStyle NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedSpineText READ selectedSpineText WRITE setSelectedSpineText NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(int selectedFrontLayout READ selectedFrontLayout WRITE setSelectedFrontLayout NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(double selectedDiscFocus READ selectedDiscFocus WRITE setSelectedDiscFocus NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(double selectedFrontFocus READ selectedFrontFocus WRITE setSelectedFrontFocus NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(int selectedColumns READ selectedColumns WRITE setSelectedColumns NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(bool selectedDurations READ selectedDurations WRITE setSelectedDurations NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(bool selectedUppercase READ selectedUppercase WRITE setSelectedUppercase NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(int selectedNumbering READ selectedNumbering WRITE setSelectedNumbering NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedSpineFont READ selectedSpineFont WRITE setSelectedSpineFont NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedTitleFont READ selectedTitleFont WRITE setSelectedTitleFont NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedTextFont READ selectedTextFont WRITE setSelectedTextFont NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedStyleChanged FINAL)
    Q_PROPERTY(QString selectedAccent READ selectedAccent WRITE setSelectedAccent NOTIFY selectedStyleChanged FINAL)

public:
    struct Options
    {
        QString databasePath;
        QString workDir; // directory for generated preview PDFs
        mmm::LabelPrinterPrograms printerPrograms;
        bool persistSettings = true;
        bool discoverPrintersOnStart = true;
    };

    explicit Labels(Options options, QObject *parent = nullptr);
    ~Labels() override;

    static Labels *create(QQmlEngine *engine, QJSEngine *jsEngine);
    static Labels *instance() { return s_instance; }

    std::shared_ptr<mmm::LabelPreviewStore> previewStore() const { return m_previewStore; }

    LabelBatchModel *batch() { return &m_batch; }
    LabelLibraryModel *libraryModel() { return &m_libraryModel; }
    LabelFolderModel *folderModel() { return &m_folderModel; }

    int paper() const { return m_paper == mmm::Paper::A4 ? 1 : 0; }
    void setPaper(int index);
    int layoutMode() const { return m_layoutMode == mmm::LabelLayoutMode::Compact ? 1 : 0; }
    void setLayoutMode(int index);
    int capacity() const { return m_capacity; }
    QString paperName() const { return m_paper == mmm::Paper::A4 ? QStringLiteral("A4") : QStringLiteral("US Letter"); }
    QString slotSummary() const;

    QString folderRoot() const { return m_folderRoot; }
    void setFolderRoot(const QString &path);
    bool scanningFolder() const { return m_scanningFolder; }

    bool showGuides() const { return m_showGuides; }
    void setShowGuides(bool on);
    bool testSheetMode() const { return m_testSheetMode; }
    bool rendering() const { return m_rendering; }
    int previewRevision() const { return m_previewRevision; }
    int pageCount() const { return m_pageCount; }
    int currentPage() const { return m_currentPage; }
    void setCurrentPage(int page);
    QString currentPageUrl() const { return pageImageUrl(m_currentPage); }
    QString currentPdfPath() const { return m_currentPdfPath; }
    QStringList warnings() const { return m_warnings; }

    QStringList printers() const { return m_printers; }
    QString defaultPrinter() const { return m_defaultPrinter; }
    QString selectedPrinter() const { return m_selectedPrinter; }
    void setSelectedPrinter(const QString &printer);
    bool grayscale() const { return m_grayscale; }
    void setGrayscale(bool gray);
    int copies() const { return m_copies; }
    void setCopies(int n);
    bool printing() const { return m_printing; }
    QString lpCommandPreview() const;
    QString statusMessage() const { return m_statusMessage; }
    QString errorString() const { return m_errorString; }

    QStringList availableFonts() const { return mmm::bundledLabelFontStems(); }
    bool hasSelectedAlbum() const;
    int selectedAlbumId() const;
    QString selectedAlbumLabel() const;
    bool selectedNeedsArt() const;
    bool selectedHasCustomStyle() const;
    QString selectedSpineText() const;
    void setSelectedSpineText(const QString &text);
    int selectedFrontLayout() const;
    void setSelectedFrontLayout(int layout);
    double selectedDiscFocus() const;
    void setSelectedDiscFocus(double focus);
    double selectedFrontFocus() const;
    void setSelectedFrontFocus(double focus);
    int selectedColumns() const;
    void setSelectedColumns(int cols);
    bool selectedDurations() const;
    void setSelectedDurations(bool on);
    bool selectedUppercase() const;
    void setSelectedUppercase(bool on);
    int selectedNumbering() const;
    void setSelectedNumbering(int numbering);
    QString selectedSpineFont() const;
    void setSelectedSpineFont(const QString &font);
    QString selectedTitleFont() const;
    void setSelectedTitleFont(const QString &font);
    QString selectedTextFont() const;
    void setSelectedTextFont(const QString &font);
    QString selectedBg() const;
    void setSelectedBg(const QString &hex);
    QString selectedFg() const;
    void setSelectedFg(const QString &hex);
    QString selectedAccent() const;
    void setSelectedAccent(const QString &hex);

    Q_INVOKABLE void resetSelectedStyle();
    Q_INVOKABLE void addCustomDisc(const QString &title, const QString &artist, const QVariantList &tracks);

    Q_INVOKABLE void setFolderRootUrl(const QUrl &url);
    Q_INVOKABLE void toggleLibraryArtist(int row);
    Q_INVOKABLE void refreshLibraryTree();
    Q_INVOKABLE void toggleFolderArtist(int row);
    Q_INVOKABLE void addLibraryAlbum(int albumId);
    Q_INVOKABLE void addLibraryItem(const QString &kind, int id);
    Q_INVOKABLE void addFolderAlbum(const QString &folderPath,
                                    const QString &artistName = {},
                                    const QString &albumName = {});
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE void moveItem(int from, int to);
    Q_INVOKABLE void clearBatch();

    Q_INVOKABLE QString pageImageUrl(int pageIndex) const;
    Q_INVOKABLE void renderNow();
    Q_INVOKABLE void previewTestSheet();
    Q_INVOKABLE void exitTestSheet();
    Q_INVOKABLE bool savePdfAs(const QUrl &destUrl);

    Q_INVOKABLE void refreshPrinters();
    Q_INVOKABLE void printCurrent();
    Q_INVOKABLE void clearError();

Q_SIGNALS:
    void paperChanged();
    void layoutModeChanged();
    void capacityChanged();
    void batchSummaryChanged();
    void folderRootChanged();
    void scanningFolderChanged();
    void renderOptionsChanged();
    void testSheetModeChanged();
    void renderingChanged();
    void previewChanged();
    void currentPageChanged();
    void currentPageUrlChanged();
    void printersChanged();
    void printOptionsChanged();
    void printingChanged();
    void lpCommandPreviewChanged();
    void statusMessageChanged();
    void errorStringChanged();
    void selectedStyleChanged();
    void notice(const QString &text, bool isError);

private:
    void loadSettings();
    void saveSettings();
    void updateCapacity();
    void scheduleRender();
    void scheduleRenderDebounced();
    void startRender();
    void refreshBatchLibraryCovers();
    void setError(const QString &msg);
    void setStatus(const QString &msg);
    mmm::LabelPrintOptions currentPrintOptions() const;
    QString pdfOutputPath() const;

    static Labels *s_instance;

    Options m_options;
    QThreadPool m_pool;
    QTimer m_renderDebounce;
    std::shared_ptr<mmm::LabelPreviewStore> m_previewStore = std::make_shared<mmm::LabelPreviewStore>();
    LabelBatchModel m_batch;
    LabelLibraryModel m_libraryModel;
    LabelFolderModel m_folderModel;
    int m_libraryLoadGen = 0;

    mmm::Paper m_paper = mmm::Paper::Letter;
    mmm::LabelLayoutMode m_layoutMode = mmm::LabelLayoutMode::StraightEdge;
    int m_capacity = 8;
    QString m_folderRoot;
    bool m_scanningFolder = false;
    int m_folderScanGen = 0;

    bool m_showGuides = false;
    bool m_testSheetMode = false;
    bool m_rendering = false;
    int m_renderGen = 0;
    int m_previewRevision = 0;
    int m_pageCount = 0;
    int m_currentPage = 0;
    QString m_currentPdfPath;
    QStringList m_warnings;

    QStringList m_printers;
    QString m_defaultPrinter;
    QString m_selectedPrinter;
    bool m_grayscale = false;
    int m_copies = 1;
    bool m_printing = false;

    QString m_statusMessage;
    QString m_errorString;
};

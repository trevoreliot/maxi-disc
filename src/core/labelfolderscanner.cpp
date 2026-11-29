// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelfolderscanner.h"

#include "tagreader.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <tuple>

namespace mmm {

namespace {

int coverFileRank(const QString &fileName)
{
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0)
        return 0;
    const QString ext = fileName.mid(dot + 1).toLower();
    static const QSet<QString> kImgExts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"),
    };
    if (!kImgExts.contains(ext))
        return 0;

    static const QStringList kPreferred = {
        QStringLiteral("cover"), QStringLiteral("front"), QStringLiteral("folder"), QStringLiteral("album"),
    };
    const QString base = fileName.left(dot).toLower();
    const qsizetype idx = kPreferred.indexOf(base);
    // Preferred names rank 10..7; any other image ranks 1.
    return idx >= 0 ? static_cast<int>(10 - idx) : 1;
}

struct ReadTrackEntry
{
    int disc = 1;
    int number = 0;
    QString fileName;
    LabelTrack track;
};

} // namespace

bool LabelFolderScanner::isAudioFile(const QString &fileName)
{
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0)
        return false;
    const QString ext = fileName.mid(dot + 1).toLower();
    static const QSet<QString> kAudioExts = {
        QStringLiteral("flac"), QStringLiteral("mp3"),  QStringLiteral("m4a"), QStringLiteral("mp4"),
        QStringLiteral("ogg"),  QStringLiteral("oga"),  QStringLiteral("opus"), QStringLiteral("wav"),
        QStringLiteral("aiff"), QStringLiteral("aif"),  QStringLiteral("wma"), QStringLiteral("wv"),
        QStringLiteral("ape"),
    };
    return kAudioExts.contains(ext);
}

bool LabelFolderScanner::isAlbumFolder(const QString &folderPath)
{
    const QDir dir(folderPath);
    if (!dir.exists())
        return false;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : entries) {
        if (isAudioFile(fi.fileName()))
            return true;
    }
    return false;
}

QString LabelFolderScanner::findFolderCover(const QString &folderPath)
{
    const QDir dir(folderPath);
    if (!dir.exists())
        return {};
    QString bestPath;
    int bestRank = 0;
    qint64 bestSize = -1;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : entries) {
        const int rank = coverFileRank(fi.fileName());
        if (rank == 0)
            continue;
        if (rank > bestRank || (rank == bestRank && fi.size() > bestSize)) {
            bestRank = rank;
            bestSize = fi.size();
            bestPath = fi.absoluteFilePath();
        }
    }
    return bestPath;
}

QList<LabelArtistFolder> LabelFolderScanner::scanMusicRoot(const QString &rootPath)
{
    QList<LabelArtistFolder> result;
    const QDir root(rootPath);
    if (!root.exists())
        return result;

    QFileInfoList artistDirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    std::sort(artistDirs.begin(), artistDirs.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.fileName().toLower() < b.fileName().toLower();
    });

    for (const QFileInfo &artistInfo : artistDirs) {
        const QDir artistDir(artistInfo.absoluteFilePath());
        QFileInfoList albumDirs = artistDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        std::sort(albumDirs.begin(), albumDirs.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.fileName().toLower() < b.fileName().toLower();
        });
        QList<QString> albums;
        for (const QFileInfo &albumInfo : albumDirs) {
            if (isAlbumFolder(albumInfo.absoluteFilePath()))
                albums.append(albumInfo.absoluteFilePath());
        }
        if (!albums.isEmpty())
            result.append({artistInfo.fileName(), std::move(albums)});
    }
    return result;
}

LabelAlbum LabelFolderScanner::readAlbumFolder(const QString &albumDir,
                                               const QString &fallbackArtist,
                                               const QString &fallbackAlbum)
{
    const QFileInfo dirInfo(albumDir);
    const QString parentName = dirInfo.dir().dirName();
    LabelAlbum album;
    album.folderPath = dirInfo.absoluteFilePath();
    album.artist = !fallbackArtist.isEmpty() ? fallbackArtist : parentName;
    album.title = !fallbackAlbum.isEmpty() ? fallbackAlbum : dirInfo.fileName();

    album.coverPath = findFolderCover(album.folderPath);

    const QDir dir(album.folderPath);
    QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    QList<ReadTrackEntry> entries;
    QString tagArtist;
    QString tagAlbum;
    int tagYear = 0;

    for (const QFileInfo &fi : files) {
        if (!isAudioFile(fi.fileName()))
            continue;
        const auto tags = TagReader::read(fi.absoluteFilePath());
        ReadTrackEntry e;
        e.fileName = fi.fileName();
        if (tags) {
            if (tagArtist.isEmpty())
                tagArtist = tags->effectiveAlbumArtist();
            if (tagAlbum.isEmpty() && !tags->album.isEmpty())
                tagAlbum = tags->album;
            if (tagYear == 0 && tags->year > 0)
                tagYear = tags->year;
            e.disc = tags->discNumber > 0 ? tags->discNumber : 1;
            e.number = tags->trackNumber;
            e.track.disc = e.disc;
            e.track.number = tags->trackNumber;
            e.track.title = !tags->title.isEmpty() ? tags->title : fi.completeBaseName();
            e.track.durationSec = static_cast<double>(tags->durationMs) / 1000.0;
            if (album.coverPath.isEmpty() && album.coverData.isEmpty() && tags->hasEmbeddedArt) {
                if (const auto pic = TagReader::readCover(fi.absoluteFilePath()); pic && !pic->data.isEmpty())
                    album.coverData = pic->data;
            }
        } else {
            e.track.disc = 1;
            e.track.title = fi.completeBaseName();
        }
        entries.append(std::move(e));
    }

    if (!tagArtist.isEmpty())
        album.artist = tagArtist;
    if (!tagAlbum.isEmpty())
        album.title = tagAlbum;
    if (tagYear > 0)
        album.year = QString::number(tagYear);

    std::sort(entries.begin(), entries.end(), [](const ReadTrackEntry &a, const ReadTrackEntry &b) {
        return std::tie(a.disc, a.number, a.fileName) < std::tie(b.disc, b.number, b.fileName);
    });

    int fallbackNum = 1;
    album.tracks.reserve(entries.size());
    for (ReadTrackEntry &e : entries) {
        if (e.track.number <= 0)
            e.track.number = fallbackNum;
        ++fallbackNum;
        album.tracks.append(std::move(e.track));
    }
    return album;
}

} // namespace mmm

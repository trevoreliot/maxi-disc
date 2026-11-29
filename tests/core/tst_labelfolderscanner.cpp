// SPDX-License-Identifier: GPL-3.0-or-later
#include "gstinit.h"
#include "labelfolderscanner.h"
#include "tagwriter.h"
#include "testmedia.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace mmm;

class LabelFolderScannerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        mmm::gst::ensureInitialized();
    }

    void scansRootAndReadsAlbum()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir root(tmp.path());

        // Create <root>/Beta Band/Album One (with folder cover + 2 tagged tracks)
        // and <root>/alpha/EmptyDir (no audio -> skipped)
        // and <root>/alpha/Embedded Only (embedded cover, no folder cover).
        const QString album1 = root.filePath(QStringLiteral("Beta Band/Album One"));
        const QString emptyDir = root.filePath(QStringLiteral("alpha/EmptyDir"));
        const QString album2 = root.filePath(QStringLiteral("alpha/Embedded Only"));
        QVERIFY(QDir().mkpath(album1));
        QVERIFY(QDir().mkpath(emptyDir));
        QVERIFY(QDir().mkpath(album2));

        const QString t1 = QDir(album1).filePath(QStringLiteral("02-second.flac"));
        const QString t2 = QDir(album1).filePath(QStringLiteral("01-first.flac"));
        QCOMPARE(test::generateTone(t1, QStringLiteral("flacenc"), 1200,
                                    QStringLiteral("title=\"Second Song\",artist=\"Beta Band\",album=\"Album One\",track-number=(uint)2")),
                 QString());
        QCOMPARE(test::generateTone(t2, QStringLiteral("flacenc"), 1500,
                                    QStringLiteral("title=\"First Song\",artist=\"Beta Band\",album=\"Album One\",track-number=(uint)1")),
                 QString());
        {
            TagChanges yearChange;
            yearChange.year = 2001;
            QString err;
            QVERIFY2(TagWriter::write(t1, yearChange, &err), qPrintable(err));
            QVERIFY2(TagWriter::write(t2, yearChange, &err), qPrintable(err));
        }

        // Folder art: cover.jpg should beat random.png.
        const QByteArray jpgBytes = test::generateImage(64, 64, QStringLiteral("jpegenc"));
        const QByteArray pngBytes = test::generateImage(64, 64, QStringLiteral("pngenc"));
        QVERIFY(!jpgBytes.isEmpty());
        QVERIFY(!pngBytes.isEmpty());
        {
            QFile f(QDir(album1).filePath(QStringLiteral("random.png")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(pngBytes);
        }
        {
            QFile f(QDir(album1).filePath(QStringLiteral("cover.jpg")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(jpgBytes);
        }

        // Album 2 with embedded art only.
        const QString t3 = QDir(album2).filePath(QStringLiteral("track.flac"));
        QCOMPARE(test::generateTone(t3, QStringLiteral("flacenc"), 1000,
                                    QStringLiteral("title=\"Solo\",artist=\"Alpha\",album=\"Embedded Only\",track-number=(uint)1")),
                 QString());
        TagChanges embed;
        embed.frontCover = EmbeddedPicture{jpgBytes, QStringLiteral("image/jpeg"), QStringLiteral("Front Cover"), {}};
        QString writeErr;
        QVERIFY2(TagWriter::write(t3, embed, &writeErr), qPrintable(writeErr));

        // Scan music root: sorted case-insensitively ("alpha" before "Beta Band"), empty dir skipped.
        const auto artists = LabelFolderScanner::scanMusicRoot(root.path());
        QCOMPARE(artists.size(), 2);
        QCOMPARE(artists[0].artist, QStringLiteral("alpha"));
        QCOMPARE(artists[0].albumFolders.size(), 1);
        QCOMPARE(artists[1].artist, QStringLiteral("Beta Band"));
        QCOMPARE(artists[1].albumFolders.size(), 1);

        // Read album 1: tracks ordered by track number, folder cover preferred.
        const LabelAlbum a1 = LabelFolderScanner::readAlbumFolder(album1);
        QCOMPARE(a1.artist, QStringLiteral("Beta Band"));
        QCOMPARE(a1.title, QStringLiteral("Album One"));
        QCOMPARE(a1.year, QStringLiteral("2001"));
        QCOMPARE(a1.tracks.size(), 2);
        QCOMPARE(a1.tracks[0].number, 1);
        QCOMPARE(a1.tracks[0].title, QStringLiteral("First Song"));
        QCOMPARE(a1.tracks[1].number, 2);
        QCOMPARE(a1.tracks[1].title, QStringLiteral("Second Song"));
        QVERIFY(a1.coverPath.endsWith(QStringLiteral("cover.jpg")));
        QVERIFY(a1.coverData.isEmpty());

        // Read album 2: falls back to embedded cover bytes.
        const LabelAlbum a2 = LabelFolderScanner::readAlbumFolder(album2);
        QCOMPARE(a2.artist, QStringLiteral("Alpha"));
        QCOMPARE(a2.title, QStringLiteral("Embedded Only"));
        QVERIFY(a2.coverPath.isEmpty());
        QCOMPARE(a2.coverData, jpgBytes);
    }
};

QTEST_GUILESS_MAIN(LabelFolderScannerTest)
#include "tst_labelfolderscanner.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "labelstyle.h"

#include <QList>
#include <QString>

namespace mmm {

struct LabelArtistFolder
{
    QString artist;
    QList<QString> albumFolders; // sorted case-insensitively by folder name
};

// Scans `<root>/<artist>/<album>` directories for audio albums and reads a single album folder
// using TagReader (local tags + folder/embedded cover art). Stateless and safe on QThreadPool.
class LabelFolderScanner
{
public:
    static bool isAudioFile(const QString &fileName);
    static bool isAlbumFolder(const QString &folderPath);
    static QString findFolderCover(const QString &folderPath);

    // Lists artists (subdirectories of `rootPath`) that contain at least one album folder with audio.
    static QList<LabelArtistFolder> scanMusicRoot(const QString &rootPath);

    // Reads tags, track list, and cover (folder art preferred, else embedded cover) from `albumDir`.
    // Falls back to folder names and file names if tags are missing.
    static LabelAlbum readAlbumFolder(const QString &albumDir,
                                      const QString &fallbackArtist = {},
                                      const QString &fallbackAlbum = {});
};

} // namespace mmm

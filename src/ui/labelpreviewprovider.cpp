// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelpreviewprovider.h"

#include <QMutexLocker>

namespace mmm {

void LabelPreviewStore::setPages(int revision, QList<QImage> pages)
{
    const QMutexLocker lock(&m_mutex);
    m_revision = revision;
    m_pages = std::move(pages);
}

void LabelPreviewStore::clear()
{
    const QMutexLocker lock(&m_mutex);
    ++m_revision;
    m_pages.clear();
}

QImage LabelPreviewStore::page(int pageIndex) const
{
    const QMutexLocker lock(&m_mutex);
    if (pageIndex < 0 || pageIndex >= static_cast<int>(m_pages.size()))
        return {};
    return m_pages.at(pageIndex);
}

int LabelPreviewStore::revision() const
{
    const QMutexLocker lock(&m_mutex);
    return m_revision;
}

} // namespace mmm

LabelPreviewProvider::LabelPreviewProvider(std::shared_ptr<mmm::LabelPreviewStore> store)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_store(std::move(store))
{
}

QImage LabelPreviewProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // Format: "<revision>/<pageIndex>" (revision busts QML's image cache on re-render).
    const qsizetype slash = id.lastIndexOf(QLatin1Char('/'));
    const QString pageStr = slash >= 0 ? id.mid(slash + 1) : id;
    bool ok = false;
    const int pageIndex = pageStr.toInt(&ok);
    if (!ok || !m_store)
        return {};

    QImage img = m_store->page(pageIndex);
    if (img.isNull())
        return {};

    if (size)
        *size = img.size();
    if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0)
        return img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

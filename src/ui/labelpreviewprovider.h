// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QList>
#include <QMutex>
#include <QQuickImageProvider>

#include <memory>

namespace mmm {

// Thread-safe holder shared between the Labels singleton and LabelPreviewProvider so rendered
// sheet pages can be displayed in QML via `image://labelpreview/<rev>/<page>`.
class LabelPreviewStore
{
public:
    void setPages(int revision, QList<QImage> pages);
    void clear();
    QImage page(int pageIndex) const;
    int revision() const;

private:
    mutable QMutex m_mutex;
    int m_revision = 0;
    QList<QImage> m_pages;
};

} // namespace mmm

class LabelPreviewProvider final : public QQuickImageProvider
{
public:
    explicit LabelPreviewProvider(std::shared_ptr<mmm::LabelPreviewStore> store);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    std::shared_ptr<mmm::LabelPreviewStore> m_store;
};

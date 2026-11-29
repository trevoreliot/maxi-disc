// SPDX-License-Identifier: GPL-3.0-or-later
#include "labelpalette.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mmm {

namespace {

struct RgbPixel
{
    int r = 0;
    int g = 0;
    int b = 0;
};

struct ColorBox
{
    size_t begin = 0;
    size_t end = 0;

    size_t count() const { return end - begin; }
};

int channelRange(const std::vector<RgbPixel> &pixels, const ColorBox &box, int &outChannel)
{
    int minC[3] = {255, 255, 255};
    int maxC[3] = {0, 0, 0};
    for (size_t i = box.begin; i < box.end; ++i) {
        const RgbPixel &p = pixels[i];
        minC[0] = std::min(minC[0], p.r);
        maxC[0] = std::max(maxC[0], p.r);
        minC[1] = std::min(minC[1], p.g);
        maxC[1] = std::max(maxC[1], p.g);
        minC[2] = std::min(minC[2], p.b);
        maxC[2] = std::max(maxC[2], p.b);
    }
    int bestRange = -1;
    outChannel = 0;
    for (int ch = 0; ch < 3; ++ch) {
        const int range = maxC[ch] - minC[ch];
        if (range > bestRange) {
            bestRange = range;
            outChannel = ch;
        }
    }
    return bestRange;
}

int pixelChannel(const RgbPixel &p, int ch)
{
    return ch == 0 ? p.r : ch == 1 ? p.g : p.b;
}

} // namespace

LabelPaletteData extractLabelPalette(const QImage &image, int numColors)
{
    LabelPaletteData out;
    if (image.isNull() || numColors <= 0)
        return out;

    constexpr int kDim = 96;
    const QImage small = image.convertToFormat(QImage::Format_RGB888)
                             .scaled(kDim, kDim, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int w = small.width();
    const int h = small.height();
    if (w <= 0 || h <= 0)
        return out;

    std::vector<RgbPixel> pixels;
    pixels.reserve(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const uchar *line = small.constScanLine(y);
        for (int x = 0; x < w; ++x)
            pixels.push_back({line[x * 3], line[x * 3 + 1], line[x * 3 + 2]});
    }

    // Average perimeter pixels (top/bottom rows + left/right columns, matching style.py).
    long long edgeR = 0;
    long long edgeG = 0;
    long long edgeB = 0;
    long long edgeCount = 0;
    auto addEdge = [&](int x, int y) {
        const RgbPixel &p = pixels[static_cast<size_t>(y * w + x)];
        edgeR += p.r;
        edgeG += p.g;
        edgeB += p.b;
        ++edgeCount;
    };
    for (int x = 0; x < w; ++x) {
        addEdge(x, 0);
        addEdge(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        addEdge(0, y);
        addEdge(w - 1, y);
    }
    if (edgeCount > 0) {
        const double d = static_cast<double>(edgeCount);
        out.edgeHex = toHexColor(
            static_cast<int>(std::lround(static_cast<double>(edgeR) / d)),
            static_cast<int>(std::lround(static_cast<double>(edgeG) / d)),
            static_cast<int>(std::lround(static_cast<double>(edgeB) / d)));
    }

    // Median-cut quantization into `numColors` buckets.
    std::vector<ColorBox> boxes;
    boxes.push_back({0, pixels.size()});
    while (static_cast<int>(boxes.size()) < numColors) {
        size_t bestIdx = boxes.size();
        int bestScore = 0;
        int bestCh = 0;
        for (size_t i = 0; i < boxes.size(); ++i) {
            if (boxes[i].count() < 2)
                continue;
            int ch = 0;
            const int range = channelRange(pixels, boxes[i], ch);
            if (range > bestScore) {
                bestScore = range;
                bestIdx = i;
                bestCh = ch;
            }
        }
        if (bestIdx == boxes.size())
            break;

        const ColorBox box = boxes[bestIdx];
        const size_t mid = box.begin + box.count() / 2;
        std::nth_element(
            pixels.begin() + static_cast<std::ptrdiff_t>(box.begin),
            pixels.begin() + static_cast<std::ptrdiff_t>(mid),
            pixels.begin() + static_cast<std::ptrdiff_t>(box.end),
            [bestCh](const RgbPixel &a, const RgbPixel &b) {
                return pixelChannel(a, bestCh) < pixelChannel(b, bestCh);
            });
        boxes[bestIdx] = {box.begin, mid};
        boxes.push_back({mid, box.end});
    }

    const double total = static_cast<double>(pixels.size());
    out.colors.reserve(static_cast<qsizetype>(boxes.size()));
    for (const ColorBox &box : boxes) {
        if (box.count() == 0)
            continue;
        long long sr = 0;
        long long sg = 0;
        long long sb = 0;
        for (size_t i = box.begin; i < box.end; ++i) {
            sr += pixels[i].r;
            sg += pixels[i].g;
            sb += pixels[i].b;
        }
        const double cnt = static_cast<double>(box.count());
        const QString hex = toHexColor(
            static_cast<int>(std::lround(static_cast<double>(sr) / cnt)),
            static_cast<int>(std::lround(static_cast<double>(sg) / cnt)),
            static_cast<int>(std::lround(static_cast<double>(sb) / cnt)));
        out.colors.append({hex, std::round((cnt / total) * 1000.0) / 1000.0});
    }
    std::sort(out.colors.begin(), out.colors.end(), [](const LabelPaletteColor &a, const LabelPaletteColor &b) {
        return a.share > b.share;
    });
    return out;
}

QImage loadLabelCoverImage(const LabelAlbum &album)
{
    if (!album.coverPath.isEmpty()) {
        QImage img(album.coverPath);
        if (!img.isNull())
            return img;
    }
    if (!album.coverData.isEmpty()) {
        QImage img;
        if (img.loadFromData(album.coverData))
            return img;
    }
    return {};
}

} // namespace mmm

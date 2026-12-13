#include "BlockDetector.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace Gdiplus;

// RAII 封装 Gdiplus::Bitmap::LockBits，保证异常或提前返回时正确 UnlockBits。
class BitmapLock {
public:
    BitmapLock(Bitmap* bmp, int w, int h) : bmp_(bmp) {
        Rect rc(0, 0, w, h);
        ok_ = (bmp_->LockBits(&rc, ImageLockModeRead, PixelFormat32bppARGB, &data_) == Ok);
    }
    ~BitmapLock() {
        if (ok_) {
            bmp_->UnlockBits(&data_);
        }
    }
    BitmapLock(const BitmapLock&) = delete;
    BitmapLock& operator=(const BitmapLock&) = delete;

    bool ok() const { return ok_; }
    const uint8_t* row(int y) const {
        return static_cast<const uint8_t*>(data_.Scan0) + static_cast<std::ptrdiff_t>(y) * data_.Stride;
    }

private:
    Bitmap* bmp_;
    BitmapData data_{};
    bool ok_ = false;
};

int BlockDetector::maxChannelDiff(const unsigned char* a, const unsigned char* b) {
    const int db = std::abs(static_cast<int>(a[0]) - static_cast<int>(b[0]));
    const int dg = std::abs(static_cast<int>(a[1]) - static_cast<int>(b[1]));
    const int dr = std::abs(static_cast<int>(a[2]) - static_cast<int>(b[2]));
    return std::max(db, std::max(dg, dr));
}

std::unique_ptr<Bitmap> BlockDetector::scaleDown(Bitmap* bitmap, int origW, int origH, int& outW, int& outH) {
    // 等比例缩放到不超过 kMaxSampleSide，既能识别界面块又控制检测耗时在几十毫秒内。
    const double ratio = std::min(1.0, static_cast<double>(kMaxSampleSide) / std::max(origW, origH));
    outW = std::max(16, static_cast<int>(std::lround(origW * ratio)));
    outH = std::max(16, static_cast<int>(std::lround(origH * ratio)));

    if (outW == origW && outH == origH) {
        return nullptr;
    }
    auto scaled = std::make_unique<Bitmap>(outW, outH, PixelFormat32bppARGB);
    Graphics g(scaled.get());
    g.SetInterpolationMode(InterpolationModeBilinear);
    g.DrawImage(bitmap, 0, 0, outW, outH);
    return scaled;
}

BlockDetector::DetectParams BlockDetector::paramsFor(Sensitivity sensitivity) {
    switch (sensitivity) {
        case Sensitivity::Low:
            return DetectParams{24, 42, 6, 2, 28, 22, 320, 0.72, 26, 20, 220, 24, 20};
        case Sensitivity::High:
            return DetectParams{12, 18, 3, 1, 14, 12, 80, 0.55, 12, 10, 60, 12, 10};
        case Sensitivity::Medium:
        default:
            return DetectParams{16, 28, 4, 1, 20, 16, 180, 0.65, 18, 14, 120, 16, 14};
    }
}

bool BlockDetector::buildFeatureMaps(Bitmap* work, int w, int h, int quantStep, int edgeThreshold,
                                     std::vector<int>& quantized, std::vector<int>& edges) {
    BitmapLock lock(work, w, h);
    if (!lock.ok()) {
        return false;
    }

    const size_t pixelCount = static_cast<size_t>(w) * h;
    quantized.assign(pixelCount, 0);
    edges.assign(pixelCount, 0);

    // 1. 量化 RGB 用于纯色/渐变卡片或按钮连通域提取。
    const int buckets = (255 / quantStep) + 1;
    for (int y = 0; y < h; ++y) {
        const uint8_t* p = lock.row(y);
        for (int x = 0; x < w; ++x) {
            const int b = p[x * 4 + 0] / quantStep;
            const int g = p[x * 4 + 1] / quantStep;
            const int r = p[x * 4 + 2] / quantStep;
            quantized[static_cast<size_t>(y) * w + x] = (r * buckets * buckets) + (g * buckets) + b;
        }
    }

    // 2. 计算水平与垂直通道差，提取界面轮廓像素。
    for (int y = 0; y + 1 < h; ++y) {
        const uint8_t* cur = lock.row(y);
        const uint8_t* below = lock.row(y + 1);
        for (int x = 0; x + 1 < w; ++x) {
            const uint8_t* a = cur + x * 4;
            const uint8_t* right = cur + (x + 1) * 4;
            const uint8_t* down = below + x * 4;
            if (maxChannelDiff(a, right) > edgeThreshold || maxChannelDiff(a, down) > edgeThreshold) {
                edges[static_cast<size_t>(y) * w + x] = 1;
            }
        }
    }
    return true;
}

std::vector<int> BlockDetector::dilateMask(const std::vector<int>& mask, int w, int h, int radiusX, int radiusY) {
    const size_t pixelCount = static_cast<size_t>(w) * h;
    std::vector<int> horiz(pixelCount, 0);
    std::vector<int> out(pixelCount, 0);

    // 第一遍：水平方向膨胀
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int xStart = std::max(0, x - radiusX);
            const int xEnd = std::min(w - 1, x + radiusX);
            for (int kx = xStart; kx <= xEnd; ++kx) {
                if (mask[static_cast<size_t>(y) * w + kx] != 0) {
                    horiz[static_cast<size_t>(y) * w + x] = 1;
                    break;
                }
            }
        }
    }

    // 第二遍：垂直方向膨胀
    for (int y = 0; y < h; ++y) {
        const int yStart = std::max(0, y - radiusY);
        const int yEnd = std::min(h - 1, y + radiusY);
        for (int x = 0; x < w; ++x) {
            for (int ky = yStart; ky <= yEnd; ++ky) {
                if (horiz[static_cast<size_t>(ky) * w + x] != 0) {
                    out[static_cast<size_t>(y) * w + x] = 1;
                    break;
                }
            }
        }
    }
    return out;
}

std::vector<BlockDetector::ComponentBox> BlockDetector::findComponents(const std::vector<int>& labels, int w, int h,
                                                                       bool skipZero) {
    const int total = w * h;
    std::vector<uint8_t> seen(static_cast<size_t>(total), 0);
    std::vector<int> queue;
    std::vector<ComponentBox> boxes;

    for (int seed = 0; seed < total; ++seed) {
        if (seen[seed] || (skipZero && labels[seed] == 0)) {
            continue;
        }
        const int target = labels[seed];
        queue.clear();
        queue.push_back(seed);
        seen[seed] = 1;

        int minX = seed % w;
        int maxX = minX;
        int minY = seed / w;
        int maxY = minY;

        size_t head = 0;
        while (head < queue.size()) {
            const int cur = queue[head++];
            const int x = cur % w;
            const int y = cur / w;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);

            const int neighbors[4] = {
                x > 0 ? cur - 1 : -1,
                x + 1 < w ? cur + 1 : -1,
                y > 0 ? cur - w : -1,
                y + 1 < h ? cur + w : -1,
            };
            for (int i = 0; i < 4; ++i) {
                const int next = neighbors[i];
                if (next >= 0 && !seen[next] && labels[next] == target) {
                    seen[next] = 1;
                    queue.push_back(next);
                }
            }
        }
        boxes.push_back(ComponentBox{RectI(minX, minY, maxX + 1, maxY + 1), static_cast<int>(queue.size())});
    }
    return boxes;
}

RectI BlockDetector::mapToOriginal(const RectI& r, int sampleW, int sampleH, int origW, int origH) {
    const int x1 = clampInt(static_cast<int>(std::floor(static_cast<double>(r.x1) * origW / sampleW)), 0, origW);
    const int y1 = clampInt(static_cast<int>(std::floor(static_cast<double>(r.y1) * origH / sampleH)), 0, origH);
    const int x2 = clampInt(static_cast<int>(std::ceil(static_cast<double>(r.x2) * origW / sampleW)), 0, origW);
    const int y2 = clampInt(static_cast<int>(std::ceil(static_cast<double>(r.y2) * origH / sampleH)), 0, origH);
    return RectI(x1, y1, x2, y2);
}

bool BlockDetector::isValidCandidate(const RectI& mapped, int origW, int origH, int minOutW, int minOutH) {
    if (mapped.width() < minOutW || mapped.height() < minOutH) {
        return false;
    }
    // 过滤掉几乎覆盖整张图片的背景区域
    const long long maxArea = static_cast<long long>(origW) * origH * 92 / 100;
    return mapped.area() < maxArea;
}

bool BlockDetector::compareRectArea(const RectI& a, const RectI& b) {
    return a.area() < b.area();
}

std::vector<RectI> BlockDetector::deduplicateAndSort(std::vector<RectI>& candidates) {
    // 按面积升序排序并去除高重叠重复框，使点击优先选中最紧贴的控件。
    std::sort(candidates.begin(), candidates.end(), compareRectArea);

    std::vector<RectI> result;
    result.reserve(candidates.size());
    for (size_t i = 0; i < candidates.size(); ++i) {
        const RectI& c = candidates[i];
        bool dup = false;
        for (size_t j = 0; j < result.size(); ++j) {
            if (c.iou(result[j]) >= kDuplicateIoU) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            result.push_back(c);
        }
    }
    return result;
}

std::vector<RectI> BlockDetector::detect(Bitmap* bitmap, Sensitivity sensitivity) const {
    if (bitmap == nullptr) {
        return {};
    }
    const int origW = static_cast<int>(bitmap->GetWidth());
    const int origH = static_cast<int>(bitmap->GetHeight());
    if (origW < 16 || origH < 16) {
        return {};
    }

    const DetectParams params = paramsFor(sensitivity);
    int w = 0;
    int h = 0;
    std::unique_ptr<Bitmap> scaledHolder = scaleDown(bitmap, origW, origH, w, h);
    Bitmap* work = scaledHolder ? scaledHolder.get() : bitmap;

    std::vector<int> quantized;
    std::vector<int> edges;
    if (!buildFeatureMaps(work, w, h, params.quantStep, params.edgeThreshold, quantized, edges)) {
        return {};
    }

    // 3. 对边缘图做水平/垂直膨胀，使同一行文字或相邻控件聚合成块。
    const std::vector<int> dilated = dilateMask(edges, w, h, params.dilateX, params.dilateY);

    std::vector<RectI> candidates;
    const std::vector<ComponentBox> colorBoxes = findComponents(quantized, w, h, false);
    for (size_t i = 0; i < colorBoxes.size(); ++i) {
        const RectI& r = colorBoxes[i].box;
        const int count = colorBoxes[i].pixelCount;
        if (r.width() < params.minColorW || r.height() < params.minColorH || count < params.minColorPixels) {
            continue;
        }
        const double fill = static_cast<double>(count) / std::max(1LL, r.area());
        if (fill > params.minFill) {
            const RectI mapped = mapToOriginal(r, w, h, origW, origH);
            if (isValidCandidate(mapped, origW, origH, params.minOutW, params.minOutH)) {
                candidates.push_back(mapped);
            }
        }
    }

    const std::vector<ComponentBox> edgeBoxes = findComponents(dilated, w, h, true);
    for (size_t i = 0; i < edgeBoxes.size(); ++i) {
        const RectI& r = edgeBoxes[i].box;
        const int count = edgeBoxes[i].pixelCount;
        if (r.width() < params.minEdgeW || r.height() < params.minEdgeH || count < params.minEdgePixels) {
            continue;
        }
        const RectI mapped = mapToOriginal(r, w, h, origW, origH);
        if (isValidCandidate(mapped, origW, origH, params.minOutW, params.minOutH)) {
            candidates.push_back(mapped);
        }
    }

    return deduplicateAndSort(candidates);
}

const RectI* BlockDetector::hitSmallest(const std::vector<RectI>& blocks, PointI p) {
    const RectI* best = nullptr;
    for (size_t i = 0; i < blocks.size(); ++i) {
        if (blocks[i].contains(p)) {
            if (best == nullptr || blocks[i].area() < best->area()) {
                best = &blocks[i];
            }
        }
    }
    return best;
}

std::vector<int> BlockDetector::hitAll(const std::vector<RectI>& blocks, PointI p) {
    std::vector<int> out;
    for (size_t i = 0; i < blocks.size(); ++i) {
        if (blocks[i].contains(p)) {
            out.push_back(static_cast<int>(i));
        }
    }
    std::sort(out.begin(), out.end(), [&blocks](int a, int b) {
        const long long aa = blocks[static_cast<size_t>(a)].area();
        const long long bb = blocks[static_cast<size_t>(b)].area();
        return aa != bb ? aa < bb : a < b;
    });
    return out;
}

RectI BlockDetector::mergeRects(const std::vector<RectI>& rects) {
    bool found = false;
    RectI out;
    for (const RectI& r : rects) {
        if (r.isEmpty()) {
            continue;
        }
        if (!found) {
            out = r;
            found = true;
        } else {
            out.x1 = std::min(out.x1, r.x1);
            out.y1 = std::min(out.y1, r.y1);
            out.x2 = std::max(out.x2, r.x2);
            out.y2 = std::max(out.y2, r.y2);
        }
    }
    return found ? out : RectI();
}

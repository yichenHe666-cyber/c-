#include "BlockDetector.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

using namespace Gdiplus;

namespace {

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

template <typename Fn>
void findComponents(const std::vector<int>& labels, int w, int h, bool skipZero, Fn&& onComponent) {
    std::vector<uint8_t> seen(static_cast<size_t>(w) * h, 0);
    std::vector<int> queue(static_cast<size_t>(w) * h);
    for (int seed = 0; seed < w * h; ++seed) {
        if (seen[seed] || (skipZero && labels[seed] == 0)) {
            continue;
        }
        const int target = labels[seed];
        int head = 0;
        int tail = 1;
        queue[0] = seed;
        seen[seed] = 1;

        int minX = seed % w;
        int maxX = minX;
        int minY = seed / w;
        int maxY = minY;

        auto tryPush = [&](int idx) {
            if (!seen[idx] && labels[idx] == target) {
                seen[idx] = 1;
                queue[tail++] = idx;
            }
        };

        while (head < tail) {
            const int cur = queue[head++];
            const int x = cur % w;
            const int y = cur / w;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
            if (x > 0) tryPush(cur - 1);
            if (x + 1 < w) tryPush(cur + 1);
            if (y > 0) tryPush(cur - w);
            if (y + 1 < h) tryPush(cur + w);
        }
        onComponent(RectI{minX, minY, maxX + 1, maxY + 1}, tail);
    }
}

}  // namespace

std::vector<RectI> BlockDetector::detect(Bitmap* bitmap) const {
    if (bitmap == nullptr) {
        return {};
    }
    const int origW = static_cast<int>(bitmap->GetWidth());
    const int origH = static_cast<int>(bitmap->GetHeight());
    if (origW < 16 || origH < 16) {
        return {};
    }

    // 等比例缩放到不超过 kMaxSampleSide，既能识别界面块又控制检测耗时在几十毫秒内。
    const double ratio = std::min(1.0, static_cast<double>(kMaxSampleSide) / std::max(origW, origH));
    const int w = std::max(16, static_cast<int>(std::lround(origW * ratio)));
    const int h = std::max(16, static_cast<int>(std::lround(origH * ratio)));

    std::unique_ptr<Bitmap> scaledHolder;
    Bitmap* work = bitmap;
    if (w != origW || h != origH) {
        scaledHolder = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
        Graphics g(scaledHolder.get());
        g.SetInterpolationMode(InterpolationModeBilinear);
        g.DrawImage(bitmap, 0, 0, w, h);
        work = scaledHolder.get();
    }

    BitmapLock lock(work, w, h);
    if (!lock.ok()) {
        return {};
    }

    const size_t pixelCount = static_cast<size_t>(w) * h;
    std::vector<int> quantized(pixelCount);
    std::vector<int> edges(pixelCount, 0);

    // 1. 量化 RGB（每通道取高 4 位）用于纯色/渐变卡片或按钮连通域提取。
    for (int y = 0; y < h; ++y) {
        const uint8_t* p = lock.row(y);
        for (int x = 0; x < w; ++x) {
            const int b = p[x * 4 + 0] >> 4;
            const int g = p[x * 4 + 1] >> 4;
            const int r = p[x * 4 + 2] >> 4;
            quantized[static_cast<size_t>(y) * w + x] = (r << 8) | (g << 4) | b;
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
            const int dx = std::max({std::abs(int(a[0]) - right[0]), std::abs(int(a[1]) - right[1]),
                                     std::abs(int(a[2]) - right[2])});
            const int dy = std::max({std::abs(int(a[0]) - down[0]), std::abs(int(a[1]) - down[1]),
                                     std::abs(int(a[2]) - down[2])});
            if (dx > 28 || dy > 28) {
                edges[static_cast<size_t>(y) * w + x] = 1;
            }
        }
    }

    // 3. 使用二维前缀和快速对边缘图做横向 9x3 膨胀，使同一行文字或相邻控件聚合成块。
    std::vector<int> prefix(static_cast<size_t>(w + 1) * (h + 1), 0);
    for (int y = 0; y < h; ++y) {
        int rowSum = 0;
        for (int x = 0; x < w; ++x) {
            rowSum += edges[static_cast<size_t>(y) * w + x];
            prefix[static_cast<size_t>(y + 1) * (w + 1) + (x + 1)] =
                prefix[static_cast<size_t>(y) * (w + 1) + (x + 1)] + rowSum;
        }
    }
    std::vector<int> dilated(pixelCount, 0);
    for (int y = 0; y < h; ++y) {
        const int y0 = std::max(0, y - 1);
        const int y1 = std::min(h, y + 2);
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - 4);
            const int x1 = std::min(w, x + 5);
            const int sum = prefix[y1 * (w + 1) + x1] - prefix[y0 * (w + 1) + x1] - prefix[y1 * (w + 1) + x0] +
                            prefix[y0 * (w + 1) + x0];
            if (sum > 0) {
                dilated[static_cast<size_t>(y) * w + x] = 1;
            }
        }
    }

    std::vector<RectI> candidates;
    auto pushScaled = [&](const RectI& r) {
        const int x1 = std::clamp(static_cast<int>(std::floor(double(r.x1) * origW / w)), 0, origW);
        const int y1 = std::clamp(static_cast<int>(std::floor(double(r.y1) * origH / h)), 0, origH);
        const int x2 = std::clamp(static_cast<int>(std::ceil(double(r.x2) * origW / w)), 0, origW);
        const int y2 = std::clamp(static_cast<int>(std::ceil(double(r.y2) * origH / h)), 0, origH);
        RectI mapped{x1, y1, x2, y2};
        if (mapped.width() < 16 || mapped.height() < 14) {
            return;
        }
        // 过滤掉几乎覆盖整张图片的背景区域
        if (mapped.area() >= static_cast<long long>(origW) * origH * 92 / 100) {
            return;
        }
        candidates.push_back(mapped);
    };

    findComponents(quantized, w, h, false, [&](const RectI& r, int count) {
        if (r.width() < 20 || r.height() < 16 || count < 180) {
            return;
        }
        const double fill = static_cast<double>(count) / std::max(1LL, r.area());
        if (fill > 0.65) {
            pushScaled(r);
        }
    });

    findComponents(dilated, w, h, true, [&](const RectI& r, int count) {
        if (r.width() < 18 || r.height() < 14 || count < 120) {
            return;
        }
        pushScaled(r);
    });

    // 按面积升序排序并去除高重叠重复框，使点击优先选中最紧贴的控件。
    std::sort(candidates.begin(), candidates.end(),
              [](const RectI& a, const RectI& b) { return a.area() < b.area(); });

    std::vector<RectI> result;
    result.reserve(candidates.size());
    for (const auto& c : candidates) {
        bool dup = false;
        for (const auto& kept : result) {
            if (c.iou(kept) >= kDuplicateIoU) {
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

const RectI* BlockDetector::hitSmallest(const std::vector<RectI>& blocks, PointI p) {
    const RectI* best = nullptr;
    for (const auto& b : blocks) {
        if (b.contains(p)) {
            if (best == nullptr || b.area() < best->area()) {
                best = &b;
            }
        }
    }
    return best;
}

// 图像坐标几何类型。所有批注坐标都使用整数图像像素（与 EditHere 反馈格式一致）。
#pragma once

#include <algorithm>
#include <cstdlib>

struct PointI {
    int x = 0;
    int y = 0;
    bool operator==(const PointI& o) const { return x == o.x && y == o.y; }
    bool operator!=(const PointI& o) const { return !(*this == o); }
};

struct SizeI {
    int width = 0;
    int height = 0;
    bool isEmpty() const { return width <= 0 || height <= 0; }
};

struct RectI {
    int x1 = 0;
    int y1 = 0;
    int x2 = 0;
    int y2 = 0;

    static RectI fromPoints(PointI a, PointI b) {
        return RectI{std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
    }

    int width() const { return x2 - x1; }
    int height() const { return y2 - y1; }
    long long area() const { return isEmpty() ? 0 : static_cast<long long>(width()) * height(); }
    bool isEmpty() const { return x2 <= x1 || y2 <= y1; }
    PointI center() const { return PointI{(x1 + x2) / 2, (y1 + y2) / 2}; }

    bool contains(PointI p) const { return p.x >= x1 && p.x <= x2 && p.y >= y1 && p.y <= y2; }

    RectI translated(int dx, int dy) const { return RectI{x1 + dx, y1 + dy, x2 + dx, y2 + dy}; }

    RectI inflated(int d) const { return RectI{x1 - d, y1 - d, x2 + d, y2 + d}; }

    RectI intersected(const RectI& o) const {
        RectI r{std::max(x1, o.x1), std::max(y1, o.y1), std::min(x2, o.x2), std::min(y2, o.y2)};
        return r.isEmpty() ? RectI{} : r;
    }

    // 交并比，用于识别重复框选。
    double iou(const RectI& o) const {
        const long long inter = intersected(o).area();
        const long long uni = area() + o.area() - inter;
        return uni <= 0 ? 0.0 : static_cast<double>(inter) / static_cast<double>(uni);
    }

    bool operator==(const RectI& o) const { return x1 == o.x1 && y1 == o.y1 && x2 == o.x2 && y2 == o.y2; }
    bool operator!=(const RectI& o) const { return !(*this == o); }
};

// 把点限制到 [0, size) 范围内。
inline PointI clampPoint(PointI p, SizeI size) {
    return PointI{std::clamp(p.x, 0, std::max(0, size.width - 1)), std::clamp(p.y, 0, std::max(0, size.height - 1))};
}

// 平移矩形使其完整落在画布内（矩形比画布大时贴左上角并裁剪）。
inline RectI keepInside(RectI r, SizeI size) {
    const int w = std::min(r.width(), size.width);
    const int h = std::min(r.height(), size.height);
    const int x = std::clamp(r.x1, 0, size.width - w);
    const int y = std::clamp(r.y1, 0, size.height - h);
    return RectI{x, y, x + w, y + h};
}

inline RectI clampRect(RectI r, SizeI size) {
    return RectI{std::clamp(r.x1, 0, size.width), std::clamp(r.y1, 0, size.height), std::clamp(r.x2, 0, size.width),
                 std::clamp(r.y2, 0, size.height)};
}

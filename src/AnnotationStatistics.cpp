#include "AnnotationStatistics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "TextUtil.h"

AnnotationStatistics::AnnotationStatistics(const AnnotationDocument& doc) {
    std::vector<RectI> sources;
    size_t totalChars = 0;
    int commented = 0;
    for (size_t i = 0; i < doc.count(); ++i) {
        const Annotation* a = doc.at(i);
        switch (a->kind()) {
            case AnnotationKind::Point: ++points_; break;
            case AnnotationKind::Global: ++globals_; break;
            case AnnotationKind::Region: {
                ++regions_;
                const auto* r = static_cast<const RegionAnnotation*>(a);
                sources.push_back(r->source());
                if (r->isMoved()) {
                    ++moved_;
                    const double dx = r->target().center().x - r->source().center().x;
                    const double dy = r->target().center().y - r->source().center().y;
                    maxDisplacement_ = std::max(maxDisplacement_, std::sqrt(dx * dx + dy * dy));
                }
                break;
            }
        }
        if (a->hasComment()) {
            totalChars += text::trim(a->comment()).size();
            ++commented;
        } else {
            ++emptyComments_;
        }
    }
    avgCommentLength_ = commented > 0 ? static_cast<double>(totalChars) / commented : 0.0;
    if (doc.hasCanvas()) {
        const double canvasArea = static_cast<double>(doc.canvas().width) * doc.canvas().height;
        coverage_ = static_cast<double>(unionArea(sources)) / canvasArea;
    }
}

long long AnnotationStatistics::unionArea(const std::vector<RectI>& rects) {
    std::vector<int> xs;
    xs.reserve(rects.size() * 2);
    for (const auto& r : rects) {
        if (!r.isEmpty()) {
            xs.push_back(r.x1);
            xs.push_back(r.x2);
        }
    }
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());

    long long total = 0;
    std::vector<std::pair<int, int>> spans;
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
        const int left = xs[i];
        const int right = xs[i + 1];
        // 收集覆盖这一竖条的所有矩形在 y 方向上的区间，合并后求总长度。
        spans.clear();
        for (const auto& r : rects) {
            if (!r.isEmpty() && r.x1 <= left && r.x2 >= right) {
                spans.emplace_back(r.y1, r.y2);
            }
        }
        if (spans.empty()) {
            continue;
        }
        std::sort(spans.begin(), spans.end());
        long long covered = 0;
        int curStart = spans[0].first;
        int curEnd = spans[0].second;
        for (size_t k = 1; k < spans.size(); ++k) {
            if (spans[k].first > curEnd) {
                covered += curEnd - curStart;
                curStart = spans[k].first;
                curEnd = spans[k].second;
            } else {
                curEnd = std::max(curEnd, spans[k].second);
            }
        }
        covered += curEnd - curStart;
        total += covered * (right - left);
    }
    return total;
}

std::wstring AnnotationStatistics::format() const {
    wchar_t buf[512];
    std::swprintf(buf, sizeof(buf) / sizeof(buf[0]),
                  L"点批注 %d 条，框批注 %d 条（已移动 %d），全局意见 %d 条\r\n"
                  L"未填写意见 %d 条，平均意见长度 %.1f 字\r\n"
                  L"框选覆盖率 %.1f%%，最大位移 %.0f 像素",
                  points_, regions_, moved_, globals_, emptyComments_, avgCommentLength_, coverage_ * 100.0,
                  maxDisplacement_);
    return buf;
}

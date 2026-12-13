#include "AnnotationStatistics.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

#include "TextUtil.h"

AnnotationStatistics::AnnotationStatistics(const AnnotationDocument& doc) {
    std::vector<RectI> sources;
    size_t totalChars = 0;
    int commented = 0;

    for (size_t i = 0; i < doc.count(); ++i) {
        const Annotation* a = doc.at(i);
        if (a->kind() == AnnotationKind::Point) {
            ++points_;
        } else if (a->kind() == AnnotationKind::Global) {
            ++globals_;
        } else if (a->kind() == AnnotationKind::Region) {
            ++regions_;
            const auto* r = static_cast<const RegionAnnotation*>(a);
            sources.push_back(r->source());
        } else if (a->kind() == AnnotationKind::Arrow) {
            ++arrows_;
        } else if (a->kind() == AnnotationKind::Brush) {
            ++brushes_;
        } else if (a->kind() == AnnotationKind::Mosaic) {
            ++mosaics_;
        } else if (a->kind() == AnnotationKind::EmbeddedImage) {
            ++embeddedImages_;
        }

        if (a->isMoved()) {
            ++moved_;
            maxDisplacement_ = std::max(maxDisplacement_, a->displacement());
        }

        if (a->hasComment()) {
            totalChars += TextUtil::trim(a->comment()).size();
            ++commented;
        } else if (a->kind() != AnnotationKind::EmbeddedImage && a->kind() != AnnotationKind::Mosaic) {
            ++emptyComments_;
        }
    }

    avgCommentLength_ = commented > 0 ? static_cast<double>(totalChars) / commented : 0.0;
    if (doc.hasCanvas()) {
        const double canvasArea = static_cast<double>(doc.canvas().width) * doc.canvas().height;
        coverage_ = static_cast<double>(unionArea(sources)) / canvasArea;
    }
}

bool AnnotationStatistics::compareInterval(const Interval& a, const Interval& b) {
    if (a.start != b.start) {
        return a.start < b.start;
    }
    return a.end < b.end;
}

long long AnnotationStatistics::mergeIntervalsLength(std::vector<Interval>& spans) {
    if (spans.empty()) {
        return 0;
    }
    std::sort(spans.begin(), spans.end(), compareInterval);
    long long covered = 0;
    int curStart = spans[0].start;
    int curEnd = spans[0].end;
    for (size_t i = 1; i < spans.size(); ++i) {
        if (spans[i].start > curEnd) {
            covered += curEnd - curStart;
            curStart = spans[i].start;
            curEnd = spans[i].end;
        } else {
            curEnd = std::max(curEnd, spans[i].end);
        }
    }
    covered += curEnd - curStart;
    return covered;
}

long long AnnotationStatistics::unionArea(const std::vector<RectI>& rects) {
    std::vector<int> xs;
    xs.reserve(rects.size() * 2);
    for (size_t i = 0; i < rects.size(); ++i) {
        if (!rects[i].isEmpty()) {
            xs.push_back(rects[i].x1);
            xs.push_back(rects[i].x2);
        }
    }
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());

    long long total = 0;
    std::vector<Interval> spans;
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
        const int left = xs[i];
        const int right = xs[i + 1];
        spans.clear();
        for (size_t j = 0; j < rects.size(); ++j) {
            if (!rects[j].isEmpty() && rects[j].x1 <= left && rects[j].x2 >= right) {
                spans.push_back(Interval{rects[j].y1, rects[j].y2});
            }
        }
        total += mergeIntervalsLength(spans) * (right - left);
    }
    return total;
}

std::wstring AnnotationStatistics::format() const {
    std::wostringstream oss;
    oss << std::fixed;
    oss << L"点批注 " << points_ << L" 条，框批注 " << regions_ << L" 条（已移动 " << moved_
        << L"），全局意见 " << globals_ << L" 条";
    if (arrows_ > 0 || brushes_ > 0 || mosaics_ > 0 || embeddedImages_ > 0) {
        oss << L"\r\n箭头 " << arrows_ << L" 条，画笔 " << brushes_ << L" 条，马赛克 " << mosaics_
            << L" 处，贴图 " << embeddedImages_ << L" 张";
    }
    oss << L"\r\n未填写意见 " << emptyComments_ << L" 条，平均意见长度 " << std::setprecision(1) << avgCommentLength_
        << L" 字\r\n"
        << L"框选覆盖率 " << std::setprecision(1) << (coverage_ * 100.0) << L"%，最大位移 "
        << std::setprecision(0) << maxDisplacement_ << L" 像素";
    return oss.str();
}

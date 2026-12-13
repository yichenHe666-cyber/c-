// 批注统计报告：数量分布、意见长度、框选覆盖率（矩形并集面积）、最大位移等。
#pragma once

#include <string>
#include <vector>

#include "AnnotationDocument.h"

class AnnotationStatistics {
public:
    explicit AnnotationStatistics(const AnnotationDocument& doc);

    int pointCount() const { return points_; }
    int regionCount() const { return regions_; }
    int movedCount() const { return moved_; }
    int globalCount() const { return globals_; }
    int arrowCount() const { return arrows_; }
    int brushCount() const { return brushes_; }
    int mosaicCount() const { return mosaics_; }
    int embeddedImageCount() const { return embeddedImages_; }
    int emptyCommentCount() const { return emptyComments_; }
    double averageCommentLength() const { return avgCommentLength_; }
    // 所有框（源区域）的并集占画布面积的比例，重叠部分只算一次。
    double coverageRatio() const { return coverage_; }
    double maxDisplacement() const { return maxDisplacement_; }

    std::wstring format() const;

    // 矩形并集面积：坐标压缩 + 扫描线，O(n^2 log n)，n ≤ 1000 足够快。
    static long long unionArea(const std::vector<RectI>& rects);

private:
    struct Interval {
        int start;
        int end;
    };

    static bool compareInterval(const Interval& a, const Interval& b);
    static long long mergeIntervalsLength(std::vector<Interval>& spans);

    int points_ = 0;
    int regions_ = 0;
    int moved_ = 0;
    int globals_ = 0;
    int arrows_ = 0;
    int brushes_ = 0;
    int mosaics_ = 0;
    int embeddedImages_ = 0;
    int emptyComments_ = 0;
    double avgCommentLength_ = 0.0;
    double coverage_ = 0.0;
    double maxDisplacement_ = 0.0;
};

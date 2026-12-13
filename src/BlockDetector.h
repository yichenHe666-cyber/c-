// 智能选块检测器：直接读取截图像素，通过颜色连通域与梯度边缘检测自动识别界面区块。
// 完全基于 C++ 与 GDI+ LockBits 像素数据自行实现，不依赖外部视觉库。
#pragma once

#include <memory>
#include <vector>

#include "Geometry.h"
#include "Win32Common.h"

class BlockDetector {
public:
    enum class Sensitivity { Low, Medium, High };

    static constexpr int kMaxSampleSide = 960;
    static constexpr double kDuplicateIoU = 0.72;

    // 扫描图片，返回按面积升序排列的候选界面区块（图像像素坐标）。
    std::vector<RectI> detect(Gdiplus::Bitmap* bitmap, Sensitivity sensitivity = Sensitivity::Medium) const;

    // 返回包含点 p 的最小候选区块；若无命中则返回 nullptr。
    static const RectI* hitSmallest(const std::vector<RectI>& blocks, PointI p);
    // 返回包含点 p 的全部候选区块索引（按面积从小到大排序，用于滚轮切换嵌套层级）。
    static std::vector<int> hitAll(const std::vector<RectI>& blocks, PointI p);
    // 计算多个候选框的外接合并矩形（用于 Shift 多选合并）。
    static RectI mergeRects(const std::vector<RectI>& rects);

private:
    struct DetectParams {
        int quantStep;
        int edgeThreshold;
        int dilateX;
        int dilateY;
        int minColorW;
        int minColorH;
        int minColorPixels;
        double minFill;
        int minEdgeW;
        int minEdgeH;
        int minEdgePixels;
        int minOutW;
        int minOutH;
    };

    struct ComponentBox {
        RectI box;
        int pixelCount;
    };

    static DetectParams paramsFor(Sensitivity sensitivity);
    static std::unique_ptr<Gdiplus::Bitmap> scaleDown(Gdiplus::Bitmap* bitmap, int origW, int origH,
                                                      int& outW, int& outH);
    static bool buildFeatureMaps(Gdiplus::Bitmap* work, int w, int h, int quantStep, int edgeThreshold,
                                 std::vector<int>& quantized, std::vector<int>& edges);
    static std::vector<int> dilateMask(const std::vector<int>& mask, int w, int h, int radiusX, int radiusY);
    static std::vector<ComponentBox> findComponents(const std::vector<int>& labels, int w, int h, bool skipZero);
    static RectI mapToOriginal(const RectI& r, int sampleW, int sampleH, int origW, int origH);
    static bool isValidCandidate(const RectI& mapped, int origW, int origH, int minOutW, int minOutH);
    static std::vector<RectI> deduplicateAndSort(std::vector<RectI>& candidates);
    static bool compareRectArea(const RectI& a, const RectI& b);
    static int maxChannelDiff(const unsigned char* a, const unsigned char* b);
};

// 智能选块检测器：直接读取截图像素，通过颜色连通域与梯度边缘检测自动识别界面区块。
// 完全基于 C++ 与 GDI+ LockBits 像素数据自行实现，不依赖外部视觉库。
#pragma once

#include <vector>

#include "Geometry.h"
#include "Win32Common.h"

class BlockDetector {
public:
    static constexpr int kMaxSampleSide = 960;
    static constexpr double kDuplicateIoU = 0.72;

    // 扫描图片，返回按面积升序排列的候选界面区块（图像像素坐标）。
    std::vector<RectI> detect(Gdiplus::Bitmap* bitmap) const;

    // 返回包含点 p 的最小候选区块；若无命中则返回 nullptr。
    static const RectI* hitSmallest(const std::vector<RectI>& blocks, PointI p);
};

// 交互式屏幕区域截图：捕获虚拟桌面，弹出置顶全屏遮罩供拖拽选区。
#pragma once

#include <memory>

#include "Win32Common.h"

class ScreenCapture {
public:
    // 弹出全屏选区遮罩，返回裁剪后的位图；用户按 Esc 或右键取消时返回 nullptr。
    static std::unique_ptr<Gdiplus::Bitmap> captureRegion(HWND owner);
};

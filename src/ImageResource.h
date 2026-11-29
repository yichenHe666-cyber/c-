// 画布图片资源：负责加载图片、生成内置示例界面图、保存 PNG。
// 封装 GDI+ Bitmap 的生命周期，其他类只拿到只读指针。
#pragma once

#include <memory>
#include <string>

#include "Geometry.h"
#include "Win32Common.h"

class AnnotationDocument;

class ImageResource {
public:
    // 从文件加载（PNG/JPG/BMP/GIF），复制到内存中，避免锁定源文件。失败抛出 std::runtime_error。
    void loadFromFile(const std::wstring& path);
    // 从系统剪贴板读取图片（支持截图后直接 Ctrl+V 粘贴）。
    void loadFromClipboard(HWND owner);
    // 生成一张模拟网页界面的示例图，没有图片时也能演示全部功能。
    void createSample(SizeI size);
    void savePng(const std::wstring& path) const;
    // 将原图与全部批注（含大爆炸效果）合成为一张 1:1 预览图并保存为 PNG。
    void saveAnnotatedPreviewPng(const std::wstring& path, const AnnotationDocument& doc) const;

    bool isLoaded() const { return bitmap_ != nullptr; }
    SizeI size() const;
    Gdiplus::Bitmap* bitmap() const { return bitmap_.get(); }

private:
    static std::unique_ptr<Gdiplus::Bitmap> cloneBitmap(Gdiplus::Bitmap* source, const char* sizeErr,
                                                        const char* memErr);
    static void saveBitmapAsPng(Gdiplus::Bitmap* bmp, const std::wstring& path, const char* errPrefix);
    static bool findEncoder(const wchar_t* mimeType, CLSID& out);

    std::unique_ptr<Gdiplus::Bitmap> bitmap_;
};

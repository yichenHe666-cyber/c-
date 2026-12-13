// 画布图片资源：负责加载图片、生成内置示例界面图、保存 PNG。
// 封装 GDI+ Bitmap 的生命周期，其他类只拿到只读指针。
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Geometry.h"
#include "Win32Common.h"

class AnnotationDocument;

class ImageResource {
public:
    static constexpr uint64_t kMaxFileBytes = 48ULL * 1024ULL * 1024ULL;  // 48 MiB
    static constexpr uint64_t kMaxPixels = 32000000ULL;                   // 3200 万像素
    static constexpr int kMaxSide = 32767;

    // 校验格式与硬限额后加载文件为内存位图（供主画布与贴图复用，不锁定源文件）。
    static std::shared_ptr<Gdiplus::Bitmap> loadBitmapFromFile(const std::wstring& path);
    // 将位图编码为无损 PNG 字节（用于剪贴板无损复制与保存）。
    static std::vector<uint8_t> encodePngBytes(Gdiplus::Bitmap* bmp);

    // 从文件加载（PNG/JPG/BMP/GIF/TIFF），复制到内存中，避免锁定源文件。失败抛出 std::runtime_error。
    void loadFromFile(const std::wstring& path);
    // 从编码图片字节流（PNG/JPG/BMP/GIF）加载，便于解析剪贴板 PNG 或内存数据。
    void loadFromEncodedBytes(const void* data, size_t size);
    // 从 DIB（CF_DIB / CF_DIBV5）字节加载，保留 32 位透明通道并兼容全 0 Alpha 的旧式 DIB。
    void loadFromDibBytes(const void* data, size_t size);
    // 从系统剪贴板读取图片（依次尝试 PNG、CF_DIBV5、CF_DIB、CF_HDROP、CF_BITMAP）。
    void loadFromClipboard(HWND owner);
    // 直接从内存 Bitmap 加载（用于区域截图等内存图像）。
    void loadFromBitmap(std::unique_ptr<Gdiplus::Bitmap> source);
    // 生成一张模拟网页界面的示例图，没有图片时也能演示全部功能。
    void createSample(SizeI size);
    void savePng(const std::wstring& path) const;
    // 若文档包含马赛克打码区域，则将马赛克烧录进导出的原图副本（不含批注框/徽章）。
    void saveRedactedPng(const std::wstring& path, const AnnotationDocument& doc) const;
    // 将原图与全部批注（含大爆炸与贴图）合成为一张 1:1 内存位图（供预览导出与剪贴板复制复用）。
    std::unique_ptr<Gdiplus::Bitmap> renderAnnotatedBitmap(const AnnotationDocument& doc) const;
    // 将原图与全部批注（含大爆炸效果）合成为一张 1:1 预览图并保存为 PNG。
    void saveAnnotatedPreviewPng(const std::wstring& path, const AnnotationDocument& doc) const;

    bool isLoaded() const { return bitmap_ != nullptr; }
    SizeI size() const;
    Gdiplus::Bitmap* bitmap() const { return bitmap_.get(); }
    uint64_t revision() const { return revision_; }

private:
    static std::unique_ptr<Gdiplus::Bitmap> cloneBitmap(Gdiplus::Bitmap* source, const char* sizeErr,
                                                        const char* memErr);
    static void saveBitmapAsPng(Gdiplus::Bitmap* bmp, const std::wstring& path, const char* errPrefix);
    static bool findEncoder(const wchar_t* mimeType, CLSID& out);

    std::unique_ptr<Gdiplus::Bitmap> bitmap_;
    uint64_t revision_ = 0;
};

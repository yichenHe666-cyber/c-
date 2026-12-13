#include "ImageResource.h"

#include <objbase.h>
#include <shellapi.h>

#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "AnnotationDocument.h"
#include "TextUtil.h"

using namespace Gdiplus;

namespace {

BYTE extractMaskedChannel(DWORD pixel, DWORD mask) {
    if (mask == 0) {
        return 0;
    }
    const unsigned shift = static_cast<unsigned>(std::countr_zero(mask));
    const DWORD maxVal = mask >> shift;
    const DWORD val = (pixel & mask) >> shift;
    if (maxVal == 255u) {
        return static_cast<BYTE>(val);
    }
    return static_cast<BYTE>((static_cast<uint64_t>(val) * 255u + maxVal / 2u) / maxVal);
}

class ComPtrStream {
public:
    explicit ComPtrStream(IStream* stream) : stream_(stream) {}
    ~ComPtrStream() {
        if (stream_ != nullptr) {
            stream_->Release();
        }
    }
    ComPtrStream(const ComPtrStream&) = delete;
    ComPtrStream& operator=(const ComPtrStream&) = delete;

    IStream* get() const { return stream_; }

private:
    IStream* stream_ = nullptr;
};

bool hasKnownImageSignature(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        return false;
    }
    unsigned char hdr[12]{};
    in.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
    const std::streamsize n = in.gcount();
    if (n < 4) {
        return false;
    }
    if (n >= 8 && hdr[0] == 0x89 && hdr[1] == 'P' && hdr[2] == 'N' && hdr[3] == 'G') return true;
    if (hdr[0] == 0xFF && hdr[1] == 0xD8 && hdr[2] == 0xFF) return true;  // JPEG
    if (hdr[0] == 'B' && hdr[1] == 'M') return true;                      // BMP
    if (n >= 6 && hdr[0] == 'G' && hdr[1] == 'I' && hdr[2] == 'F' && hdr[3] == '8') return true;
    if ((hdr[0] == 'I' && hdr[1] == 'I' && hdr[2] == 42 && hdr[3] == 0) ||
        (hdr[0] == 'M' && hdr[1] == 'M' && hdr[2] == 0 && hdr[3] == 42)) return true;  // TIFF
    return false;
}

void applyExifOrientation(Bitmap* source) {
    constexpr PROPID kOrientationTag = 0x0112;
    const UINT propSize = source->GetPropertyItemSize(kOrientationTag);
    if (propSize < sizeof(PropertyItem) + sizeof(uint16_t)) {
        return;
    }
    std::vector<BYTE> buf(propSize);
    auto* item = reinterpret_cast<PropertyItem*>(buf.data());
    if (source->GetPropertyItem(kOrientationTag, propSize, item) != Ok || item->value == nullptr || item->length < 2) {
        return;
    }
    uint16_t orient = 1;
    std::memcpy(&orient, item->value, sizeof(orient));
    switch (orient) {
        case 2: source->RotateFlip(RotateNoneFlipX); break;
        case 3: source->RotateFlip(Rotate180FlipNone); break;
        case 4: source->RotateFlip(RotateNoneFlipY); break;
        case 5: source->RotateFlip(Rotate90FlipX); break;
        case 6: source->RotateFlip(Rotate90FlipNone); break;
        case 7: source->RotateFlip(Rotate270FlipX); break;
        case 8: source->RotateFlip(Rotate270FlipNone); break;
        default: break;
    }
}

}  // namespace

// RAII 封装系统剪贴板开关，防止提前返回或异常导致剪贴板未关闭。
class ClipboardGuard {
public:
    explicit ClipboardGuard(HWND owner) : opened_(OpenClipboard(owner) != FALSE) {}
    ~ClipboardGuard() {
        if (opened_) {
            CloseClipboard();
        }
    }
    ClipboardGuard(const ClipboardGuard&) = delete;
    ClipboardGuard& operator=(const ClipboardGuard&) = delete;

    bool isOpen() const { return opened_; }

private:
    bool opened_ = false;
};

SizeI ImageResource::size() const {
    if (!bitmap_) {
        return SizeI();
    }
    return SizeI(static_cast<int>(bitmap_->GetWidth()), static_cast<int>(bitmap_->GetHeight()));
}

std::unique_ptr<Bitmap> ImageResource::cloneBitmap(Bitmap* source, const char* sizeErr, const char* memErr) {
    const UINT w = source->GetWidth();
    const UINT h = source->GetHeight();
    if (w == 0 || h == 0 || w > static_cast<UINT>(kMaxSide) || h > static_cast<UINT>(kMaxSide) ||
        static_cast<uint64_t>(w) * h > kMaxPixels) {
        throw std::runtime_error(sizeErr);
    }
    auto copy = std::make_unique<Bitmap>(static_cast<INT>(w), static_cast<INT>(h), PixelFormat32bppPARGB);
    if (copy->GetLastStatus() != Ok) {
        throw std::runtime_error(memErr);
    }
    Graphics g(copy.get());
    g.DrawImage(source, 0, 0, static_cast<INT>(w), static_cast<INT>(h));
    return copy;
}

std::shared_ptr<Bitmap> ImageResource::loadBitmapFromFile(const std::wstring& path) {
    std::error_code ec;
    const auto fsPath = std::filesystem::path(path);
    if (!std::filesystem::exists(fsPath, ec) || !std::filesystem::is_regular_file(fsPath, ec)) {
        throw std::runtime_error("无法读取图片：文件不存在");
    }
    const uint64_t bytes = std::filesystem::file_size(fsPath, ec);
    if (!ec && bytes > kMaxFileBytes) {
        throw std::runtime_error("图片文件体积超出上限（最大 48 MiB）");
    }
    if (!hasKnownImageSignature(path)) {
        throw std::runtime_error("未知或不支持的图片格式（支持 PNG / JPG / BMP / GIF / TIFF）");
    }
    std::unique_ptr<Bitmap> source(Bitmap::FromFile(path.c_str()));
    if (!source || source->GetLastStatus() != Ok) {
        throw std::runtime_error("无法读取图片：文件已损坏或解码失败");
    }
    applyExifOrientation(source.get());
    auto cloned = cloneBitmap(source.get(), "图片尺寸超出限制（单边 <= 32767 且总像素 <= 3200 万）",
                              "内存不足，无法打开该图片");
    return std::shared_ptr<Bitmap>(std::move(cloned));
}

void ImageResource::loadFromFile(const std::wstring& path) {
    auto shared = loadBitmapFromFile(path);
    bitmap_ = cloneBitmap(shared.get(), "图片尺寸超出限制（单边 <= 32767 且总像素 <= 3200 万）",
                          "内存不足，无法打开该图片");
    ++revision_;
}

void ImageResource::loadFromBitmap(std::unique_ptr<Bitmap> source) {
    if (!source || source->GetLastStatus() != Ok) {
        throw std::runtime_error("无效的内存位图");
    }
    bitmap_ = cloneBitmap(source.get(), "图片尺寸超出支持范围（边长 1~32767 像素）", "内存不足，无法载入该图片");
    ++revision_;
}

void ImageResource::loadFromEncodedBytes(const void* data, size_t size) {
    if (data == nullptr || size == 0) {
        throw std::runtime_error("图片字节数据为空");
    }
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (mem == nullptr) {
        throw std::runtime_error("内存不足，无法解析图片字节流");
    }
    void* dst = GlobalLock(mem);
    if (dst == nullptr) {
        GlobalFree(mem);
        throw std::runtime_error("无法锁定内存流");
    }
    std::memcpy(dst, data, size);
    GlobalUnlock(mem);

    IStream* rawStream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &rawStream)) || rawStream == nullptr) {
        GlobalFree(mem);
        throw std::runtime_error("无法创建内存图片流");
    }
    ComPtrStream stream(rawStream);
    std::unique_ptr<Bitmap> source(Bitmap::FromStream(stream.get()));
    if (!source || source->GetLastStatus() != Ok) {
        throw std::runtime_error("无法解码内存图片数据");
    }
    bitmap_ = cloneBitmap(source.get(), "图片尺寸超出支持范围（边长 1~32767 像素）", "内存不足，无法打开该图片");
    ++revision_;
}

void ImageResource::loadFromDibBytes(const void* data, size_t size) {
    if (data == nullptr || size < sizeof(BITMAPINFOHEADER)) {
        throw std::runtime_error("DIB 数据长度无效");
    }
    BITMAPINFOHEADER bih{};
    std::memcpy(&bih, data, sizeof(bih));
    if (bih.biSize < sizeof(BITMAPINFOHEADER) || bih.biSize > size) {
        throw std::runtime_error("DIB 头信息无效");
    }
    if (bih.biWidth <= 0 || bih.biHeight == 0 || bih.biWidth > 32767 || std::abs(bih.biHeight) > 32767) {
        throw std::runtime_error("DIB 图片尺寸超出支持范围");
    }

    const int width = bih.biWidth;
    const int height = std::abs(bih.biHeight);
    const bool topDown = bih.biHeight < 0;
    const auto* bytes = static_cast<const BYTE*>(data);

    if (bih.biBitCount == 32 && (bih.biCompression == BI_RGB || bih.biCompression == BI_BITFIELDS)) {
        DWORD rMask = 0x00FF0000u;
        DWORD gMask = 0x0000FF00u;
        DWORD bMask = 0x000000FFu;
        DWORD aMask = 0xFF000000u;
        size_t maskBytes = 0;

        if (bih.biCompression == BI_BITFIELDS) {
            if (bih.biSize >= sizeof(BITMAPV4HEADER)) {
                BITMAPV4HEADER v4{};
                std::memcpy(&v4, data, sizeof(v4));
                rMask = v4.bV4RedMask;
                gMask = v4.bV4GreenMask;
                bMask = v4.bV4BlueMask;
                aMask = v4.bV4AlphaMask;
            } else {
                if (size < static_cast<size_t>(bih.biSize) + 12) {
                    throw std::runtime_error("DIB 掩码数据不完整");
                }
                DWORD masks[3]{};
                std::memcpy(masks, bytes + bih.biSize, sizeof(masks));
                rMask = masks[0];
                gMask = masks[1];
                bMask = masks[2];
                aMask = 0;
                maskBytes = 12;
            }
        }

        const size_t paletteBytes = static_cast<size_t>(bih.biClrUsed) * 4u;
        const size_t pixelOffset = static_cast<size_t>(bih.biSize) + maskBytes + paletteBytes;
        const size_t rowBytes = static_cast<size_t>(width) * 4u;
        if (pixelOffset > size || (size - pixelOffset) / rowBytes < static_cast<size_t>(height)) {
            throw std::runtime_error("DIB 像素数据不完整");
        }

        auto argb = std::make_unique<Bitmap>(width, height, PixelFormat32bppARGB);
        if (argb->GetLastStatus() != Ok) {
            throw std::runtime_error("内存不足，无法创建 DIB 位图");
        }
        BitmapData bd{};
        const Rect lockRect(0, 0, width, height);
        if (argb->LockBits(&lockRect, ImageLockModeWrite, PixelFormat32bppARGB, &bd) != Ok) {
            throw std::runtime_error("无法锁定目标位图缓冲区");
        }

        bool anyNonZeroAlpha = false;
        const BYTE* srcBase = bytes + pixelOffset;
        auto* dstBase = static_cast<BYTE*>(bd.Scan0);
        for (int y = 0; y < height; ++y) {
            const int srcY = topDown ? y : (height - 1 - y);
            const BYTE* srcRow = srcBase + static_cast<size_t>(srcY) * rowBytes;
            auto* dstRow = reinterpret_cast<DWORD*>(dstBase + static_cast<size_t>(y) * static_cast<size_t>(bd.Stride));
            for (int x = 0; x < width; ++x) {
                DWORD px = 0;
                std::memcpy(&px, srcRow + static_cast<size_t>(x) * 4u, sizeof(px));
                const BYTE r = extractMaskedChannel(px, rMask);
                const BYTE g = extractMaskedChannel(px, gMask);
                const BYTE b = extractMaskedChannel(px, bMask);
                const BYTE a = (aMask != 0) ? extractMaskedChannel(px, aMask) : 0;
                if (a != 0) {
                    anyNonZeroAlpha = true;
                }
                dstRow[x] = (static_cast<DWORD>(a) << 24) | (static_cast<DWORD>(r) << 16) |
                            (static_cast<DWORD>(g) << 8) | static_cast<DWORD>(b);
            }
        }
        if (!anyNonZeroAlpha) {
            for (int y = 0; y < height; ++y) {
                auto* dstRow =
                    reinterpret_cast<DWORD*>(dstBase + static_cast<size_t>(y) * static_cast<size_t>(bd.Stride));
                for (int x = 0; x < width; ++x) {
                    dstRow[x] |= 0xFF000000u;
                }
            }
        }
        argb->UnlockBits(&bd);
        bitmap_ = cloneBitmap(argb.get(), "DIB 图片尺寸超出支持范围", "内存不足，无法粘贴该图片");
        ++revision_;
        return;
    }

    const size_t maskBytes =
        (bih.biSize == sizeof(BITMAPINFOHEADER) && bih.biCompression == BI_BITFIELDS) ? 12u : 0u;
    DWORD clrUsed = bih.biClrUsed;
    if (clrUsed == 0 && bih.biBitCount <= 8) {
        clrUsed = (1u << bih.biBitCount);
    }
    const size_t offBits = sizeof(BITMAPFILEHEADER) + static_cast<size_t>(bih.biSize) + maskBytes +
                           static_cast<size_t>(clrUsed) * 4u;
    const size_t totalSize = sizeof(BITMAPFILEHEADER) + size;
    if (offBits > totalSize) {
        throw std::runtime_error("DIB 调色板数据不完整");
    }

    BITMAPFILEHEADER bfh{};
    bfh.bfType = 0x4D42;
    bfh.bfSize = static_cast<DWORD>(totalSize);
    bfh.bfOffBits = static_cast<DWORD>(offBits);

    std::vector<BYTE> bmpBytes(totalSize);
    std::memcpy(bmpBytes.data(), &bfh, sizeof(bfh));
    std::memcpy(bmpBytes.data() + sizeof(bfh), data, size);
    loadFromEncodedBytes(bmpBytes.data(), bmpBytes.size());
}

void ImageResource::loadFromClipboard(HWND owner) {
    std::wstring droppedFile;
    {
        ClipboardGuard guard(owner);
        if (!guard.isOpen()) {
            throw std::runtime_error("无法打开系统剪贴板");
        }

        const UINT pngFmt = RegisterClipboardFormatW(L"PNG");
        const auto tryGlobalFormat = [&](UINT fmt, auto fn) -> bool {
            if (fmt == 0 || !IsClipboardFormatAvailable(fmt)) {
                return false;
            }
            HANDLE hMem = GetClipboardData(fmt);
            if (hMem == nullptr) {
                return false;
            }
            const SIZE_T bytes = GlobalSize(hMem);
            const void* ptr = GlobalLock(hMem);
            if (ptr == nullptr || bytes == 0) {
                if (ptr != nullptr) {
                    GlobalUnlock(hMem);
                }
                return false;
            }
            bool ok = false;
            try {
                fn(ptr, static_cast<size_t>(bytes));
                ok = true;
            } catch (...) {
                ok = false;
            }
            GlobalUnlock(hMem);
            return ok;
        };

        if (tryGlobalFormat(pngFmt, [&](const void* p, size_t n) { loadFromEncodedBytes(p, n); })) {
            return;
        }
        if (tryGlobalFormat(CF_DIBV5, [&](const void* p, size_t n) { loadFromDibBytes(p, n); })) {
            return;
        }
        if (tryGlobalFormat(CF_DIB, [&](const void* p, size_t n) { loadFromDibBytes(p, n); })) {
            return;
        }

        if (IsClipboardFormatAvailable(CF_HDROP)) {
            if (HANDLE hDrop = GetClipboardData(CF_HDROP)) {
                auto drop = static_cast<HDROP>(hDrop);
                const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    const UINT len = DragQueryFileW(drop, i, nullptr, 0);
                    if (len == 0) {
                        continue;
                    }
                    std::wstring candidate(len, L'\0');
                    DragQueryFileW(drop, i, candidate.data(), len + 1);
                    const std::wstring ext = FileUtil::extensionOf(candidate);
                    if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" || ext == L".gif" ||
                        ext == L".tif" || ext == L".tiff") {
                        droppedFile = std::move(candidate);
                        break;
                    }
                }
            }
        }

        if (droppedFile.empty()) {
            HANDLE hBmp = GetClipboardData(CF_BITMAP);
            if (hBmp == nullptr) {
                throw std::runtime_error("剪贴板中没有图片");
            }
            std::unique_ptr<Bitmap> source(Bitmap::FromHBITMAP(static_cast<HBITMAP>(hBmp), nullptr));
            if (!source || source->GetLastStatus() != Ok) {
                throw std::runtime_error("无法解析剪贴板图片");
            }
            bitmap_ = cloneBitmap(source.get(), "剪贴板图片尺寸超出支持范围", "内存不足，无法粘贴该图片");
            ++revision_;
            return;
        }
    }

    try {
        loadFromFile(droppedFile);
    } catch (...) {
        // 剪贴板文件导入失败时安全回退到原生 CF_BITMAP（与官方 0.14.11 行为一致）
        ClipboardGuard fallbackGuard(owner);
        if (fallbackGuard.isOpen()) {
            if (HANDLE hBmp = GetClipboardData(CF_BITMAP)) {
                std::unique_ptr<Bitmap> source(Bitmap::FromHBITMAP(static_cast<HBITMAP>(hBmp), nullptr));
                if (source && source->GetLastStatus() == Ok) {
                    bitmap_ = cloneBitmap(source.get(), "剪贴板图片尺寸超出支持范围", "内存不足，无法粘贴该图片");
                    ++revision_;
                    return;
                }
            }
        }
        throw;
    }
}

void ImageResource::createSample(SizeI size) {
    auto bmp = std::make_unique<Bitmap>(size.width, size.height, PixelFormat32bppPARGB);
    Graphics g(bmp.get());
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.Clear(Color(255, 246, 247, 251));

    const REAL W = static_cast<REAL>(size.width);
    const REAL H = static_cast<REAL>(size.height);
    FontFamily family(L"Microsoft YaHei");
    Font titleFont(&family, 20.0f, FontStyleBold, UnitPixel);
    Font bodyFont(&family, 14.0f, FontStyleRegular, UnitPixel);
    Font bigFont(&family, 30.0f, FontStyleBold, UnitPixel);
    SolidBrush dark(Color(255, 31, 41, 55));
    SolidBrush gray(Color(255, 107, 114, 128));
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush blue(Color(255, 37, 99, 235));
    SolidBrush line(Color(255, 229, 231, 235));

    // 顶部导航栏
    g.FillRectangle(&white, 0.0f, 0.0f, W, 64.0f);
    g.FillRectangle(&line, 0.0f, 64.0f, W, 1.0f);
    g.FillEllipse(&blue, 24.0f, 16.0f, 32.0f, 32.0f);
    g.DrawString(L"示例商城", -1, &titleFont, PointF(68.0f, 19.0f), &dark);
    const wchar_t* nav[] = {L"首页", L"分类", L"购物车", L"我的"};
    for (int i = 0; i < 4; ++i) {
        g.DrawString(nav[i], -1, &bodyFont, PointF(W - 360.0f + i * 80.0f, 23.0f), &gray);
    }

    // 左侧边栏
    g.FillRectangle(&white, 0.0f, 65.0f, 200.0f, H - 65.0f);
    const wchar_t* menu[] = {L"全部商品", L"手机数码", L"家用电器", L"服饰鞋包", L"图书音像", L"运动户外"};
    for (int i = 0; i < 6; ++i) {
        if (i == 0) {
            SolidBrush active(Color(255, 239, 246, 255));
            g.FillRectangle(&active, 0.0f, 90.0f + i * 44.0f, 200.0f, 40.0f);
        }
        g.DrawString(menu[i], -1, &bodyFont, PointF(32.0f, 100.0f + i * 44.0f), i == 0 ? &blue : &dark);
    }

    // 横幅
    LinearGradientBrush banner(PointF(220.0f, 0.0f), PointF(W - 20.0f, 0.0f), Color(255, 59, 130, 246),
                               Color(255, 147, 51, 234));
    g.FillRectangle(&banner, 220.0f, 85.0f, W - 240.0f, 160.0f);
    g.DrawString(L"双十一大促 · 全场满 300 减 50", -1, &bigFont, PointF(250.0f, 125.0f), &white);
    g.DrawString(L"活动时间：11 月 1 日 - 11 月 11 日", -1, &bodyFont, PointF(252.0f, 180.0f), &white);

    // 商品卡片
    const int cols = 4;
    const REAL cardW = (W - 240.0f - (cols - 1) * 20.0f) / cols;
    const REAL cardH = 230.0f;
    for (int i = 0; i < 8; ++i) {
        const REAL x = 220.0f + (i % cols) * (cardW + 20.0f);
        const REAL y = 270.0f + (i / cols) * (cardH + 20.0f);
        if (y + cardH > H) {
            break;
        }
        g.FillRectangle(&white, x, y, cardW, cardH);
        SolidBrush pic(Color(255, 220 - i * 10, 230 - i * 5, 245));
        g.FillRectangle(&pic, x + 12, y + 12, cardW - 24, 120.0f);
        const std::wstring name = L"热销商品 " + std::to_wstring(i + 1);
        g.DrawString(name.c_str(), -1, &bodyFont, PointF(x + 12, y + 144), &dark);
        const std::wstring price = L"¥ " + std::to_wstring(99 + i * 50);
        g.DrawString(price.c_str(), -1, &titleFont, PointF(x + 12, y + 168), &blue);
        g.FillRectangle(&blue, x + cardW - 84, y + 186, 72.0f, 30.0f);
        g.DrawString(L"购买", -1, &bodyFont, PointF(x + cardW - 64, y + 192), &white);
    }
    bitmap_ = std::move(bmp);
    ++revision_;
}

bool ImageResource::findEncoder(const wchar_t* mimeType, CLSID& out) {
    UINT count = 0;
    UINT bytes = 0;
    if (GetImageEncodersSize(&count, &bytes) != Ok || bytes == 0) {
        return false;
    }
    std::vector<BYTE> buffer(bytes);
    auto* codecs = reinterpret_cast<ImageCodecInfo*>(buffer.data());
    if (GetImageEncoders(count, bytes, codecs) != Ok) {
        return false;
    }
    for (UINT i = 0; i < count; ++i) {
        if (wcscmp(codecs[i].MimeType, mimeType) == 0) {
            out = codecs[i].Clsid;
            return true;
        }
    }
    return false;
}

void ImageResource::saveBitmapAsPng(Bitmap* bmp, const std::wstring& path, const char* errPrefix) {
    CLSID png{};
    if (!findEncoder(L"image/png", png)) {
        throw std::runtime_error("系统缺少 PNG 编码器");
    }
    if (bmp->Save(path.c_str(), &png, nullptr) != Ok) {
        throw std::runtime_error(std::string(errPrefix) + TextUtil::toUtf8(path));
    }
}

void ImageResource::savePng(const std::wstring& path) const {
    if (!bitmap_) {
        throw std::runtime_error("没有可保存的图片");
    }
    saveBitmapAsPng(bitmap_.get(), path, "保存图片失败：");
}

void ImageResource::saveRedactedPng(const std::wstring& path, const AnnotationDocument& doc) const {
    if (!bitmap_) {
        throw std::runtime_error("没有可保存的图片");
    }
    if (!doc.hasMosaic()) {
        savePng(path);
        return;
    }
    const int w = static_cast<int>(bitmap_->GetWidth());
    const int h = static_cast<int>(bitmap_->GetHeight());
    auto redacted = std::make_unique<Bitmap>(w, h, PixelFormat32bppPARGB);
    if (redacted->GetLastStatus() != Ok) {
        throw std::runtime_error("内存不足，无法生成脱敏图片");
    }
    {
        Graphics g(redacted.get());
        g.DrawImage(bitmap_.get(), 0, 0, w, h);
        const ViewTransform identity{1.0, 0.0, 0.0};
        for (size_t i = 0; i < doc.count(); ++i) {
            if (doc.at(i)->kind() == AnnotationKind::Mosaic) {
                static_cast<const MosaicAnnotation*>(doc.at(i))->paintMosaicBlocks(g, identity, bitmap_.get());
            }
        }
    }
    saveBitmapAsPng(redacted.get(), path, "保存脱敏图片失败：");
}

std::vector<uint8_t> ImageResource::encodePngBytes(Bitmap* bmp) {
    if (bmp == nullptr) {
        return {};
    }
    CLSID png{};
    if (!findEncoder(L"image/png", png)) {
        return {};
    }
    IStream* rawStream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &rawStream)) || rawStream == nullptr) {
        return {};
    }
    ComPtrStream stream(rawStream);
    if (bmp->Save(stream.get(), &png, nullptr) != Ok) {
        return {};
    }
    HGLOBAL mem = nullptr;
    if (FAILED(GetHGlobalFromStream(stream.get(), &mem)) || mem == nullptr) {
        return {};
    }
    const SIZE_T sz = GlobalSize(mem);
    const void* ptr = GlobalLock(mem);
    if (ptr == nullptr || sz == 0) {
        if (ptr != nullptr) {
            GlobalUnlock(mem);
        }
        return {};
    }
    std::vector<uint8_t> out(static_cast<const uint8_t*>(ptr), static_cast<const uint8_t*>(ptr) + sz);
    GlobalUnlock(mem);
    return out;
}

std::unique_ptr<Bitmap> ImageResource::renderAnnotatedBitmap(const AnnotationDocument& doc) const {
    if (!bitmap_ || !doc.hasCanvas()) {
        throw std::runtime_error("当前没有可导出的画布");
    }
    const int w = doc.canvas().width;
    const int h = doc.canvas().height;
    auto canvas = std::make_unique<Bitmap>(w, h, PixelFormat32bppPARGB);
    if (canvas->GetLastStatus() != Ok) {
        throw std::runtime_error("内存不足，无法生成预览图");
    }
    {
        Graphics g(canvas.get());
        g.DrawImage(bitmap_.get(), 0, 0, w, h);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);

        const ViewTransform identity{1.0, 0.0, 0.0};
        doc.render(g, identity, bitmap_.get(), -1);
    }
    return canvas;
}

void ImageResource::saveAnnotatedPreviewPng(const std::wstring& path, const AnnotationDocument& doc) const {
    auto canvas = renderAnnotatedBitmap(doc);
    saveBitmapAsPng(canvas.get(), path, "保存预览图失败：");
}

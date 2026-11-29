#include "ImageResource.h"

#include <stdexcept>
#include <vector>

#include "AnnotationDocument.h"
#include "TextUtil.h"

using namespace Gdiplus;

SizeI ImageResource::size() const {
    if (!bitmap_) {
        return SizeI{};
    }
    return SizeI{static_cast<int>(bitmap_->GetWidth()), static_cast<int>(bitmap_->GetHeight())};
}

void ImageResource::loadFromFile(const std::wstring& path) {
    std::unique_ptr<Bitmap> source(Bitmap::FromFile(path.c_str()));
    if (!source || source->GetLastStatus() != Ok) {
        throw std::runtime_error("无法读取图片（支持 PNG / JPG / BMP / GIF）");
    }
    const UINT w = source->GetWidth();
    const UINT h = source->GetHeight();
    if (w == 0 || h == 0 || w > 32767 || h > 32767) {
        throw std::runtime_error("图片尺寸超出支持范围（边长 1~32767 像素）");
    }
    auto copy = std::make_unique<Bitmap>(static_cast<INT>(w), static_cast<INT>(h), PixelFormat32bppPARGB);
    if (copy->GetLastStatus() != Ok) {
        throw std::runtime_error("内存不足，无法打开该图片");
    }
    {
        Graphics g(copy.get());
        g.DrawImage(source.get(), 0, 0, static_cast<INT>(w), static_cast<INT>(h));
    }
    bitmap_ = std::move(copy);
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

void ImageResource::savePng(const std::wstring& path) const {
    if (!bitmap_) {
        throw std::runtime_error("没有可保存的图片");
    }
    CLSID png{};
    if (!findEncoder(L"image/png", png)) {
        throw std::runtime_error("系统缺少 PNG 编码器");
    }
    if (bitmap_->Save(path.c_str(), &png, nullptr) != Ok) {
        throw std::runtime_error("保存图片失败：" + text::toUtf8(path));
    }
}

void ImageResource::loadFromClipboard(HWND owner) {
    struct ClipboardGuard {
        bool opened = false;
        explicit ClipboardGuard(HWND w) : opened(OpenClipboard(w) != FALSE) {}
        ~ClipboardGuard() {
            if (opened) {
                CloseClipboard();
            }
        }
    } guard(owner);

    if (!guard.opened) {
        throw std::runtime_error("无法打开系统剪贴板");
    }
    HANDLE hBmp = GetClipboardData(CF_BITMAP);
    if (hBmp == nullptr) {
        throw std::runtime_error("剪贴板中没有图片");
    }
    std::unique_ptr<Bitmap> source(Bitmap::FromHBITMAP(static_cast<HBITMAP>(hBmp), nullptr));
    if (!source || source->GetLastStatus() != Ok) {
        throw std::runtime_error("无法解析剪贴板图片");
    }
    const UINT w = source->GetWidth();
    const UINT h = source->GetHeight();
    if (w == 0 || h == 0 || w > 32767 || h > 32767) {
        throw std::runtime_error("剪贴板图片尺寸超出支持范围");
    }
    auto copy = std::make_unique<Bitmap>(static_cast<INT>(w), static_cast<INT>(h), PixelFormat32bppPARGB);
    if (copy->GetLastStatus() != Ok) {
        throw std::runtime_error("内存不足，无法粘贴该图片");
    }
    {
        Graphics g(copy.get());
        g.DrawImage(source.get(), 0, 0, static_cast<INT>(w), static_cast<INT>(h));
    }
    bitmap_ = std::move(copy);
}

void ImageResource::saveAnnotatedPreviewPng(const std::wstring& path, const AnnotationDocument& doc) const {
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
        for (size_t i = 0; i < doc.count(); ++i) {
            if (const auto* r = dynamic_cast<const RegionAnnotation*>(doc.at(i))) {
                r->paintHole(PaintContext{g, identity, bitmap_.get(), false});
            }
        }
        for (AnnotationKind pass : {AnnotationKind::Region, AnnotationKind::Point}) {
            for (size_t i = 0; i < doc.count(); ++i) {
                const Annotation* a = doc.at(i);
                if (a->kind() == pass) {
                    a->paint(PaintContext{g, identity, bitmap_.get(), false});
                }
            }
        }
    }
    CLSID png{};
    if (!findEncoder(L"image/png", png)) {
        throw std::runtime_error("系统缺少 PNG 编码器");
    }
    if (canvas->Save(path.c_str(), &png, nullptr) != Ok) {
        throw std::runtime_error("保存预览图失败：" + text::toUtf8(path));
    }
}

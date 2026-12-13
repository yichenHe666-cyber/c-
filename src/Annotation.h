// 批注业务类层次。
//
// Annotation 是抽象基类，封装编号、意见文本等公共状态；三种批注在
// 几何形状、命中测试、绘制方式、属性描述、校验规则和导出格式上各不相同，
// 因此通过虚函数多态实现：
//   PointAnnotation   点批注：指向图中某个像素
//   RegionAnnotation  框批注：框选区域，可通过“大爆炸”移动 / 缩放到目标位置
//   GlobalAnnotation  全局意见：针对整张画面，没有几何信息
//   ArrowAnnotation   箭头批注：从起点指向终点的明确指示
//   BrushAnnotation   画笔批注：自由手绘折线路径
//   MosaicAnnotation  马赛克批注：对敏感区域打码（导出时烧录进图片）
//   EmbeddedImageAnnotation 贴图批注：画布内嵌入图片，支持 8 向缩放、旋转与编号卡片
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Geometry.h"
#include "Json.h"
#include "Win32Common.h"

struct ValidationIssue;

enum class AnnotationKind { Point, Region, Global, Arrow, Brush, Mosaic, EmbeddedImage };

// 图像坐标 <-> 屏幕坐标的变换（缩放 + 平移）。
struct ViewTransform {
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;

    Gdiplus::PointF toScreen(PointI p) const {
        return Gdiplus::PointF(static_cast<Gdiplus::REAL>(p.x * scale + offsetX),
                               static_cast<Gdiplus::REAL>(p.y * scale + offsetY));
    }
    Gdiplus::RectF toScreen(const RectI& r) const {
        const auto tl = toScreen(PointI(r.x1, r.y1));
        return Gdiplus::RectF(tl.X, tl.Y, static_cast<Gdiplus::REAL>(r.width() * scale),
                              static_cast<Gdiplus::REAL>(r.height() * scale));
    }
    PointI toImage(int sx, int sy) const;
};

struct PaintContext {
    Gdiplus::Graphics& g;
    const ViewTransform& view;
    Gdiplus::Bitmap* image;  // 原始图片，用于“大爆炸”时绘制被移动的像素块
    bool selected;
    float dpiScale = 1.0f;
    bool hideAnnotations = false;  // 隐藏批注时保留贴图画面并隐藏编号、选框与手柄
};

class Annotation {
public:
    static constexpr size_t kMaxCommentLength = 10000;

    Annotation(int id, std::wstring comment);
    virtual ~Annotation() = default;

    Annotation(const Annotation&) = default;
    Annotation& operator=(const Annotation&) = delete;

    int id() const { return id_; }
    int number() const { return number_; }
    void setNumber(int n) { number_ = n; }

    const std::wstring& comment() const { return comment_; }
    // 业务规则：意见最长 10000 字符，超出部分截断。
    void setComment(const std::wstring& comment);
    bool hasComment() const;

    virtual AnnotationKind kind() const = 0;
    virtual std::wstring kindLabel() const = 0;
    virtual std::wstring detailText() const = 0;
    virtual bool hasGeometry() const { return true; }
    // 在结果画布中的外接矩形（区域批注为移动后的位置）。
    virtual RectI bounds() const = 0;
    virtual bool hitTest(PointI p, int tolerance) const = 0;
    // 整体平移（结果限制在画布内）。
    virtual void translate(int dx, int dy, SizeI canvas) = 0;
    // 大爆炸时先在原位置画出“空洞”，需要在所有批注之前绘制。
    virtual void paintHole(const PaintContext&) const {}
    virtual void paint(const PaintContext& ctx) const = 0;

    virtual bool isMoved() const { return false; }
    virtual bool canResetMovement() const { return false; }
    virtual void resetMovement() {}
    virtual double displacement() const { return 0.0; }
    virtual void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const;

    // 生成 feedback-minimal-4 中的一个对象。
    virtual JsonValue toFeedback() const = 0;
    virtual JsonValue toFeedback(SizeI canvas) const {
        (void)canvas;
        return toFeedback();
    }
    // 生成项目文件中的一条记录（可完整还原）。
    virtual JsonValue toProject() const = 0;
    virtual std::unique_ptr<Annotation> clone() const = 0;

    // 列表显示用的一行摘要。
    virtual std::wstring summary() const;

    // 根据项目文件记录创建对应子类实例（简单工厂）。
    static std::unique_ptr<Annotation> fromProject(const JsonValue& json, SizeI canvas);

protected:
    JsonValue feedbackBase(const char* kind) const;
    JsonValue projectBase(const char* type) const;
    void paintBadge(Gdiplus::Graphics& g, Gdiplus::PointF at, Gdiplus::Color color, float dpiScale = 1.0f) const;

    static JsonValue rectToJson(const RectI& r);
    static RectI rectFromJson(const JsonValue& json);
    static JsonValue annotationTexts(const std::wstring& comment);
    static double round2(double v);

private:
    int id_;
    int number_ = 0;
    std::wstring comment_;
};

class PointAnnotation : public Annotation {
public:
    static constexpr int kRadius = 11;

    PointAnnotation(int id, PointI pos, std::wstring comment = L"");

    PointI position() const { return pos_; }
    void setPosition(PointI p, SizeI canvas) { pos_ = p.clamped(canvas); }

    AnnotationKind kind() const override { return AnnotationKind::Point; }
    std::wstring kindLabel() const override { return L"点"; }
    std::wstring detailText() const override;
    RectI bounds() const override;
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paint(const PaintContext& ctx) const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;
    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<PointAnnotation>(*this); }

private:
    PointI pos_;
};

class RegionAnnotation : public Annotation {
public:
    static constexpr int kMinSize = 4;  // 业务规则：框选边长至少 4 像素

    enum class Handle {
        None = -1,
        TopLeft = 0,
        TopRight = 1,
        BottomRight = 2,
        BottomLeft = 3,
        Top = 4,
        Right = 5,
        Bottom = 6,
        Left = 7
    };

    RegionAnnotation(int id, RectI source, std::wstring comment = L"");

    // source：在原图中框选的区域；target：“大爆炸”后在结果画布中的位置。
    const RectI& source() const { return source_; }
    const RectI& target() const { return target_; }
    void setGeometry(const RectI& source, const RectI& target);

    // 仅移动目标位置（大爆炸）。
    void moveTarget(int dx, int dy, SizeI canvas);
    // 拖动目标的 8 个手柄缩放，保持最小尺寸；keepAspect 为真时锁定原始宽高比并在边界停下。
    void resizeTarget(Handle handle, PointI to, SizeI canvas, bool keepAspect = false);
    Handle hitHandle(PointI p, int tolerance) const;

    // 共用 8 向手柄计算工具（供框批注与贴图批注复用）。
    static Handle hitRectHandle(const RectI& rect, PointI p, int tolerance);
    static RectI resizeRect(const RectI& base, Handle handle, PointI to, SizeI canvas, int minSize, bool keepAspect);
    static void paintRectHandles(Gdiplus::Graphics& g, const Gdiplus::RectF& dst, Gdiplus::Color accent,
                                 float dpiScale);

    double scaleX() const;
    double scaleY() const;

    AnnotationKind kind() const override { return AnnotationKind::Region; }
    std::wstring kindLabel() const override { return isMoved() ? L"框·已移动" : L"框"; }
    std::wstring detailText() const override;
    RectI bounds() const override { return target_; }
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paintHole(const PaintContext& ctx) const override;
    void paint(const PaintContext& ctx) const override;

    bool isMoved() const override { return source_ != target_; }
    bool canResetMovement() const override { return isMoved(); }
    void resetMovement() override { target_ = source_; }
    double displacement() const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;

    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<RegionAnnotation>(*this); }

private:
    RectI source_;
    RectI target_;
};

class GlobalAnnotation : public Annotation {
public:
    GlobalAnnotation(int id, std::wstring comment = L"");

    AnnotationKind kind() const override { return AnnotationKind::Global; }
    std::wstring kindLabel() const override { return L"全局"; }
    std::wstring detailText() const override;
    bool hasGeometry() const override { return false; }
    RectI bounds() const override { return RectI(); }
    bool hitTest(PointI, int) const override { return false; }
    void translate(int, int, SizeI) override {}
    void paint(const PaintContext&) const override {}
    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<GlobalAnnotation>(*this); }
};

class ArrowAnnotation : public Annotation {
public:
    static constexpr int kMinLength = 6;

    ArrowAnnotation(int id, PointI start, PointI end, std::wstring comment = L"");

    PointI start() const { return start_; }
    PointI end() const { return end_; }
    void setEndpoints(PointI start, PointI end, SizeI canvas);

    AnnotationKind kind() const override { return AnnotationKind::Arrow; }
    std::wstring kindLabel() const override { return L"箭头"; }
    std::wstring detailText() const override;
    RectI bounds() const override;
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paint(const PaintContext& ctx) const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;
    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<ArrowAnnotation>(*this); }

private:
    PointI start_;
    PointI end_;
};

class BrushAnnotation : public Annotation {
public:
    static constexpr size_t kMaxPoints = 2000;

    BrushAnnotation(int id, std::vector<PointI> points, std::wstring comment = L"");

    const std::vector<PointI>& points() const { return points_; }

    AnnotationKind kind() const override { return AnnotationKind::Brush; }
    std::wstring kindLabel() const override { return L"画笔"; }
    std::wstring detailText() const override;
    RectI bounds() const override;
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paint(const PaintContext& ctx) const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;
    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<BrushAnnotation>(*this); }

private:
    std::vector<PointI> points_;
};

class MosaicAnnotation : public Annotation {
public:
    static constexpr int kMinSize = 4;
    static constexpr int kDefaultBlockSize = 12;

    MosaicAnnotation(int id, RectI rect, int blockSize = kDefaultBlockSize, std::wstring comment = L"");

    const RectI& rect() const { return rect_; }
    int blockSize() const { return blockSize_; }

    void paintMosaicBlocks(Gdiplus::Graphics& g, const ViewTransform& view, Gdiplus::Bitmap* image) const;

    AnnotationKind kind() const override { return AnnotationKind::Mosaic; }
    std::wstring kindLabel() const override { return L"马赛克"; }
    std::wstring detailText() const override;
    RectI bounds() const override { return rect_; }
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paint(const PaintContext& ctx) const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;
    JsonValue toFeedback() const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<MosaicAnnotation>(*this); }

private:
    RectI rect_;
    int blockSize_;
};

class EmbeddedImageAnnotation : public Annotation {
public:
    static constexpr int kMinSize = 16;
    static constexpr int kMaxPerDocument = 32;

    EmbeddedImageAnnotation(int id, std::wstring imagePath, std::wstring name, SizeI naturalSize, RectI rect,
                            double rotationDeg = 0.0, std::shared_ptr<Gdiplus::Bitmap> bitmap = nullptr,
                            std::wstring comment = L"");

    const std::wstring& imagePath() const { return imagePath_; }
    void setImagePath(std::wstring path) { imagePath_ = std::move(path); }
    const std::wstring& name() const { return name_; }
    SizeI naturalSize() const { return naturalSize_; }
    const RectI& rect() const { return rect_; }
    double rotationDeg() const { return rotationDeg_; }

    void setBitmap(std::shared_ptr<Gdiplus::Bitmap> bitmap) { bitmap_ = std::move(bitmap); }
    Gdiplus::Bitmap* bitmap() const { return bitmap_.get(); }
    void setRect(const RectI& rect, SizeI canvas) { rect_ = rect.keptInside(canvas); }
    void setRotationDeg(double deg, bool snap15 = false);
    void resize(RegionAnnotation::Handle handle, PointI to, SizeI canvas, bool keepAspect = false);

    RegionAnnotation::Handle hitHandle(PointI p, int tolerance) const;
    bool hitRotateHandle(PointI p, int tolerance, double viewScale, float dpiScale) const;
    PointI rotateHandlePos(double viewScale, float dpiScale) const;
    PointI mapPointToLocal(PointI p) const;
    PointI mapLocalToCanvas(double lx, double ly) const;
    static double normalizeRotation(double deg);

    AnnotationKind kind() const override { return AnnotationKind::EmbeddedImage; }
    std::wstring kindLabel() const override { return L"贴图"; }
    std::wstring detailText() const override;
    std::wstring summary() const override;
    RectI bounds() const override;
    bool hitTest(PointI p, int tolerance) const override;
    void translate(int dx, int dy, SizeI canvas) override;
    void paint(const PaintContext& ctx) const override;
    void validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const override;
    JsonValue toFeedback() const override;
    JsonValue toFeedback(SizeI canvas) const override;
    JsonValue toProject() const override;
    std::unique_ptr<Annotation> clone() const override { return std::make_unique<EmbeddedImageAnnotation>(*this); }

private:
    std::wstring imagePath_;
    std::wstring name_;
    SizeI naturalSize_;
    RectI rect_;
    double rotationDeg_ = 0.0;
    std::shared_ptr<Gdiplus::Bitmap> bitmap_;
};

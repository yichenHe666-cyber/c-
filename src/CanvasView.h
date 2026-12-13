// 画布视图：显示图片与批注，处理鼠标交互（创建、选择、拖动、大爆炸、缩放、平移）。
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "AnnotationDocument.h"
#include "BlockDetector.h"
#include "Commands.h"
#include "ImageResource.h"
#include "Window.h"

enum class Tool { Select, Point, Region, SmartRegion, Explode, Arrow, Brush, Mosaic };

class CanvasListener {
public:
    virtual ~CanvasListener() = default;
    virtual void onSelectionChanged(int id) = 0;   // -1 表示取消选择
    virtual void onAnnotationCreated(int id) = 0;  // 新建批注后让主窗口聚焦意见输入框
    virtual void onStatusMessage(const std::wstring& message) = 0;
    virtual void onErrorMessage(const std::wstring& message) = 0;
};

class CanvasView : public Window {
public:
    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 16.0;

    CanvasView(AnnotationDocument& doc, CommandHistory& history, ImageResource& image);
    ~CanvasView() override;

    bool createChild(HINSTANCE instance, HWND parent);
    void setListener(CanvasListener* listener) { listener_ = listener; }

    void setTool(Tool tool);
    Tool tool() const { return tool_; }

    int selectedId() const { return selectedId_; }
    void select(int id);  // 不触发 onSelectionChanged，供主窗口同步列表选择

    void fitToWindow();
    void toggleActualSizeAndFit();
    void zoomAt(double newScale, int screenX, int screenY);
    void zoomBy(double factor);
    double zoom() const { return view_.scale; }
    void setHideAnnotations(bool hide);
    bool hideAnnotations() const { return hideAnnotations_; }
    void cancelInteraction();
    // 切换图片或新建画布后清空智能选块缓存和缩放底图缓存。
    void clearSmartBlockCache();
    void invalidateImageCache();
    void setDpi(UINT dpi);
    void setSmartSensitivity(BlockDetector::Sensitivity sensitivity);
    BlockDetector::Sensitivity smartSensitivity() const { return smartSensitivity_; }

protected:
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) override;

private:
    enum class Drag {
        None,
        CreateRegion,
        SmartPress,
        CreateArrow,
        CreateBrush,
        CreateMosaic,
        MoveAnnotation,
        MoveRegion,
        ResizeRegion,
        ResizeEmbedded,
        RotateEmbedded,
        Pan
    };

    void paint();
    void paintScene(Gdiplus::Graphics& g, int width, int height);
    void drawBaseImage(Gdiplus::Graphics& g, int viewW, int viewH, const Gdiplus::RectF& imgRect);
    void onButtonDown(int x, int y, bool middle, bool shiftDown);
    void onMouseMove(int x, int y);
    void onButtonUp(int x, int y);
    void onKeyDown(WPARAM key);
    bool onSetCursor();

    void addNewAnnotation(std::unique_ptr<Annotation> annotation);
    void createPointAt(PointI p);
    void createSmartRegionAt(PointI imgPt, bool shiftDown);
    bool commitSmartSelection();
    void createRegion(const RectI& rect);
    void createArrow(PointI start, PointI end);
    void createBrush(std::vector<PointI> points);
    void createMosaic(const RectI& rect);
    void startSelectOrExplodeDrag(PointI imgPt);
    void updateSmartHover(int x, int y, bool resetLevel = true);
    void cycleSmartCandidate(int step);
    void beginEdit(Annotation* a, Drag drag);
    void commitEdit(const wchar_t* description);
    void changeSelection(int id);
    void notifyStatus(const std::wstring& msg) const;
    void nudgeSelected(int dx, int dy);
    void reportPosition(int x, int y);
    void ensureSmartBlocks();
    int tolerance() const;
    PointI clientCenter() const;
    static double clampDouble(double value, double minVal, double maxVal);

    AnnotationDocument& doc_;
    CommandHistory& history_;
    ImageResource& image_;
    CanvasListener* listener_ = nullptr;

    Tool tool_ = Tool::Select;
    ViewTransform view_;
    int selectedId_ = -1;

    std::vector<RectI> smartBlocks_;
    bool smartBlocksReady_ = false;
    int hoverBlockIndex_ = -1;
    std::vector<int> smartCandidates_;
    int smartCandidatePos_ = 0;
    std::vector<int> smartSelectedIndices_;
    BlockDetector::Sensitivity smartSensitivity_ = BlockDetector::Sensitivity::Medium;
    bool smartShiftDown_ = false;
    bool hideAnnotations_ = false;

    Drag drag_ = Drag::None;
    POINT dragScreen_{};
    PointI dragImage_;
    PointI lastImage_;
    std::vector<PointI> brushDraft_;
    RegionAnnotation::Handle handle_ = RegionAnnotation::Handle::None;
    std::unique_ptr<Annotation> before_;  // 拖动开始前的快照，用于生成撤销命令
    bool dragChanged_ = false;
    bool spaceDown_ = false;
    UINT dpi_ = 96;

    std::unique_ptr<Gdiplus::Bitmap> backBuffer_;
    std::unique_ptr<Gdiplus::Bitmap> scaledCache_;
    uint64_t scaledCacheRevision_ = 0;
    int scaledCacheW_ = 0;
    int scaledCacheH_ = 0;
};

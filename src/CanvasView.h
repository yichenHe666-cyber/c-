// 画布视图：显示图片与批注，处理鼠标交互（创建、选择、拖动、大爆炸、缩放、平移）。
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "AnnotationDocument.h"
#include "BlockDetector.h"
#include "Commands.h"
#include "ImageResource.h"
#include "Window.h"

enum class Tool { Select, Point, Region, SmartRegion, Explode };

class CanvasView : public Window {
public:
    struct Callbacks {
        std::function<void(int id)> selectionChanged;   // -1 表示取消选择
        std::function<void(int id)> annotationCreated;  // 新建批注后让主窗口聚焦意见输入框
        std::function<void(const std::wstring&)> status;
        std::function<void(const std::wstring&)> error;
    };

    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 16.0;

    CanvasView(AnnotationDocument& doc, CommandHistory& history, ImageResource& image);
    ~CanvasView() override;

    bool createChild(HINSTANCE instance, HWND parent);
    void setCallbacks(Callbacks callbacks) { callbacks_ = std::move(callbacks); }

    void setTool(Tool tool);
    Tool tool() const { return tool_; }

    int selectedId() const { return selectedId_; }
    void select(int id);  // 不触发 selectionChanged 回调，供主窗口同步列表选择

    void fitToWindow();
    void zoomAt(double newScale, int screenX, int screenY);
    void zoomBy(double factor);
    double zoom() const { return view_.scale; }
    void cancelInteraction();
    // 切换图片或新建画布后清空智能选块缓存。
    void clearSmartBlockCache();

protected:
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) override;

private:
    enum class Drag { None, CreateRegion, MovePoint, MoveRegion, ResizeRegion, Pan };

    void paint();
    void paintScene(Gdiplus::Graphics& g, int width, int height);
    void onButtonDown(int x, int y, bool middle);
    void onMouseMove(int x, int y);
    void onButtonUp(int x, int y);
    void onKeyDown(WPARAM key);
    bool onSetCursor();
    void beginEdit(Annotation* a, Drag drag);
    void commitEdit(const wchar_t* description);
    void changeSelection(int id);
    void nudgeSelected(int dx, int dy);
    void reportPosition(int x, int y);
    void ensureSmartBlocks();
    int tolerance() const;
    PointI clientCenter() const;

    AnnotationDocument& doc_;
    CommandHistory& history_;
    ImageResource& image_;
    Callbacks callbacks_;

    Tool tool_ = Tool::Select;
    ViewTransform view_;
    int selectedId_ = -1;

    std::vector<RectI> smartBlocks_;
    bool smartBlocksReady_ = false;
    int hoverBlockIndex_ = -1;

    Drag drag_ = Drag::None;
    POINT dragScreen_{};
    PointI dragImage_{};
    PointI lastImage_{};
    RegionAnnotation::Handle handle_ = RegionAnnotation::Handle::None;
    std::unique_ptr<Annotation> before_;  // 拖动开始前的快照，用于生成撤销命令
    bool dragChanged_ = false;
    bool spaceDown_ = false;

    std::unique_ptr<Gdiplus::Bitmap> backBuffer_;
};

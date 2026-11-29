#include "CanvasView.h"

#include <windowsx.h>

#include <cmath>

using namespace Gdiplus;

namespace {
constexpr wchar_t kClassName[] = L"EditHereLiteCanvas";
}

CanvasView::CanvasView(AnnotationDocument& doc, CommandHistory& history, ImageResource& image)
    : doc_(doc), history_(history), image_(image) {}

CanvasView::~CanvasView() = default;

bool CanvasView::createChild(HINSTANCE instance, HWND parent) {
    if (!registerClass(instance, kClassName, nullptr, LoadCursorW(nullptr, IDC_ARROW))) {
        return false;
    }
    return create(instance, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, WS_EX_CLIENTEDGE, 0, 0, 100, 100,
                  parent, nullptr) != nullptr;
}

void CanvasView::setTool(Tool tool) {
    cancelInteraction();
    tool_ = tool;
    hoverBlockIndex_ = -1;
    if (tool_ == Tool::SmartRegion) {
        ensureSmartBlocks();
    }
    static const wchar_t* hints[] = {
        L"选择：点击批注选中，拖动可移动，拖动空白处平移画布",
        L"点批注：在图中单击添加一个指向点",
        L"框批注：按住左键拖出要修改的区域",
        L"智能选块：移动鼠标高亮界面控件，单击自动生成框批注",
        L"大爆炸：拖动框批注把这块内容移到新位置，拖动四角缩放",
    };
    if (callbacks_.status) {
        std::wstring msg = hints[static_cast<int>(tool)];
        if (tool_ == Tool::SmartRegion) {
            msg += L"（已识别 " + std::to_wstring(smartBlocks_.size()) + L" 个候选区块）";
        }
        callbacks_.status(msg);
    }
    invalidate();
}

void CanvasView::clearSmartBlockCache() {
    smartBlocks_.clear();
    smartBlocksReady_ = false;
    hoverBlockIndex_ = -1;
}

void CanvasView::ensureSmartBlocks() {
    if (smartBlocksReady_ || !image_.isLoaded()) {
        return;
    }
    smartBlocks_ = BlockDetector().detect(image_.bitmap());
    smartBlocksReady_ = true;
}

void CanvasView::select(int id) {
    if (doc_.findById(id) == nullptr) {
        id = -1;
    }
    if (selectedId_ != id) {
        selectedId_ = id;
        invalidate();
    }
}

void CanvasView::changeSelection(int id) {
    select(id);
    if (callbacks_.selectionChanged) {
        callbacks_.selectionChanged(selectedId_);
    }
}

PointI CanvasView::clientCenter() const {
    RECT rc{};
    GetClientRect(hwnd(), &rc);
    return PointI{rc.right / 2, rc.bottom / 2};
}

void CanvasView::fitToWindow() {
    RECT rc{};
    GetClientRect(hwnd(), &rc);
    const SizeI img = doc_.canvas();
    if (img.isEmpty() || rc.right <= 0 || rc.bottom <= 0) {
        return;
    }
    const double margin = 24.0;
    const double sx = (rc.right - margin * 2) / img.width;
    const double sy = (rc.bottom - margin * 2) / img.height;
    view_.scale = std::clamp(std::min(sx, sy), kMinZoom, 1.0);
    view_.offsetX = (rc.right - img.width * view_.scale) / 2.0;
    view_.offsetY = (rc.bottom - img.height * view_.scale) / 2.0;
    invalidate();
}

void CanvasView::zoomAt(double newScale, int screenX, int screenY) {
    newScale = std::clamp(newScale, kMinZoom, kMaxZoom);
    // 保持光标下的图像点不动
    const double imgX = (screenX - view_.offsetX) / view_.scale;
    const double imgY = (screenY - view_.offsetY) / view_.scale;
    view_.scale = newScale;
    view_.offsetX = screenX - imgX * newScale;
    view_.offsetY = screenY - imgY * newScale;
    invalidate();
    if (callbacks_.status) {
        callbacks_.status(L"缩放 " + std::to_wstring(static_cast<int>(std::lround(newScale * 100))) + L"%");
    }
}

void CanvasView::zoomBy(double factor) {
    const PointI c = clientCenter();
    zoomAt(view_.scale * factor, c.x, c.y);
}

void CanvasView::cancelInteraction() {
    if (drag_ == Drag::None) {
        return;
    }
    // 撤回拖动中的未提交修改
    if (before_ && doc_.findById(before_->id()) != nullptr) {
        const int index = doc_.indexOf(before_->id());
        doc_.remove(before_->id());
        doc_.insert(static_cast<size_t>(index), std::move(before_));
    }
    before_.reset();
    drag_ = Drag::None;
    dragChanged_ = false;
    if (GetCapture() == hwnd()) {
        ReleaseCapture();
    }
    invalidate();
}

int CanvasView::tolerance() const {
    return std::max(2, static_cast<int>(std::ceil(6.0 / view_.scale)));
}

// ------------------------------------------------------------------ 绘制

void CanvasView::paint() {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd(), &ps);
    RECT rc{};
    GetClientRect(hwnd(), &rc);
    const int w = std::max(1, static_cast<int>(rc.right));
    const int h = std::max(1, static_cast<int>(rc.bottom));

    if (!backBuffer_ || static_cast<int>(backBuffer_->GetWidth()) != w ||
        static_cast<int>(backBuffer_->GetHeight()) != h) {
        backBuffer_ = std::make_unique<Bitmap>(w, h, PixelFormat32bppPARGB);
    }
    {
        Graphics g(backBuffer_.get());
        paintScene(g, w, h);
    }
    Graphics screen(hdc);
    screen.DrawImage(backBuffer_.get(), 0, 0, w, h);
    EndPaint(hwnd(), &ps);
}

void CanvasView::paintScene(Graphics& g, int width, int height) {
    g.Clear(Color(255, 60, 63, 70));
    if (!doc_.hasCanvas() || !image_.isLoaded()) {
        FontFamily family(L"Microsoft YaHei");
        Font font(&family, 16.0f, FontStyleRegular, UnitPixel);
        SolidBrush brush(Color(255, 200, 200, 200));
        StringFormat format;
        format.SetAlignment(StringAlignmentCenter);
        format.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"文件 → 打开图片（Ctrl+O），或 文件 → 新建示例画布（Ctrl+N）", -1, &font,
                     RectF(0, 0, static_cast<REAL>(width), static_cast<REAL>(height)), &format, &brush);
        return;
    }

    g.SetInterpolationMode(view_.scale >= 2.0 ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBilinear);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const RectF imgRect = view_.toScreen(RectI{0, 0, doc_.canvas().width, doc_.canvas().height});
    SolidBrush shadow(Color(90, 0, 0, 0));
    g.FillRectangle(&shadow, imgRect.X + 4, imgRect.Y + 4, imgRect.Width, imgRect.Height);
    g.DrawImage(image_.bitmap(), imgRect);

    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);

    // 第一遍：大爆炸留下的空洞
    for (size_t i = 0; i < doc_.count(); ++i) {
        if (const auto* r = dynamic_cast<const RegionAnnotation*>(doc_.at(i))) {
            r->paintHole(PaintContext{g, view_, image_.bitmap(), false});
        }
    }
    // 第二遍：框批注；第三遍：点批注（总在最上层）；选中项最后绘制
    for (AnnotationKind pass : {AnnotationKind::Region, AnnotationKind::Point}) {
        for (size_t i = 0; i < doc_.count(); ++i) {
            const Annotation* a = doc_.at(i);
            if (a->kind() == pass && a->id() != selectedId_) {
                a->paint(PaintContext{g, view_, image_.bitmap(), false});
            }
        }
    }
    if (const Annotation* sel = doc_.findById(selectedId_)) {
        sel->paint(PaintContext{g, view_, image_.bitmap(), true});
    }

    if (drag_ == Drag::CreateRegion) {
        const RectI band = RectI::fromPoints(dragImage_, lastImage_);
        Pen pen(Color(255, 37, 99, 235), 1.5f);
        pen.SetDashStyle(DashStyleDash);
        SolidBrush fill(Color(40, 37, 99, 235));
        g.FillRectangle(&fill, view_.toScreen(band));
        g.DrawRectangle(&pen, view_.toScreen(band));
    } else if (tool_ == Tool::SmartRegion && hoverBlockIndex_ >= 0 &&
               static_cast<size_t>(hoverBlockIndex_) < smartBlocks_.size()) {
        const RectF rc = view_.toScreen(smartBlocks_[static_cast<size_t>(hoverBlockIndex_)]);
        Pen pen(Color(255, 16, 185, 129), 2.0f);
        pen.SetDashStyle(DashStyleDash);
        SolidBrush fill(Color(45, 16, 185, 129));
        g.FillRectangle(&fill, rc);
        g.DrawRectangle(&pen, rc);
    }
}

// ------------------------------------------------------------------ 交互

void CanvasView::beginEdit(Annotation* a, Drag drag) {
    before_ = a->clone();
    drag_ = drag;
    dragChanged_ = false;
}

void CanvasView::commitEdit(const wchar_t* description) {
    Annotation* current = before_ ? doc_.findById(before_->id()) : nullptr;
    if (current != nullptr && dragChanged_) {
        history_.record(std::make_unique<ModifyAnnotationCommand>(std::move(before_), current->clone(), description));
        doc_.notifyChanged();
    }
    before_.reset();
}

void CanvasView::onButtonDown(int x, int y, bool middle) {
    SetFocus(hwnd());
    if (!doc_.hasCanvas()) {
        return;
    }
    dragScreen_ = POINT{x, y};
    dragImage_ = view_.toImage(x, y);
    lastImage_ = dragImage_;

    if (middle || spaceDown_) {
        drag_ = Drag::Pan;
        SetCapture(hwnd());
        return;
    }
    const PointI p = clampPoint(dragImage_, doc_.canvas());

    switch (tool_) {
        case Tool::Point: {
            auto point = std::make_unique<PointAnnotation>(doc_.allocateId(), p);
            const int id = point->id();
            history_.execute(std::make_unique<AddAnnotationCommand>(std::move(point)), doc_);
            changeSelection(id);
            if (callbacks_.annotationCreated) {
                callbacks_.annotationCreated(id);
            }
            return;
        }
        case Tool::Region:
            drag_ = Drag::CreateRegion;
            lastImage_ = dragImage_ = p;
            SetCapture(hwnd());
            return;
        case Tool::SmartRegion: {
            ensureSmartBlocks();
            const RectI* hitBlock = BlockDetector::hitSmallest(smartBlocks_, dragImage_);
            if (hitBlock != nullptr) {
                const RectI clamped = clampRect(*hitBlock, doc_.canvas());
                if (clamped.width() >= RegionAnnotation::kMinSize &&
                    clamped.height() >= RegionAnnotation::kMinSize) {
                    auto region = std::make_unique<RegionAnnotation>(doc_.allocateId(), clamped);
                    const int id = region->id();
                    history_.execute(std::make_unique<AddAnnotationCommand>(std::move(region)), doc_);
                    changeSelection(id);
                    if (callbacks_.annotationCreated) {
                        callbacks_.annotationCreated(id);
                    }
                    return;
                }
            }
            if (callbacks_.status) {
                callbacks_.status(L"光标下未检测到界面区块，可改用“框批注”手动框选");
            }
            return;
        }
        case Tool::Select:
        case Tool::Explode:
            break;
    }

    // 先检查选中框的缩放手柄
    if (auto* selRegion = dynamic_cast<RegionAnnotation*>(doc_.findById(selectedId_))) {
        handle_ = selRegion->hitHandle(dragImage_, tolerance());
        if (handle_ != RegionAnnotation::Handle::None) {
            beginEdit(selRegion, Drag::ResizeRegion);
            SetCapture(hwnd());
            return;
        }
    }
    Annotation* hit = doc_.hitTest(dragImage_, tolerance());
    if (hit == nullptr) {
        changeSelection(-1);
        drag_ = Drag::Pan;  // 空白处拖动 = 平移
        SetCapture(hwnd());
        return;
    }
    changeSelection(hit->id());
    if (hit->kind() == AnnotationKind::Region) {
        beginEdit(hit, Drag::MoveRegion);
        SetCapture(hwnd());
    } else if (hit->kind() == AnnotationKind::Point && tool_ == Tool::Select) {
        beginEdit(hit, Drag::MovePoint);
        SetCapture(hwnd());
    } else {
        drag_ = Drag::None;
    }
}

void CanvasView::onMouseMove(int x, int y) {
    reportPosition(x, y);
    if (drag_ == Drag::None) {
        if (tool_ == Tool::SmartRegion && doc_.hasCanvas()) {
            const PointI p = view_.toImage(x, y);
            const RectI* best = BlockDetector::hitSmallest(smartBlocks_, p);
            const int nextIdx = best != nullptr ? static_cast<int>(best - smartBlocks_.data()) : -1;
            if (nextIdx != hoverBlockIndex_) {
                hoverBlockIndex_ = nextIdx;
                invalidate();
            }
        }
        return;
    }
    if (drag_ == Drag::Pan) {
        view_.offsetX += x - dragScreen_.x;
        view_.offsetY += y - dragScreen_.y;
        dragScreen_ = POINT{x, y};
        invalidate();
        return;
    }
    const PointI p = view_.toImage(x, y);
    const int dx = p.x - lastImage_.x;
    const int dy = p.y - lastImage_.y;
    const SizeI canvas = doc_.canvas();

    if (drag_ == Drag::CreateRegion) {
        lastImage_ = clampPoint(p, SizeI{canvas.width + 1, canvas.height + 1});
        invalidate();
        return;
    }
    Annotation* a = before_ ? doc_.findById(before_->id()) : nullptr;
    if (a == nullptr) {
        cancelInteraction();
        return;
    }
    if (drag_ == Drag::ResizeRegion) {
        auto* r = static_cast<RegionAnnotation*>(a);
        r->resizeTarget(handle_, p, canvas);
        if (tool_ == Tool::Select && !static_cast<RegionAnnotation*>(before_.get())->isMoved()) {
            r->setGeometry(r->target(), r->target());  // 选择工具下缩放的是批注框本身
        }
        dragChanged_ = true;
    } else if (dx != 0 || dy != 0) {
        if (drag_ == Drag::MoveRegion && tool_ == Tool::Explode) {
            static_cast<RegionAnnotation*>(a)->moveTarget(dx, dy, canvas);
        } else {
            a->translate(dx, dy, canvas);
        }
        dragChanged_ = true;
    }
    lastImage_ = p;
    invalidate();
}

void CanvasView::onButtonUp(int, int) {
    if (GetCapture() == hwnd()) {
        ReleaseCapture();
    }
    const Drag finished = drag_;
    drag_ = Drag::None;
    switch (finished) {
        case Drag::CreateRegion: {
            const RectI r = clampRect(RectI::fromPoints(dragImage_, lastImage_), doc_.canvas());
            if (r.width() < RegionAnnotation::kMinSize || r.height() < RegionAnnotation::kMinSize) {
                if (callbacks_.status) {
                    callbacks_.status(L"框选区域过小（边长至少 4 像素），已忽略");
                }
                invalidate();
                return;
            }
            auto region = std::make_unique<RegionAnnotation>(doc_.allocateId(), r);
            const int id = region->id();
            history_.execute(std::make_unique<AddAnnotationCommand>(std::move(region)), doc_);
            changeSelection(id);
            if (callbacks_.annotationCreated) {
                callbacks_.annotationCreated(id);
            }
            return;
        }
        case Drag::MovePoint: commitEdit(L"移动点批注"); break;
        case Drag::MoveRegion: commitEdit(tool_ == Tool::Explode ? L"大爆炸移动" : L"移动框批注"); break;
        case Drag::ResizeRegion: commitEdit(tool_ == Tool::Explode ? L"大爆炸缩放" : L"调整框大小"); break;
        case Drag::Pan:
        case Drag::None: break;
    }
    invalidate();
}

void CanvasView::nudgeSelected(int dx, int dy) {
    Annotation* a = doc_.findById(selectedId_);
    if (a == nullptr || !a->hasGeometry()) {
        return;
    }
    auto before = a->clone();
    if (tool_ == Tool::Explode && a->kind() == AnnotationKind::Region) {
        static_cast<RegionAnnotation*>(a)->moveTarget(dx, dy, doc_.canvas());
    } else {
        a->translate(dx, dy, doc_.canvas());
    }
    if (a->bounds() != before->bounds()) {
        history_.record(std::make_unique<ModifyAnnotationCommand>(std::move(before), a->clone(), L"微调位置"));
        doc_.notifyChanged();
    }
}

void CanvasView::onKeyDown(WPARAM key) {
    const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
    switch (key) {
        case VK_ESCAPE:
            if (drag_ != Drag::None) {
                cancelInteraction();
            } else {
                changeSelection(-1);
            }
            break;
        case VK_SPACE: spaceDown_ = true; break;
        case VK_LEFT: nudgeSelected(-step, 0); break;
        case VK_RIGHT: nudgeSelected(step, 0); break;
        case VK_UP: nudgeSelected(0, -step); break;
        case VK_DOWN: nudgeSelected(0, step); break;
        default: break;
    }
}

bool CanvasView::onSetCursor() {
    LPCWSTR cursor = IDC_ARROW;
    if (spaceDown_ || drag_ == Drag::Pan) {
        cursor = IDC_SIZEALL;
    } else if (tool_ == Tool::Point || tool_ == Tool::Region) {
        cursor = IDC_CROSS;
    } else if (tool_ == Tool::SmartRegion) {
        cursor = hoverBlockIndex_ >= 0 ? IDC_HAND : IDC_CROSS;
    } else {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(hwnd(), &pt);
        const PointI p = view_.toImage(pt.x, pt.y);
        auto* sel = dynamic_cast<RegionAnnotation*>(doc_.findById(selectedId_));
        const auto h = sel ? sel->hitHandle(p, tolerance()) : RegionAnnotation::Handle::None;
        if (h == RegionAnnotation::Handle::TopLeft || h == RegionAnnotation::Handle::BottomRight) {
            cursor = IDC_SIZENWSE;
        } else if (h != RegionAnnotation::Handle::None) {
            cursor = IDC_SIZENESW;
        } else if (doc_.hitTest(p, tolerance()) != nullptr) {
            cursor = IDC_HAND;
        }
    }
    SetCursor(LoadCursorW(nullptr, cursor));
    return true;
}

void CanvasView::reportPosition(int x, int y) {
    if (!callbacks_.status || !doc_.hasCanvas() || drag_ == Drag::Pan) {
        return;
    }
    const PointI p = view_.toImage(x, y);
    std::wstring s = L"坐标 (" + std::to_wstring(p.x) + L", " + std::to_wstring(p.y) + L")  缩放 " +
                     std::to_wstring(static_cast<int>(std::lround(view_.scale * 100))) + L"%";
    if (drag_ == Drag::CreateRegion) {
        const RectI r = RectI::fromPoints(dragImage_, lastImage_);
        s += L"  选区 " + std::to_wstring(r.width()) + L"×" + std::to_wstring(r.height());
    }
    callbacks_.status(s);
}

LRESULT CanvasView::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: onButtonDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), false); return 0;
        case WM_MBUTTONDOWN: onButtonDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), true); return 0;
        case WM_MOUSEMOVE: onMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_LBUTTONUP:
        case WM_MBUTTONUP: onButtonUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(lParam) != hwnd() && drag_ != Drag::None) {
                onButtonUp(0, 0);  // 捕获被系统夺走时按正常结束处理，避免状态卡住
            }
            return 0;
        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd(), &pt);
            if (GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) {
                zoomAt(view_.scale * (delta > 0 ? 1.15 : 1.0 / 1.15), pt.x, pt.y);
            } else if (GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT) {
                view_.offsetX += delta / 2.0;
                invalidate();
            } else {
                view_.offsetY += delta / 2.0;
                invalidate();
            }
            return 0;
        }
        case WM_KEYDOWN: onKeyDown(wParam); return 0;
        case WM_KEYUP:
            if (wParam == VK_SPACE) {
                spaceDown_ = false;
            }
            return 0;
        case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                return onSetCursor();
            }
            break;
        case WM_KILLFOCUS: spaceDown_ = false; return 0;
        default: break;
    }
    return Window::handleMessage(msg, wParam, lParam);
}

// 批注文档：拥有全部批注对象，负责编号、容量限制、命中测试、分层绘制与修改通知。
// 外部只能通过公有接口增删批注，保证编号和业务约束始终一致。
#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "Annotation.h"

class DocumentError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class DocumentObserver {
public:
    virtual ~DocumentObserver() = default;
    virtual void onDocumentChanged() = 0;
};

enum class CanvasSource {
    None,
    Sample,
    File,
    Clipboard,
};

class AnnotationDocument {
public:
    static constexpr int kMaxAnnotations = 1000;  // 与反馈格式中编号上限一致
    static constexpr int kMaxCanvasSide = 32767;  // 反馈格式坐标上限

    // 打开新画布，清空所有批注。imagePath 为空表示内置示例画布。
    void reset(SizeI canvas, std::wstring imagePath);
    void reset(SizeI canvas, std::wstring imagePath, CanvasSource source);

    // 剪贴板画布在保存项目写入配套 PNG 后，转为绑定文件来源（保留批注与 dirty 状态）。
    void bindImageFile(std::wstring imagePath);

    bool hasCanvas() const { return !canvas_.isEmpty(); }
    SizeI canvas() const { return canvas_; }
    const std::wstring& imagePath() const { return imagePath_; }
    CanvasSource source() const { return source_; }
    bool isSampleCanvas() const { return hasCanvas() && source_ == CanvasSource::Sample; }
    bool isClipboardCanvas() const { return hasCanvas() && source_ == CanvasSource::Clipboard; }

    int allocateId() { return nextId_++; }
    int peekNextId() const { return nextId_; }
    void setNextId(int next);

    size_t count() const { return items_.size(); }
    bool empty() const { return items_.empty(); }
    bool hasMosaic() const;
    bool hasMovedRegions() const;
    int embeddedImageCount() const;
    Annotation* at(size_t index) const { return items_.at(index).get(); }
    Annotation* findById(int id) const;
    int indexOf(int id) const;

    // 在 index 处插入（index 超出范围时追加）。超过容量或 id 重复时抛出 DocumentError。
    void insert(size_t index, std::unique_ptr<Annotation> annotation);
    std::unique_ptr<Annotation> remove(int id);
    std::vector<std::unique_ptr<Annotation>> removeAll();

    // 从上到下（后添加的在上层）查找命中的有几何形状的批注。
    Annotation* hitTest(PointI p, int tolerance) const;

    // 按固定层级绘制全部批注：空洞 -> 马赛克 -> 贴图 -> 框批注 -> 箭头/画笔 -> 点批注 -> 选中项高亮。
    // hideAnnotations 为真时保留贴图画面并隐藏其他批注及编号/选框/手柄。
    void render(Gdiplus::Graphics& g, const ViewTransform& view, Gdiplus::Bitmap* image, int selectedId = -1,
                float dpiScale = 1.0f, bool hideAnnotations = false) const;

    // 修改通知与“未保存”标记
    void notifyChanged();
    bool isDirty() const { return dirty_; }
    void markDirty() { dirty_ = true; }
    void markClean() { dirty_ = false; }
    void setObserver(DocumentObserver* observer) { observer_ = observer; }

private:
    void renumber();

    SizeI canvas_;
    std::wstring imagePath_;
    CanvasSource source_ = CanvasSource::None;
    std::vector<std::unique_ptr<Annotation>> items_;
    int nextId_ = 1;
    bool dirty_ = false;
    DocumentObserver* observer_ = nullptr;
};

#include "AnnotationDocument.h"

void AnnotationDocument::reset(SizeI canvas, std::wstring imagePath) {
    const CanvasSource inferredSource = imagePath.empty() ? CanvasSource::Sample : CanvasSource::File;
    reset(canvas, std::move(imagePath), inferredSource);
}

void AnnotationDocument::reset(SizeI canvas, std::wstring imagePath, CanvasSource source) {
    if (canvas.isEmpty() || canvas.width > kMaxCanvasSide || canvas.height > kMaxCanvasSide) {
        throw DocumentError("画布尺寸无效：边长必须在 1 到 32767 像素之间");
    }
    if (source == CanvasSource::None) {
        throw DocumentError("画布图片来源无效");
    }
    if (source == CanvasSource::File && imagePath.empty()) {
        throw DocumentError("文件来源的画布缺少图片路径");
    }
    canvas_ = canvas;
    source_ = source;
    if (source == CanvasSource::Sample || source == CanvasSource::Clipboard) {
        imagePath_.clear();
    } else {
        imagePath_ = std::move(imagePath);
    }
    items_.clear();
    nextId_ = 1;
    dirty_ = false;
    if (observer_ != nullptr) {
        observer_->onDocumentChanged();
    }
}

void AnnotationDocument::bindImageFile(std::wstring imagePath) {
    if (!hasCanvas()) {
        throw DocumentError("当前没有打开画布");
    }
    if (imagePath.empty()) {
        throw DocumentError("绑定的图片路径不能为空");
    }
    imagePath_ = std::move(imagePath);
    source_ = CanvasSource::File;
}

void AnnotationDocument::setNextId(int next) {
    int maxId = 0;
    for (size_t i = 0; i < items_.size(); ++i) {
        maxId = std::max(maxId, items_[i]->id());
    }
    nextId_ = std::max(next, maxId + 1);
}

Annotation* AnnotationDocument::findById(int id) const {
    const int index = indexOf(id);
    return index < 0 ? nullptr : items_[static_cast<size_t>(index)].get();
}

int AnnotationDocument::indexOf(int id) const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i]->id() == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void AnnotationDocument::insert(size_t index, std::unique_ptr<Annotation> annotation) {
    if (!annotation) {
        throw DocumentError("不能插入空批注");
    }
    if (!hasCanvas()) {
        throw DocumentError("请先打开图片或新建画布");
    }
    if (static_cast<int>(items_.size()) >= kMaxAnnotations) {
        throw DocumentError("批注数量已达上限（1000 条）");
    }
    if (findById(annotation->id()) != nullptr) {
        throw DocumentError("批注 ID 重复");
    }
    if (annotation->kind() == AnnotationKind::EmbeddedImage &&
        embeddedImageCount() >= EmbeddedImageAnnotation::kMaxPerDocument) {
        throw DocumentError("每页最多嵌入 32 张贴图");
    }
    if (annotation->id() >= nextId_) {
        nextId_ = annotation->id() + 1;
    }
    index = std::min(index, items_.size());
    items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(index), std::move(annotation));
    notifyChanged();
}

std::unique_ptr<Annotation> AnnotationDocument::remove(int id) {
    const int index = indexOf(id);
    if (index < 0) {
        return nullptr;
    }
    std::unique_ptr<Annotation> out = std::move(items_[static_cast<size_t>(index)]);
    items_.erase(items_.begin() + index);
    notifyChanged();
    return out;
}

std::vector<std::unique_ptr<Annotation>> AnnotationDocument::removeAll() {
    std::vector<std::unique_ptr<Annotation>> out;
    out.swap(items_);
    notifyChanged();
    return out;
}

bool AnnotationDocument::hasMosaic() const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i]->kind() == AnnotationKind::Mosaic) {
            return true;
        }
    }
    return false;
}

bool AnnotationDocument::hasMovedRegions() const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i]->canResetMovement()) {
            return true;
        }
    }
    return false;
}

int AnnotationDocument::embeddedImageCount() const {
    int count = 0;
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i]->kind() == AnnotationKind::EmbeddedImage) {
            ++count;
        }
    }
    return count;
}

Annotation* AnnotationDocument::hitTest(PointI p, int tolerance) const {
    // 命中优先级：点批注 -> 箭头/画笔 -> 框批注/贴图/马赛克（重叠框优先点选面积更小的组件）。
    const AnnotationKind topTiers[2][2] = {
        {AnnotationKind::Point, AnnotationKind::Point},
        {AnnotationKind::Arrow, AnnotationKind::Brush},
    };
    for (int t = 0; t < 2; ++t) {
        for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
            Annotation* a = items_[static_cast<size_t>(i)].get();
            if ((a->kind() == topTiers[t][0] || a->kind() == topTiers[t][1]) && a->hitTest(p, tolerance)) {
                return a;
            }
        }
    }
    Annotation* bestAreaHit = nullptr;
    long long bestArea = 0;
    for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
        Annotation* a = items_[static_cast<size_t>(i)].get();
        const AnnotationKind k = a->kind();
        if ((k == AnnotationKind::Region || k == AnnotationKind::EmbeddedImage || k == AnnotationKind::Mosaic) &&
            a->hitTest(p, tolerance)) {
            const long long area = a->bounds().area();
            if (bestAreaHit == nullptr || area < bestArea) {
                bestAreaHit = a;
                bestArea = area;
            }
        }
    }
    return bestAreaHit;
}

void AnnotationDocument::render(Gdiplus::Graphics& g, const ViewTransform& view, Gdiplus::Bitmap* image,
                                int selectedId, float dpiScale, bool hideAnnotations) const {
    if (hideAnnotations) {
        const PaintContext hiddenCtx{g, view, image, false, dpiScale, true};
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i]->kind() == AnnotationKind::EmbeddedImage) {
                items_[i]->paint(hiddenCtx);
            }
        }
        return;
    }

    const PaintContext normalCtx{g, view, image, false, dpiScale, false};

    // 第一遍：大爆炸留下的空洞
    for (size_t i = 0; i < items_.size(); ++i) {
        items_[i]->paintHole(normalCtx);
    }
    // 第二遍：马赛克打码（在普通批注之下）
    for (size_t i = 0; i < items_.size(); ++i) {
        const Annotation* a = items_[i].get();
        if (a->kind() == AnnotationKind::Mosaic && a->id() != selectedId) {
            a->paint(normalCtx);
        }
    }
    // 第三遍：贴图批注
    for (size_t i = 0; i < items_.size(); ++i) {
        const Annotation* a = items_[i].get();
        if (a->kind() == AnnotationKind::EmbeddedImage && a->id() != selectedId) {
            a->paint(normalCtx);
        }
    }
    // 第四遍：框批注
    for (size_t i = 0; i < items_.size(); ++i) {
        const Annotation* a = items_[i].get();
        if (a->kind() == AnnotationKind::Region && a->id() != selectedId) {
            a->paint(normalCtx);
        }
    }
    // 第五遍：箭头与画笔
    for (size_t i = 0; i < items_.size(); ++i) {
        const Annotation* a = items_[i].get();
        if ((a->kind() == AnnotationKind::Arrow || a->kind() == AnnotationKind::Brush) && a->id() != selectedId) {
            a->paint(normalCtx);
        }
    }
    // 第六遍：点批注（总在最上层）
    for (size_t i = 0; i < items_.size(); ++i) {
        const Annotation* a = items_[i].get();
        if (a->kind() == AnnotationKind::Point && a->id() != selectedId) {
            a->paint(normalCtx);
        }
    }
    // 第七遍：选中项最后绘制
    if (const Annotation* sel = findById(selectedId)) {
        const PaintContext selectedCtx{g, view, image, true, dpiScale, false};
        sel->paint(selectedCtx);
    }
}

void AnnotationDocument::renumber() {
    int n = 1;
    for (size_t i = 0; i < items_.size(); ++i) {
        items_[i]->setNumber(n++);
    }
}

void AnnotationDocument::notifyChanged() {
    renumber();
    dirty_ = true;
    if (observer_ != nullptr) {
        observer_->onDocumentChanged();
    }
}

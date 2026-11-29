#include "AnnotationDocument.h"

void AnnotationDocument::reset(SizeI canvas, std::wstring imagePath) {
    if (canvas.isEmpty() || canvas.width > kMaxCanvasSide || canvas.height > kMaxCanvasSide) {
        throw DocumentError("画布尺寸无效：边长必须在 1 到 32767 像素之间");
    }
    canvas_ = canvas;
    imagePath_ = std::move(imagePath);
    items_.clear();
    nextId_ = 1;
    dirty_ = false;
    if (listener_) {
        listener_();
    }
}

void AnnotationDocument::setNextId(int next) {
    int maxId = 0;
    for (const auto& a : items_) {
        maxId = std::max(maxId, a->id());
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

Annotation* AnnotationDocument::hitTest(PointI p, int tolerance) const {
    // 点批注画在最上层，优先命中；其次是后添加的框批注。
    for (auto it = items_.rbegin(); it != items_.rend(); ++it) {
        if ((*it)->kind() == AnnotationKind::Point && (*it)->hitTest(p, tolerance)) {
            return it->get();
        }
    }
    for (auto it = items_.rbegin(); it != items_.rend(); ++it) {
        if ((*it)->kind() == AnnotationKind::Region && (*it)->hitTest(p, tolerance)) {
            return it->get();
        }
    }
    return nullptr;
}

void AnnotationDocument::renumber() {
    int n = 1;
    for (auto& a : items_) {
        a->setNumber(n++);
    }
}

void AnnotationDocument::notifyChanged() {
    renumber();
    dirty_ = true;
    if (listener_) {
        listener_();
    }
}

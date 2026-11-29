#include "Serialization.h"

#include <set>

#include "TextUtil.h"

// ================================================================== ProjectSerializer

std::string ProjectSerializer::save(const AnnotationDocument& doc) const {
    if (!doc.hasCanvas()) {
        throw DocumentError("没有可保存的画布");
    }
    JsonValue root = JsonValue::object();
    root.set("format", kFormat);

    JsonValue image = JsonValue::object();
    image.set("sample", doc.isSampleCanvas());
    image.set("path", text::toUtf8(doc.imagePath()));
    image.set("width", doc.canvas().width);
    image.set("height", doc.canvas().height);
    root.set("image", image);
    root.set("nextId", doc.peekNextId());

    JsonValue list = JsonValue::array();
    for (size_t i = 0; i < doc.count(); ++i) {
        list.push(doc.at(i)->toProject());
    }
    root.set("annotations", list);
    return root.dump(2);
}

ProjectSerializer::LoadedProject ProjectSerializer::load(const std::string& json,
                                                         const std::wstring& projectPath) const {
    const JsonValue root = JsonValue::parse(json);
    if (root.stringOr("format", "") != kFormat) {
        throw JsonError("不是 EditHere Lite 项目文件");
    }
    const JsonValue& image = root.get("image");
    LoadedProject p;
    p.canvas = SizeI{image.get("width").asInt(), image.get("height").asInt()};
    if (p.canvas.isEmpty() || p.canvas.width > AnnotationDocument::kMaxCanvasSide ||
        p.canvas.height > AnnotationDocument::kMaxCanvasSide) {
        throw JsonError("项目中的画布尺寸无效");
    }
    if (!image.boolOr("sample", false)) {
        p.imagePath = text::toWide(image.get("path").asString());
        if (GetFileAttributesW(p.imagePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
            // 图片和项目一起被移动过：按同目录同名文件查找。
            const std::wstring sibling = text::directoryOf(projectPath) + L"\\" + text::fileName(p.imagePath);
            if (GetFileAttributesW(sibling.c_str()) == INVALID_FILE_ATTRIBUTES) {
                throw DocumentError("找不到项目引用的图片：" + text::toUtf8(p.imagePath));
            }
            p.imagePath = sibling;
        }
    }

    const JsonValue& list = root.get("annotations");
    if (!list.isArray()) {
        throw JsonError("annotations 必须是数组");
    }
    if (list.size() > static_cast<size_t>(AnnotationDocument::kMaxAnnotations)) {
        throw JsonError("批注数量超过上限");
    }
    std::set<int> ids;
    for (size_t i = 0; i < list.size(); ++i) {
        auto a = Annotation::fromProject(list.at(i), p.canvas);
        if (!ids.insert(a->id()).second) {
            throw JsonError("项目中存在重复的批注 ID");
        }
        p.annotations.push_back(std::move(a));
    }
    p.nextId = static_cast<int>(root.numberOr("nextId", 1));
    return p;
}

void ProjectSerializer::apply(LoadedProject& project, AnnotationDocument& doc) const {
    doc.reset(project.canvas, project.imagePath);
    for (auto& a : project.annotations) {
        doc.insert(doc.count(), std::move(a));
    }
    project.annotations.clear();
    doc.setNextId(project.nextId);
    doc.markClean();
}

// ================================================================== FeedbackExporter

JsonValue FeedbackExporter::build(const AnnotationDocument& doc, const std::wstring& imageFileName) const {
    JsonValue root = JsonValue::object();
    root.set("schemaVersion", kSchemaVersion);
    JsonValue tool = JsonValue::object();
    tool.set("name", "EditHere");
    tool.set("version", kToolVersion);
    root.set("tool", tool);
    root.set("annotationSpace", "result");
    if (!imageFileName.empty()) {
        root.set("image", text::toUtf8(imageFileName));
    }

    // 全局意见放在最前面，其余按添加顺序排列。
    JsonValue objects = JsonValue::array();
    for (size_t i = 0; i < doc.count(); ++i) {
        if (doc.at(i)->kind() == AnnotationKind::Global) {
            objects.push(doc.at(i)->toFeedback());
        }
    }
    for (size_t i = 0; i < doc.count(); ++i) {
        if (doc.at(i)->kind() != AnnotationKind::Global) {
            objects.push(doc.at(i)->toFeedback());
        }
    }
    root.set("objects", objects);
    return root;
}

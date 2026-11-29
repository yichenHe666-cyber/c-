// 项目文件读写与反馈 JSON 生成。
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "AnnotationDocument.h"

// 项目文件（.ehproj）：保存画布信息与全部批注，可完整还原编辑状态。
class ProjectSerializer {
public:
    static constexpr const char* kFormat = "edithere-lite-project-1";

    struct LoadedProject {
        SizeI canvas;
        std::wstring imagePath;  // 空表示示例画布
        int nextId = 1;
        std::vector<std::unique_ptr<Annotation>> annotations;
    };

    std::string save(const AnnotationDocument& doc) const;
    // 解析并校验项目文件；projectPath 用于在图片被移动时按同目录查找。
    LoadedProject load(const std::string& json, const std::wstring& projectPath) const;
    // 把解析结果装入文档（替换原有内容）。
    void apply(LoadedProject& project, AnnotationDocument& doc) const;
};

// 生成 EditHere feedback-minimal-4 格式的反馈 JSON，交给 AI 按意见修改界面。
class FeedbackExporter {
public:
    static constexpr const char* kSchemaVersion = "feedback-minimal-4";
    static constexpr const char* kToolVersion = "lite-cpp-1.0";

    JsonValue build(const AnnotationDocument& doc, const std::wstring& imageFileName) const;
};

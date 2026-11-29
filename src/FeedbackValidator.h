// 导出前的业务规则检查。错误会阻止导出，警告只做提示。
#pragma once

#include <string>
#include <vector>

#include "AnnotationDocument.h"

enum class Severity { Error, Warning };

struct ValidationIssue {
    Severity severity;
    int annotationId;  // 0 表示与具体批注无关
    std::wstring message;
};

class FeedbackValidator {
public:
    static constexpr double kDuplicateIoU = 0.8;    // 两个框重叠超过 80% 视为重复框选
    static constexpr double kMinScale = 0.2;        // 大爆炸缩放比例的合理范围
    static constexpr double kMaxScale = 5.0;

    std::vector<ValidationIssue> validate(const AnnotationDocument& doc) const;

    static bool hasErrors(const std::vector<ValidationIssue>& issues);
    static std::wstring format(const std::vector<ValidationIssue>& issues, const AnnotationDocument& doc);

private:
    void checkEach(const AnnotationDocument& doc, std::vector<ValidationIssue>& out) const;
    void checkRegion(const RegionAnnotation& r, SizeI canvas, std::vector<ValidationIssue>& out) const;
    void checkCrossRules(const AnnotationDocument& doc, std::vector<ValidationIssue>& out) const;
};

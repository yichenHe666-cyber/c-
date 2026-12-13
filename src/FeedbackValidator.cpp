#include "FeedbackValidator.h"

#include <algorithm>
#include <set>

#include "TextUtil.h"

std::vector<ValidationIssue> FeedbackValidator::validate(const AnnotationDocument& doc) const {
    std::vector<ValidationIssue> out;
    if (!doc.hasCanvas()) {
        out.push_back({Severity::Error, 0, L"尚未打开图片"});
        return out;
    }
    if (doc.empty()) {
        out.push_back({Severity::Error, 0, L"还没有任何批注，至少添加一条点批注、框批注或全局意见"});
        return out;
    }
    checkEach(doc, out);
    checkCrossRules(doc, out);
    return out;
}

void FeedbackValidator::checkEach(const AnnotationDocument& doc, std::vector<ValidationIssue>& out) const {
    const SizeI canvas = doc.canvas();
    for (size_t i = 0; i < doc.count(); ++i) {
        doc.at(i)->validateSelf(canvas, out);
    }
}

void FeedbackValidator::checkCrossRules(const AnnotationDocument& doc, std::vector<ValidationIssue>& out) const {
    int globals = 0;
    std::set<std::wstring> seenComments;
    std::vector<const RegionAnnotation*> regions;

    for (size_t i = 0; i < doc.count(); ++i) {
        const Annotation* a = doc.at(i);
        if (a->kind() == AnnotationKind::Global) {
            ++globals;
        } else if (a->kind() == AnnotationKind::Region) {
            regions.push_back(static_cast<const RegionAnnotation*>(a));
        }
        if (a->hasComment()) {
            const std::wstring key = TextUtil::trim(a->comment());
            if (!seenComments.insert(key).second) {
                out.push_back({Severity::Warning, a->id(), L"意见与另一条批注完全相同，可考虑合并"});
            }
        }
    }
    if (globals > 1) {
        out.push_back({Severity::Warning, 0, L"存在 " + std::to_wstring(globals) + L" 条全局意见，建议合并为一条"});
    }
    for (size_t i = 0; i < regions.size(); ++i) {
        for (size_t j = i + 1; j < regions.size(); ++j) {
            if (regions[i]->source().iou(regions[j]->source()) >= kDuplicateIoU) {
                out.push_back({Severity::Warning, regions[j]->id(), L"与另一个框几乎重合，疑似重复框选"});
            }
        }
    }
}

bool FeedbackValidator::hasErrors(const std::vector<ValidationIssue>& issues) {
    return std::any_of(issues.begin(), issues.end(),
                       [](const ValidationIssue& i) { return i.severity == Severity::Error; });
}

std::wstring FeedbackValidator::format(const std::vector<ValidationIssue>& issues, const AnnotationDocument& doc) {
    if (issues.empty()) {
        return L"检查通过：可以导出。";
    }
    std::wstring s;
    int errors = 0;
    int warnings = 0;
    for (size_t i = 0; i < issues.size(); ++i) {
        const ValidationIssue& item = issues[i];
        if (item.severity == Severity::Error) {
            ++errors;
            s += L"[错误] ";
        } else {
            ++warnings;
            s += L"[警告] ";
        }
        if (item.annotationId > 0) {
            if (const Annotation* a = doc.findById(item.annotationId)) {
                s += L"#" + std::to_wstring(a->number()) + L" ";
            }
        }
        s += item.message + L"\r\n";
    }
    return L"错误 " + std::to_wstring(errors) + L" 项，警告 " + std::to_wstring(warnings) + L" 项\r\n" + s;
}

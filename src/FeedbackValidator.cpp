#include "FeedbackValidator.h"

#include <map>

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
        const Annotation* a = doc.at(i);
        if (!a->hasComment()) {
            // 移动过的框即使没写意见也表达了布局修改，只给警告；其他批注必须填写意见。
            const auto* region = dynamic_cast<const RegionAnnotation*>(a);
            if (region != nullptr && region->isMoved()) {
                out.push_back({Severity::Warning, a->id(), L"已移动但未填写意见，AI 只能看到位置变化"});
            } else {
                out.push_back({Severity::Error, a->id(), L"意见为空"});
            }
        }
        if (const auto* point = dynamic_cast<const PointAnnotation*>(a)) {
            const PointI p = point->position();
            if (p.x < 0 || p.y < 0 || p.x >= canvas.width || p.y >= canvas.height) {
                out.push_back({Severity::Error, a->id(), L"点位于图片之外"});
            }
        } else if (const auto* region = dynamic_cast<const RegionAnnotation*>(a)) {
            checkRegion(*region, canvas, out);
        }
    }
}

void FeedbackValidator::checkRegion(const RegionAnnotation& r, SizeI canvas, std::vector<ValidationIssue>& out) const {
    const RectI& s = r.source();
    if (s.width() < RegionAnnotation::kMinSize || s.height() < RegionAnnotation::kMinSize) {
        out.push_back({Severity::Error, r.id(), L"框选区域过小（边长至少 4 像素）"});
    }
    if (s.x1 < 0 || s.y1 < 0 || s.x2 > canvas.width || s.y2 > canvas.height) {
        out.push_back({Severity::Error, r.id(), L"框选区域超出图片范围"});
    }
    if (r.isMoved()) {
        const double sx = r.scaleX();
        const double sy = r.scaleY();
        if (sx < kMinScale || sx > kMaxScale || sy < kMinScale || sy > kMaxScale) {
            out.push_back({Severity::Warning, r.id(), L"缩放比例过大或过小，请确认是否误操作"});
        }
    }
}

void FeedbackValidator::checkCrossRules(const AnnotationDocument& doc, std::vector<ValidationIssue>& out) const {
    int globals = 0;
    std::map<std::wstring, int> seenComments;  // 规范化后的意见 -> 首次出现的批注 ID
    std::vector<const RegionAnnotation*> regions;

    for (size_t i = 0; i < doc.count(); ++i) {
        const Annotation* a = doc.at(i);
        if (a->kind() == AnnotationKind::Global) {
            ++globals;
        }
        if (const auto* r = dynamic_cast<const RegionAnnotation*>(a)) {
            regions.push_back(r);
        }
        if (a->hasComment()) {
            const std::wstring key = text::trim(a->comment());
            auto it = seenComments.find(key);
            if (it == seenComments.end()) {
                seenComments.emplace(key, a->id());
            } else {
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
    for (const auto& i : issues) {
        if (i.severity == Severity::Error) {
            return true;
        }
    }
    return false;
}

std::wstring FeedbackValidator::format(const std::vector<ValidationIssue>& issues, const AnnotationDocument& doc) {
    if (issues.empty()) {
        return L"检查通过：可以导出。";
    }
    std::wstring s;
    int errors = 0;
    int warnings = 0;
    for (const auto& i : issues) {
        (i.severity == Severity::Error ? errors : warnings)++;
        s += i.severity == Severity::Error ? L"[错误] " : L"[警告] ";
        if (i.annotationId > 0) {
            if (const Annotation* a = doc.findById(i.annotationId)) {
                s += L"#" + std::to_wstring(a->number()) + L" ";
            }
        }
        s += i.message + L"\r\n";
    }
    return L"错误 " + std::to_wstring(errors) + L" 项，警告 " + std::to_wstring(warnings) + L" 项\r\n" + s;
}

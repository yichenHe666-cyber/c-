#include "Annotation.h"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

#include "FeedbackValidator.h"
#include "TextUtil.h"

using namespace Gdiplus;

PointI ViewTransform::toImage(int sx, int sy) const {
    return PointI(static_cast<int>(std::floor((sx - offsetX) / scale)),
                  static_cast<int>(std::floor((sy - offsetY) / scale)));
}

// ================================================================== Annotation

Annotation::Annotation(int id, std::wstring comment) : id_(id) {
    setComment(comment);
}

void Annotation::setComment(const std::wstring& comment) {
    comment_ = comment.size() > kMaxCommentLength ? comment.substr(0, kMaxCommentLength) : comment;
}

bool Annotation::hasComment() const {
    return !TextUtil::isBlank(comment_);
}

std::wstring Annotation::summary() const {
    std::wstring s = L"#" + std::to_wstring(number_) + L" [" + kindLabel() + L"] ";
    s += hasComment() ? TextUtil::ellipsize(TextUtil::trim(comment_), 40) : L"（未填写意见）";
    return s;
}

void Annotation::validateSelf(SizeI, std::vector<ValidationIssue>& out) const {
    if (!hasComment()) {
        out.push_back({Severity::Error, id_, L"意见为空"});
    }
}

JsonValue Annotation::feedbackBase(const char* kind) const {
    JsonValue o = JsonValue::object();
    o.set("id", "a" + std::to_string(id_));
    o.set("kind", kind);
    return o;
}

JsonValue Annotation::projectBase(const char* type) const {
    JsonValue o = JsonValue::object();
    o.set("type", type);
    o.set("id", id_);
    o.set("comment", TextUtil::toUtf8(comment_));
    return o;
}

JsonValue Annotation::rectToJson(const RectI& r) {
    JsonValue o = JsonValue::object();
    o.set("x1", r.x1);
    o.set("y1", r.y1);
    o.set("x2", r.x2);
    o.set("y2", r.y2);
    return o;
}

RectI Annotation::rectFromJson(const JsonValue& json) {
    return RectI(json.get("x1").asInt(), json.get("y1").asInt(), json.get("x2").asInt(), json.get("y2").asInt());
}

JsonValue Annotation::annotationTexts(const std::wstring& comment) {
    JsonValue arr = JsonValue::array();
    const std::wstring t = TextUtil::trim(comment);
    if (!t.empty()) {
        arr.push(TextUtil::toUtf8(t));
    }
    return arr;
}

double Annotation::round2(double v) {
    return std::max(0.01, std::round(v * 100.0) / 100.0);
}

void Annotation::paintBadge(Graphics& g, PointF at, Color color, float dpiScale) const {
    const REAL r = 11.0f * dpiScale;
    SolidBrush fill(color);
    Pen ring(Color(255, 255, 255, 255), 2.0f * dpiScale);
    g.FillEllipse(&fill, at.X - r, at.Y - r, r * 2, r * 2);
    g.DrawEllipse(&ring, at.X - r, at.Y - r, r * 2, r * 2);

    FontFamily family(L"Segoe UI");
    Font font(&family, 13.0f * dpiScale, FontStyleBold, UnitPixel);
    SolidBrush textBrush(Color(255, 255, 255, 255));
    StringFormat format;
    format.SetAlignment(StringAlignmentCenter);
    format.SetLineAlignment(StringAlignmentCenter);
    const std::wstring label = std::to_wstring(number_);
    g.DrawString(label.c_str(), -1, &font, RectF(at.X - r, at.Y - r, r * 2, r * 2), &format, &textBrush);
}

std::unique_ptr<Annotation> Annotation::fromProject(const JsonValue& json, SizeI canvas) {
    const std::string type = json.get("type").asString();
    const int id = json.get("id").asInt();
    const std::wstring comment = TextUtil::toWide(json.stringOr("comment", ""));
    if (id <= 0) {
        throw JsonError("annotation id must be positive");
    }
    if (type == "point") {
        const PointI p(json.get("x").asInt(), json.get("y").asInt());
        return std::make_unique<PointAnnotation>(id, p.clamped(canvas), comment);
    }
    if (type == "region") {
        const RectI source = rectFromJson(json.get("source")).clamped(canvas);
        RectI target = json.has("target") ? rectFromJson(json.get("target")) : source;
        target = target.keptInside(canvas);
        if (source.width() < RegionAnnotation::kMinSize || source.height() < RegionAnnotation::kMinSize) {
            throw JsonError("region annotation too small");
        }
        auto a = std::make_unique<RegionAnnotation>(id, source, comment);
        a->setGeometry(source, target);
        return a;
    }
    if (type == "global") {
        return std::make_unique<GlobalAnnotation>(id, comment);
    }
    throw JsonError("unknown annotation type: " + type);
}

// ================================================================== PointAnnotation

PointAnnotation::PointAnnotation(int id, PointI pos, std::wstring comment)
    : Annotation(id, std::move(comment)), pos_(pos) {}

std::wstring PointAnnotation::detailText() const {
    return L"#" + std::to_wstring(number()) + L"  " + kindLabel() + L"\r\n位置 (" + std::to_wstring(pos_.x) +
           L", " + std::to_wstring(pos_.y) + L")";
}

RectI PointAnnotation::bounds() const {
    return RectI(pos_.x - kRadius, pos_.y - kRadius, pos_.x + kRadius, pos_.y + kRadius);
}

bool PointAnnotation::hitTest(PointI p, int tolerance) const {
    const long long dx = p.x - pos_.x;
    const long long dy = p.y - pos_.y;
    const long long r = kRadius + tolerance;
    return dx * dx + dy * dy <= r * r;
}

void PointAnnotation::translate(int dx, int dy, SizeI canvas) {
    pos_ = PointI(pos_.x + dx, pos_.y + dy).clamped(canvas);
}

void PointAnnotation::paint(const PaintContext& ctx) const {
    const PointF c = ctx.view.toScreen(pos_);
    const REAL s = ctx.dpiScale;
    if (ctx.selected) {
        Pen halo(Color(255, 255, 196, 0), 4.0f * s);
        const REAL haloR = 16.0f * s;
        ctx.g.DrawEllipse(&halo, c.X - haloR, c.Y - haloR, haloR * 2.0f, haloR * 2.0f);
    }
    paintBadge(ctx.g, c, Color(235, 220, 38, 38), s);
}

void PointAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    Annotation::validateSelf(canvas, out);
    if (pos_.x < 0 || pos_.y < 0 || pos_.x >= canvas.width || pos_.y >= canvas.height) {
        out.push_back({Severity::Error, id(), L"点位于图片之外"});
    }
}

JsonValue PointAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("point");
    JsonValue p = JsonValue::object();
    p.set("x", pos_.x);
    p.set("y", pos_.y);
    o.set("point", p);
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue PointAnnotation::toProject() const {
    JsonValue o = projectBase("point");
    o.set("x", pos_.x);
    o.set("y", pos_.y);
    return o;
}

// ================================================================== RegionAnnotation

RegionAnnotation::RegionAnnotation(int id, RectI source, std::wstring comment)
    : Annotation(id, std::move(comment)), source_(source), target_(source) {}

std::wstring RegionAnnotation::detailText() const {
    std::wostringstream oss;
    oss << L"#" << number() << L"  " << kindLabel() << L"\r\n"
        << L"原区 (" << source_.x1 << L"," << source_.y1 << L") "
        << source_.width() << L"×" << source_.height();
    if (isMoved()) {
        const int dx = target_.x1 - source_.x1;
        const int dy = target_.y1 - source_.y1;
        oss << L"  位移(" << (dx >= 0 ? L"+" : L"") << dx << L"," << (dy >= 0 ? L"+" : L"") << dy << L")"
            << L" 缩放" << std::fixed << std::setprecision(2) << scaleX() << L"×" << scaleY();
    }
    return oss.str();
}

void RegionAnnotation::setGeometry(const RectI& source, const RectI& target) {
    source_ = source;
    target_ = target;
}

void RegionAnnotation::moveTarget(int dx, int dy, SizeI canvas) {
    target_ = target_.translated(dx, dy).keptInside(canvas);
}

void RegionAnnotation::resizeTarget(Handle handle, PointI to, SizeI canvas) {
    const PointI p = to.clamped(SizeI(canvas.width + 1, canvas.height + 1));
    RectI r = target_;
    switch (handle) {
        case Handle::TopLeft:
            r.x1 = std::min(p.x, r.x2 - kMinSize);
            r.y1 = std::min(p.y, r.y2 - kMinSize);
            break;
        case Handle::TopRight:
            r.x2 = std::max(p.x, r.x1 + kMinSize);
            r.y1 = std::min(p.y, r.y2 - kMinSize);
            break;
        case Handle::BottomRight:
            r.x2 = std::max(p.x, r.x1 + kMinSize);
            r.y2 = std::max(p.y, r.y1 + kMinSize);
            break;
        case Handle::BottomLeft:
            r.x1 = std::min(p.x, r.x2 - kMinSize);
            r.y2 = std::max(p.y, r.y1 + kMinSize);
            break;
        case Handle::None:
            return;
    }
    target_ = r.keptInside(canvas);
}

RegionAnnotation::Handle RegionAnnotation::hitHandle(PointI p, int tolerance) const {
    const PointI corners[4] = {PointI(target_.x1, target_.y1), PointI(target_.x2, target_.y1),
                               PointI(target_.x2, target_.y2), PointI(target_.x1, target_.y2)};
    for (int i = 0; i < 4; ++i) {
        if (std::abs(p.x - corners[i].x) <= tolerance && std::abs(p.y - corners[i].y) <= tolerance) {
            return static_cast<Handle>(i);
        }
    }
    return Handle::None;
}

double RegionAnnotation::scaleX() const {
    return source_.width() > 0 ? static_cast<double>(target_.width()) / source_.width() : 1.0;
}

double RegionAnnotation::scaleY() const {
    return source_.height() > 0 ? static_cast<double>(target_.height()) / source_.height() : 1.0;
}

double RegionAnnotation::displacement() const {
    if (!isMoved()) {
        return 0.0;
    }
    const double dx = target_.center().x - source_.center().x;
    const double dy = target_.center().y - source_.center().y;
    return std::sqrt(dx * dx + dy * dy);
}

bool RegionAnnotation::hitTest(PointI p, int tolerance) const {
    return target_.inflated(tolerance).contains(p);
}

void RegionAnnotation::translate(int dx, int dy, SizeI canvas) {
    // 未移动时整体平移批注框；已移动时源区域固定（它描述原图内容），只平移目标。
    if (!isMoved()) {
        source_ = source_.translated(dx, dy).keptInside(canvas);
        target_ = source_;
    } else {
        moveTarget(dx, dy, canvas);
    }
}

void RegionAnnotation::paintHole(const PaintContext& ctx) const {
    if (!isMoved()) {
        return;
    }
    const RectF hole = ctx.view.toScreen(source_);
    HatchBrush hatch(HatchStyleBackwardDiagonal, Color(110, 120, 120, 120), Color(200, 235, 235, 235));
    ctx.g.FillRectangle(&hatch, hole);
}

void RegionAnnotation::paint(const PaintContext& ctx) const {
    const RectF dst = ctx.view.toScreen(target_);
    const Color accent = isMoved() ? Color(255, 234, 120, 20) : Color(255, 37, 99, 235);
    const REAL s = ctx.dpiScale;

    if (isMoved()) {
        if (ctx.image != nullptr) {
            ctx.g.DrawImage(ctx.image, dst, static_cast<REAL>(source_.x1), static_cast<REAL>(source_.y1),
                            static_cast<REAL>(source_.width()), static_cast<REAL>(source_.height()), UnitPixel);
        }
        Pen dashed(Color(200, 90, 90, 90), 1.5f * s);
        dashed.SetDashStyle(DashStyleDash);
        ctx.g.DrawRectangle(&dashed, ctx.view.toScreen(source_));

        Pen arrow(Color(220, 234, 120, 20), 2.0f * s);
        AdjustableArrowCap cap(5.0f, 5.0f, TRUE);
        arrow.SetCustomEndCap(&cap);
        ctx.g.DrawLine(&arrow, ctx.view.toScreen(source_.center()), ctx.view.toScreen(target_.center()));
    } else {
        SolidBrush tint(Color(36, 37, 99, 235));
        ctx.g.FillRectangle(&tint, dst);
    }

    Pen border(accent, (ctx.selected ? 3.0f : 2.0f) * s);
    ctx.g.DrawRectangle(&border, dst);

    if (ctx.selected) {
        SolidBrush handleFill(Color(255, 255, 255, 255));
        Pen handlePen(accent, 1.5f * s);
        const REAL hs = 4.0f * s;
        const REAL hSize = 8.0f * s;
        const PointF corners[4] = {PointF(dst.X, dst.Y), PointF(dst.X + dst.Width, dst.Y),
                                   PointF(dst.X + dst.Width, dst.Y + dst.Height), PointF(dst.X, dst.Y + dst.Height)};
        for (int i = 0; i < 4; ++i) {
            ctx.g.FillRectangle(&handleFill, corners[i].X - hs, corners[i].Y - hs, hSize, hSize);
            ctx.g.DrawRectangle(&handlePen, corners[i].X - hs, corners[i].Y - hs, hSize, hSize);
        }
    }
    paintBadge(ctx.g, PointF(dst.X, dst.Y), accent, s);
}

void RegionAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    if (!hasComment()) {
        // 移动过的框即使没写意见也表达了布局修改，只给警告；其他批注必须填写意见。
        if (isMoved()) {
            out.push_back({Severity::Warning, id(), L"已移动但未填写意见，AI 只能看到位置变化"});
        } else {
            out.push_back({Severity::Error, id(), L"意见为空"});
        }
    }
    if (source_.width() < kMinSize || source_.height() < kMinSize) {
        out.push_back({Severity::Error, id(), L"框选区域过小（边长至少 4 像素）"});
    }
    if (source_.x1 < 0 || source_.y1 < 0 || source_.x2 > canvas.width || source_.y2 > canvas.height) {
        out.push_back({Severity::Error, id(), L"框选区域超出图片范围"});
    }
    if (isMoved()) {
        const double sx = scaleX();
        const double sy = scaleY();
        if (sx < FeedbackValidator::kMinScale || sx > FeedbackValidator::kMaxScale ||
            sy < FeedbackValidator::kMinScale || sy > FeedbackValidator::kMaxScale) {
            out.push_back({Severity::Warning, id(), L"缩放比例过大或过小，请确认是否误操作"});
        }
    }
}

JsonValue RegionAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("region");
    o.set("source", rectToJson(source_));
    o.set("annotations", annotationTexts(comment()));
    if (isMoved()) {
        JsonValue m = JsonValue::object();
        m.set("rect", rectToJson(target_));
        m.set("dx", target_.x1 - source_.x1);
        m.set("dy", target_.y1 - source_.y1);
        const double sx = round2(scaleX());
        const double sy = round2(scaleY());
        if (sx != 1.0) {
            m.set("scaleX", sx);
        }
        if (sy != 1.0) {
            m.set("scaleY", sy);
        }
        o.set("movement", m);
    }
    return o;
}

JsonValue RegionAnnotation::toProject() const {
    JsonValue o = projectBase("region");
    o.set("source", rectToJson(source_));
    o.set("target", rectToJson(target_));
    return o;
}

// ================================================================== GlobalAnnotation

GlobalAnnotation::GlobalAnnotation(int id, std::wstring comment) : Annotation(id, std::move(comment)) {}

std::wstring GlobalAnnotation::detailText() const {
    return L"#" + std::to_wstring(number()) + L"  " + kindLabel() + L"\r\n作用于整张画面的总体要求";
}

JsonValue GlobalAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("global");
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue GlobalAnnotation::toProject() const {
    return projectBase("global");
}

#include "Annotation.h"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

#include "FeedbackValidator.h"
#include "TextUtil.h"

using namespace Gdiplus;

namespace {

double distanceToSegmentSq(PointI p, PointI a, PointI b) {
    const double vx = static_cast<double>(b.x - a.x);
    const double vy = static_cast<double>(b.y - a.y);
    const double wx = static_cast<double>(p.x - a.x);
    const double wy = static_cast<double>(p.y - a.y);
    const double lenSq = vx * vx + vy * vy;
    if (lenSq <= 0.0) {
        return wx * wx + wy * wy;
    }
    const double t = std::clamp((wx * vx + wy * vy) / lenSq, 0.0, 1.0);
    const double dx = wx - t * vx;
    const double dy = wy - t * vy;
    return dx * dx + dy * dy;
}

PointI clampRigidTranslation(const RectI& bounds, int dx, int dy, SizeI canvas) {
    const int maxX = std::max(0, canvas.width - 1);
    const int maxY = std::max(0, canvas.height - 1);
    const int minDx = -bounds.x1;
    const int maxDx = maxX - bounds.x2;
    const int minDy = -bounds.y1;
    const int maxDy = maxY - bounds.y2;
    const int cx = (minDx <= maxDx) ? clampInt(dx, minDx, maxDx) : 0;
    const int cy = (minDy <= maxDy) ? clampInt(dy, minDy, maxDy) : 0;
    return PointI(cx, cy);
}

}  // namespace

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
    if (type == "arrow") {
        const JsonValue& s = json.get("start");
        const JsonValue& e = json.get("end");
        const PointI start = PointI(s.get("x").asInt(), s.get("y").asInt()).clamped(canvas);
        const PointI end = PointI(e.get("x").asInt(), e.get("y").asInt()).clamped(canvas);
        return std::make_unique<ArrowAnnotation>(id, start, end, comment);
    }
    if (type == "brush") {
        const JsonValue& ptsJson = json.get("points");
        if (!ptsJson.isArray() || ptsJson.size() < 2) {
            throw JsonError("brush annotation requires at least 2 points");
        }
        std::vector<PointI> pts;
        pts.reserve(std::min(ptsJson.size(), BrushAnnotation::kMaxPoints));
        for (size_t i = 0; i < ptsJson.size() && i < BrushAnnotation::kMaxPoints; ++i) {
            const JsonValue& item = ptsJson.at(i);
            pts.push_back(PointI(item.at(0).asInt(), item.at(1).asInt()).clamped(canvas));
        }
        return std::make_unique<BrushAnnotation>(id, std::move(pts), comment);
    }
    if (type == "mosaic") {
        const RectI rect = rectFromJson(json.get("rect")).clamped(canvas);
        if (rect.width() < MosaicAnnotation::kMinSize || rect.height() < MosaicAnnotation::kMinSize) {
            throw JsonError("mosaic annotation too small");
        }
        const int blockSize = static_cast<int>(json.numberOr("blockSize", MosaicAnnotation::kDefaultBlockSize));
        return std::make_unique<MosaicAnnotation>(id, rect, blockSize, comment);
    }
    if (type == "embeddedImage") {
        const RectI rect = rectFromJson(json.get("rect")).keptInside(canvas);
        if (rect.width() < EmbeddedImageAnnotation::kMinSize || rect.height() < EmbeddedImageAnnotation::kMinSize) {
            throw JsonError("embedded image annotation too small");
        }
        const std::wstring path = TextUtil::toWide(json.stringOr("path", ""));
        const std::wstring name = TextUtil::toWide(json.stringOr("name", ""));
        const SizeI nat(static_cast<int>(json.numberOr("naturalWidth", rect.width())),
                        static_cast<int>(json.numberOr("naturalHeight", rect.height())));
        const double rot = json.numberOr("rotation", 0.0);
        return std::make_unique<EmbeddedImageAnnotation>(id, path, name, nat, rect, rot, nullptr, comment);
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

RegionAnnotation::Handle RegionAnnotation::hitRectHandle(const RectI& rect, PointI p, int tolerance) {
    const int mx = (rect.x1 + rect.x2) / 2;
    const int my = (rect.y1 + rect.y2) / 2;
    const PointI pts[8] = {
        PointI(rect.x1, rect.y1), PointI(rect.x2, rect.y1), PointI(rect.x2, rect.y2), PointI(rect.x1, rect.y2),
        PointI(mx, rect.y1),      PointI(rect.x2, my),      PointI(mx, rect.y2),      PointI(rect.x1, my),
    };
    for (int i = 0; i < 8; ++i) {
        if (std::abs(p.x - pts[i].x) <= tolerance && std::abs(p.y - pts[i].y) <= tolerance) {
            return static_cast<Handle>(i);
        }
    }
    return Handle::None;
}

RectI RegionAnnotation::resizeRect(const RectI& base, Handle handle, PointI to, SizeI canvas, int minSize,
                                   bool keepAspect) {
    if (handle == Handle::None) {
        return base;
    }
    const PointI p = to.clamped(SizeI(canvas.width + 1, canvas.height + 1));
    if (!keepAspect || base.width() <= 0 || base.height() <= 0) {
        RectI r = base;
        switch (handle) {
            case Handle::TopLeft:
                r.x1 = std::min(p.x, r.x2 - minSize);
                r.y1 = std::min(p.y, r.y2 - minSize);
                break;
            case Handle::TopRight:
                r.x2 = std::max(p.x, r.x1 + minSize);
                r.y1 = std::min(p.y, r.y2 - minSize);
                break;
            case Handle::BottomRight:
                r.x2 = std::max(p.x, r.x1 + minSize);
                r.y2 = std::max(p.y, r.y1 + minSize);
                break;
            case Handle::BottomLeft:
                r.x1 = std::min(p.x, r.x2 - minSize);
                r.y2 = std::max(p.y, r.y1 + minSize);
                break;
            case Handle::Top: r.y1 = std::min(p.y, r.y2 - minSize); break;
            case Handle::Right: r.x2 = std::max(p.x, r.x1 + minSize); break;
            case Handle::Bottom: r.y2 = std::max(p.y, r.y1 + minSize); break;
            case Handle::Left: r.x1 = std::min(p.x, r.x2 - minSize); break;
            case Handle::None: return base;
        }
        return r.keptInside(canvas);
    }

    const double w0 = static_cast<double>(base.width());
    const double h0 = static_cast<double>(base.height());
    const double minScale = std::max(minSize / w0, minSize / h0);
    const bool isHorizEdge = (handle == Handle::Left || handle == Handle::Right);
    const bool isVertEdge = (handle == Handle::Top || handle == Handle::Bottom);
    if (isHorizEdge || isVertEdge) {
        const double cx = (base.x1 + base.x2) / 2.0;
        const double cy = (base.y1 + base.y2) / 2.0;
        const double desiredW = handle == Handle::Left ? (base.x2 - p.x) : (p.x - base.x1);
        const double desiredH = handle == Handle::Top ? (base.y2 - p.y) : (p.y - base.y1);
        const double maxW =
            isHorizEdge ? (handle == Handle::Left ? base.x2 : canvas.width - base.x1)
                        : std::min(cx, canvas.width - cx) * 2.0;
        const double maxH =
            isVertEdge ? (handle == Handle::Top ? base.y2 : canvas.height - base.y1)
                       : std::min(cy, canvas.height - cy) * 2.0;
        const double maxScale = std::max(minScale, std::min(maxW / w0, maxH / h0));
        const double rawScale = isHorizEdge ? (desiredW / w0) : (desiredH / h0);
        const double s = std::clamp(rawScale, minScale, maxScale);
        const int nw = std::max(minSize, static_cast<int>(std::lround(w0 * s)));
        const int nh = std::max(minSize, static_cast<int>(std::lround(h0 * s)));
        if (handle == Handle::Left) {
            const int y1 = static_cast<int>(std::lround(cy - nh / 2.0));
            return RectI(base.x2 - nw, y1, base.x2, y1 + nh).clamped(canvas);
        }
        if (handle == Handle::Right) {
            const int y1 = static_cast<int>(std::lround(cy - nh / 2.0));
            return RectI(base.x1, y1, base.x1 + nw, y1 + nh).clamped(canvas);
        }
        const int x1 = static_cast<int>(std::lround(cx - nw / 2.0));
        return handle == Handle::Top ? RectI(x1, base.y2 - nh, x1 + nw, base.y2).clamped(canvas)
                                     : RectI(x1, base.y1, x1 + nw, base.y1 + nh).clamped(canvas);
    }

    const int ax = (handle == Handle::TopLeft || handle == Handle::BottomLeft) ? base.x2 : base.x1;
    const int ay = (handle == Handle::TopLeft || handle == Handle::TopRight) ? base.y2 : base.y1;
    const int dirX = (handle == Handle::TopLeft || handle == Handle::BottomLeft) ? -1 : 1;
    const int dirY = (handle == Handle::TopLeft || handle == Handle::TopRight) ? -1 : 1;
    const double maxW = dirX < 0 ? ax : (canvas.width - ax);
    const double maxH = dirY < 0 ? ay : (canvas.height - ay);
    const double maxScale = std::max(minScale, std::min(maxW / w0, maxH / h0));
    const double reqScale = std::max((dirX * (p.x - ax)) / w0, (dirY * (p.y - ay)) / h0);
    const double s = std::clamp(reqScale, minScale, maxScale);
    const int nw = std::max(minSize, static_cast<int>(std::lround(w0 * s)));
    const int nh = std::max(minSize, static_cast<int>(std::lround(h0 * s)));
    const int x1 = dirX < 0 ? ax - nw : ax;
    const int y1 = dirY < 0 ? ay - nh : ay;
    return RectI(x1, y1, x1 + nw, y1 + nh).clamped(canvas);
}

void RegionAnnotation::paintRectHandles(Graphics& g, const RectF& dst, Color accent, float dpiScale) {
    SolidBrush handleFill(Color(255, 255, 255, 255));
    Pen handlePen(accent, 1.5f * dpiScale);
    const REAL hs = 4.0f * dpiScale;
    const REAL hSize = 8.0f * dpiScale;
    const REAL mx = dst.X + dst.Width * 0.5f;
    const REAL my = dst.Y + dst.Height * 0.5f;
    const PointF pts[8] = {
        PointF(dst.X, dst.Y), PointF(dst.X + dst.Width, dst.Y), PointF(dst.X + dst.Width, dst.Y + dst.Height),
        PointF(dst.X, dst.Y + dst.Height), PointF(mx, dst.Y), PointF(dst.X + dst.Width, my),
        PointF(mx, dst.Y + dst.Height), PointF(dst.X, my),
    };
    for (int i = 0; i < 8; ++i) {
        g.FillRectangle(&handleFill, pts[i].X - hs, pts[i].Y - hs, hSize, hSize);
        g.DrawRectangle(&handlePen, pts[i].X - hs, pts[i].Y - hs, hSize, hSize);
    }
}

void RegionAnnotation::resizeTarget(Handle handle, PointI to, SizeI canvas, bool keepAspect) {
    target_ = resizeRect(target_, handle, to, canvas, kMinSize, keepAspect);
}

RegionAnnotation::Handle RegionAnnotation::hitHandle(PointI p, int tolerance) const {
    return hitRectHandle(target_, p, tolerance);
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
        paintRectHandles(ctx.g, dst, accent, s);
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

// ================================================================== ArrowAnnotation

ArrowAnnotation::ArrowAnnotation(int id, PointI start, PointI end, std::wstring comment)
    : Annotation(id, std::move(comment)), start_(start), end_(end) {}

void ArrowAnnotation::setEndpoints(PointI start, PointI end, SizeI canvas) {
    start_ = start.clamped(canvas);
    end_ = end.clamped(canvas);
}

std::wstring ArrowAnnotation::detailText() const {
    return L"#" + std::to_wstring(number()) + L"  " + kindLabel() + L"\r\n从 (" + std::to_wstring(start_.x) +
           L", " + std::to_wstring(start_.y) + L") 指向 (" + std::to_wstring(end_.x) + L", " +
           std::to_wstring(end_.y) + L")";
}

RectI ArrowAnnotation::bounds() const {
    return RectI::fromPoints(start_, end_);
}

bool ArrowAnnotation::hitTest(PointI p, int tolerance) const {
    const double r = static_cast<double>(tolerance + 6);
    return distanceToSegmentSq(p, start_, end_) <= r * r;
}

void ArrowAnnotation::translate(int dx, int dy, SizeI canvas) {
    const PointI delta = clampRigidTranslation(bounds(), dx, dy, canvas);
    start_ = PointI(start_.x + delta.x, start_.y + delta.y).clamped(canvas);
    end_ = PointI(end_.x + delta.x, end_.y + delta.y).clamped(canvas);
}

void ArrowAnnotation::paint(const PaintContext& ctx) const {
    const PointF sPt = ctx.view.toScreen(start_);
    const PointF ePt = ctx.view.toScreen(end_);
    const REAL sc = ctx.dpiScale;
    const Color color(240, 239, 68, 68);

    if (ctx.selected) {
        Pen halo(Color(190, 255, 196, 0), 7.0f * sc);
        halo.SetStartCap(LineCapRound);
        halo.SetEndCap(LineCapRound);
        ctx.g.DrawLine(&halo, sPt, ePt);
    }

    Pen pen(color, (ctx.selected ? 4.0f : 3.0f) * sc);
    pen.SetStartCap(LineCapRound);
    AdjustableArrowCap cap(6.0f, 5.0f, TRUE);
    pen.SetCustomEndCap(&cap);
    ctx.g.DrawLine(&pen, sPt, ePt);

    if (ctx.selected) {
        SolidBrush knobFill(Color(255, 255, 255, 255));
        Pen knobPen(color, 1.5f * sc);
        const REAL kr = 4.0f * sc;
        ctx.g.FillEllipse(&knobFill, sPt.X - kr, sPt.Y - kr, kr * 2.0f, kr * 2.0f);
        ctx.g.DrawEllipse(&knobPen, sPt.X - kr, sPt.Y - kr, kr * 2.0f, kr * 2.0f);
        ctx.g.FillEllipse(&knobFill, ePt.X - kr, ePt.Y - kr, kr * 2.0f, kr * 2.0f);
        ctx.g.DrawEllipse(&knobPen, ePt.X - kr, ePt.Y - kr, kr * 2.0f, kr * 2.0f);
    }
    paintBadge(ctx.g, sPt, color, sc);
}

void ArrowAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    Annotation::validateSelf(canvas, out);
    const long long dx = static_cast<long long>(end_.x) - start_.x;
    const long long dy = static_cast<long long>(end_.y) - start_.y;
    if (dx * dx + dy * dy < static_cast<long long>(kMinLength) * kMinLength) {
        out.push_back({Severity::Error, id(), L"箭头长度过短"});
    }
    if (start_.x < 0 || start_.y < 0 || start_.x >= canvas.width || start_.y >= canvas.height ||
        end_.x < 0 || end_.y < 0 || end_.x >= canvas.width || end_.y >= canvas.height) {
        out.push_back({Severity::Error, id(), L"箭头端点位于图片之外"});
    }
}

JsonValue ArrowAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("arrow");
    JsonValue s = JsonValue::object();
    s.set("x", start_.x);
    s.set("y", start_.y);
    JsonValue e = JsonValue::object();
    e.set("x", end_.x);
    e.set("y", end_.y);
    o.set("start", s);
    o.set("end", e);
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue ArrowAnnotation::toProject() const {
    JsonValue o = projectBase("arrow");
    JsonValue s = JsonValue::object();
    s.set("x", start_.x);
    s.set("y", start_.y);
    JsonValue e = JsonValue::object();
    e.set("x", end_.x);
    e.set("y", end_.y);
    o.set("start", s);
    o.set("end", e);
    return o;
}

// ================================================================== BrushAnnotation

BrushAnnotation::BrushAnnotation(int id, std::vector<PointI> points, std::wstring comment)
    : Annotation(id, std::move(comment)), points_(std::move(points)) {
    if (points_.size() > kMaxPoints) {
        points_.resize(kMaxPoints);
    }
}

std::wstring BrushAnnotation::detailText() const {
    const RectI b = bounds();
    return L"#" + std::to_wstring(number()) + L"  " + kindLabel() + L"\r\n轨迹 " +
           std::to_wstring(points_.size()) + L" 点  范围 (" + std::to_wstring(b.x1) + L"," +
           std::to_wstring(b.y1) + L") " + std::to_wstring(b.width()) + L"×" + std::to_wstring(b.height());
}

RectI BrushAnnotation::bounds() const {
    if (points_.empty()) {
        return RectI();
    }
    int minX = points_[0].x;
    int maxX = minX;
    int minY = points_[0].y;
    int maxY = minY;
    for (size_t i = 1; i < points_.size(); ++i) {
        minX = std::min(minX, points_[i].x);
        maxX = std::max(maxX, points_[i].x);
        minY = std::min(minY, points_[i].y);
        maxY = std::max(maxY, points_[i].y);
    }
    return RectI(minX, minY, maxX, maxY);
}

bool BrushAnnotation::hitTest(PointI p, int tolerance) const {
    if (points_.empty()) {
        return false;
    }
    const int margin = tolerance + 6;
    if (!bounds().inflated(margin).contains(p)) {
        return false;
    }
    const double rSq = static_cast<double>(margin) * margin;
    if (points_.size() == 1) {
        return distanceToSegmentSq(p, points_[0], points_[0]) <= rSq;
    }
    for (size_t i = 0; i + 1 < points_.size(); ++i) {
        if (distanceToSegmentSq(p, points_[i], points_[i + 1]) <= rSq) {
            return true;
        }
    }
    return false;
}

void BrushAnnotation::translate(int dx, int dy, SizeI canvas) {
    if (points_.empty()) {
        return;
    }
    const PointI delta = clampRigidTranslation(bounds(), dx, dy, canvas);
    for (PointI& pt : points_) {
        pt = PointI(pt.x + delta.x, pt.y + delta.y).clamped(canvas);
    }
}

void BrushAnnotation::paint(const PaintContext& ctx) const {
    if (points_.empty()) {
        return;
    }
    const REAL sc = ctx.dpiScale;
    const Color color(235, 168, 85, 247);
    std::vector<PointF> screenPts;
    screenPts.reserve(points_.size());
    for (const PointI& pt : points_) {
        screenPts.push_back(ctx.view.toScreen(pt));
    }

    if (ctx.selected) {
        Pen boxPen(Color(200, 255, 196, 0), 1.5f * sc);
        boxPen.SetDashStyle(DashStyleDash);
        ctx.g.DrawRectangle(&boxPen, ctx.view.toScreen(bounds()));
    }

    if (screenPts.size() >= 2) {
        if (ctx.selected) {
            Pen halo(Color(180, 255, 196, 0), 7.0f * sc);
            halo.SetLineJoin(LineJoinRound);
            halo.SetStartCap(LineCapRound);
            halo.SetEndCap(LineCapRound);
            ctx.g.DrawLines(&halo, screenPts.data(), static_cast<INT>(screenPts.size()));
        }
        Pen pen(color, (ctx.selected ? 4.0f : 3.0f) * sc);
        pen.SetLineJoin(LineJoinRound);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        ctx.g.DrawLines(&pen, screenPts.data(), static_cast<INT>(screenPts.size()));
    }
    paintBadge(ctx.g, screenPts.front(), color, sc);
}

void BrushAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    Annotation::validateSelf(canvas, out);
    if (points_.size() < 2) {
        out.push_back({Severity::Error, id(), L"画笔轨迹点数不足"});
        return;
    }
    for (const PointI& pt : points_) {
        if (pt.x < 0 || pt.y < 0 || pt.x >= canvas.width || pt.y >= canvas.height) {
            out.push_back({Severity::Error, id(), L"画笔轨迹超出图片范围"});
            break;
        }
    }
}

JsonValue BrushAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("brush");
    o.set("bounds", rectToJson(bounds()));
    JsonValue arr = JsonValue::array();
    for (const PointI& pt : points_) {
        JsonValue pair = JsonValue::array();
        pair.push(pt.x);
        pair.push(pt.y);
        arr.push(pair);
    }
    o.set("points", arr);
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue BrushAnnotation::toProject() const {
    JsonValue o = projectBase("brush");
    JsonValue arr = JsonValue::array();
    for (const PointI& pt : points_) {
        JsonValue pair = JsonValue::array();
        pair.push(pt.x);
        pair.push(pt.y);
        arr.push(pair);
    }
    o.set("points", arr);
    return o;
}

// ================================================================== MosaicAnnotation

MosaicAnnotation::MosaicAnnotation(int id, RectI rect, int blockSize, std::wstring comment)
    : Annotation(id, std::move(comment)), rect_(rect), blockSize_(clampInt(blockSize, 4, 64)) {}

std::wstring MosaicAnnotation::detailText() const {
    return L"#" + std::to_wstring(number()) + L"  " + kindLabel() + L"\r\n区域 (" + std::to_wstring(rect_.x1) +
           L"," + std::to_wstring(rect_.y1) + L") " + std::to_wstring(rect_.width()) + L"×" +
           std::to_wstring(rect_.height()) + L"  块大小 " + std::to_wstring(blockSize_) + L"px";
}

bool MosaicAnnotation::hitTest(PointI p, int tolerance) const {
    return rect_.inflated(tolerance).contains(p);
}

void MosaicAnnotation::translate(int dx, int dy, SizeI canvas) {
    rect_ = rect_.translated(dx, dy).keptInside(canvas);
}

void MosaicAnnotation::paintMosaicBlocks(Graphics& g, const ViewTransform& view, Bitmap* image) const {
    if (image == nullptr || rect_.isEmpty()) {
        return;
    }
    const int imgW = static_cast<int>(image->GetWidth());
    const int imgH = static_cast<int>(image->GetHeight());
    const RectI clipped = rect_.intersected(RectI(0, 0, imgW, imgH));
    if (clipped.isEmpty()) {
        return;
    }

    BitmapData bd{};
    const Rect lockRc(clipped.x1, clipped.y1, clipped.width(), clipped.height());
    if (image->LockBits(&lockRc, ImageLockModeRead, PixelFormat32bppARGB, &bd) != Ok) {
        return;
    }

    const SmoothingMode prevSmooth = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeNone);
    const auto* scan0 = static_cast<const BYTE*>(bd.Scan0);

    for (int by = clipped.y1; by < clipped.y2; by += blockSize_) {
        const int by2 = std::min(by + blockSize_, clipped.y2);
        for (int bx = clipped.x1; bx < clipped.x2; bx += blockSize_) {
            const int bx2 = std::min(bx + blockSize_, clipped.x2);
            long long sumB = 0;
            long long sumG = 0;
            long long sumR = 0;
            long long sumA = 0;
            int count = 0;

            for (int y = by; y < by2; ++y) {
                const BYTE* row = scan0 + static_cast<std::ptrdiff_t>(y - clipped.y1) * bd.Stride;
                for (int x = bx; x < bx2; ++x) {
                    const int off = (x - clipped.x1) * 4;
                    sumB += row[off + 0];
                    sumG += row[off + 1];
                    sumR += row[off + 2];
                    sumA += row[off + 3];
                    ++count;
                }
            }
            if (count > 0) {
                const Color cellColor(static_cast<BYTE>(sumA / count), static_cast<BYTE>(sumR / count),
                                      static_cast<BYTE>(sumG / count), static_cast<BYTE>(sumB / count));
                SolidBrush brush(cellColor);
                g.FillRectangle(&brush, view.toScreen(RectI(bx, by, bx2, by2)));
            }
        }
    }

    g.SetSmoothingMode(prevSmooth);
    image->UnlockBits(&bd);
}

void MosaicAnnotation::paint(const PaintContext& ctx) const {
    paintMosaicBlocks(ctx.g, ctx.view, ctx.image);

    const RectF dst = ctx.view.toScreen(rect_);
    const REAL sc = ctx.dpiScale;
    const Color accent = ctx.selected ? Color(255, 245, 158, 11) : Color(220, 71, 85, 105);
    Pen border(accent, (ctx.selected ? 2.5f : 1.5f) * sc);
    border.SetDashStyle(DashStyleDash);
    ctx.g.DrawRectangle(&border, dst);

    if (ctx.selected) {
        SolidBrush handleFill(Color(255, 255, 255, 255));
        Pen handlePen(accent, 1.5f * sc);
        const REAL hs = 4.0f * sc;
        const REAL hSize = 8.0f * sc;
        const PointF corners[4] = {PointF(dst.X, dst.Y), PointF(dst.X + dst.Width, dst.Y),
                                   PointF(dst.X + dst.Width, dst.Y + dst.Height), PointF(dst.X, dst.Y + dst.Height)};
        for (int i = 0; i < 4; ++i) {
            ctx.g.FillRectangle(&handleFill, corners[i].X - hs, corners[i].Y - hs, hSize, hSize);
            ctx.g.DrawRectangle(&handlePen, corners[i].X - hs, corners[i].Y - hs, hSize, hSize);
        }
    }
    paintBadge(ctx.g, PointF(dst.X, dst.Y), Color(235, 71, 85, 105), sc);
}

void MosaicAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    if (rect_.width() < kMinSize || rect_.height() < kMinSize) {
        out.push_back({Severity::Error, id(), L"马赛克区域过小（边长至少 4 像素）"});
    }
    if (rect_.x1 < 0 || rect_.y1 < 0 || rect_.x2 > canvas.width || rect_.y2 > canvas.height) {
        out.push_back({Severity::Error, id(), L"马赛克区域超出图片范围"});
    }
}

JsonValue MosaicAnnotation::toFeedback() const {
    JsonValue o = feedbackBase("mosaic");
    o.set("rect", rectToJson(rect_));
    o.set("blockSize", blockSize_);
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue MosaicAnnotation::toProject() const {
    JsonValue o = projectBase("mosaic");
    o.set("rect", rectToJson(rect_));
    o.set("blockSize", blockSize_);
    return o;
}

// ================================================================== EmbeddedImageAnnotation

namespace {

constexpr double kPi = 3.14159265358979323846;

double round4(double v) {
    return std::round(v * 10000.0) / 10000.0;
}

}  // namespace

EmbeddedImageAnnotation::EmbeddedImageAnnotation(int id, std::wstring imagePath, std::wstring name, SizeI naturalSize,
                                                 RectI rect, double rotationDeg, std::shared_ptr<Bitmap> bitmap,
                                                 std::wstring comment)
    : Annotation(id, std::move(comment)),
      imagePath_(std::move(imagePath)),
      name_(name.empty() ? FileUtil::fileName(imagePath_) : std::move(name)),
      naturalSize_(naturalSize),
      rect_(rect),
      rotationDeg_(normalizeRotation(rotationDeg)),
      bitmap_(std::move(bitmap)) {}

double EmbeddedImageAnnotation::normalizeRotation(double deg) {
    double a = std::fmod(deg, 360.0);
    if (a <= -180.0) {
        a += 360.0;
    } else if (a > 180.0) {
        a -= 360.0;
    }
    a = std::round(a * 100.0) / 100.0;
    return std::abs(a) < 0.01 ? 0.0 : a;
}

void EmbeddedImageAnnotation::setRotationDeg(double deg, bool snap15) {
    if (snap15) {
        deg = std::round(deg / 15.0) * 15.0;
    }
    rotationDeg_ = normalizeRotation(deg);
}

void EmbeddedImageAnnotation::resize(RegionAnnotation::Handle handle, PointI to, SizeI canvas, bool keepAspect) {
    const PointI localTo = mapPointToLocal(to);
    rect_ = RegionAnnotation::resizeRect(rect_, handle, localTo, canvas, kMinSize, keepAspect);
}

PointI EmbeddedImageAnnotation::mapPointToLocal(PointI p) const {
    if (std::abs(rotationDeg_) < 0.01) {
        return p;
    }
    const double cx = (rect_.x1 + rect_.x2) / 2.0;
    const double cy = (rect_.y1 + rect_.y2) / 2.0;
    const double rad = -rotationDeg_ * kPi / 180.0;
    const double dx = p.x - cx;
    const double dy = p.y - cy;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    return PointI(static_cast<int>(std::lround(cx + dx * c - dy * s)),
                  static_cast<int>(std::lround(cy + dx * s + dy * c)));
}

PointI EmbeddedImageAnnotation::mapLocalToCanvas(double lx, double ly) const {
    if (std::abs(rotationDeg_) < 0.01) {
        return PointI(static_cast<int>(std::lround(lx)), static_cast<int>(std::lround(ly)));
    }
    const double cx = (rect_.x1 + rect_.x2) / 2.0;
    const double cy = (rect_.y1 + rect_.y2) / 2.0;
    const double rad = rotationDeg_ * kPi / 180.0;
    const double dx = lx - cx;
    const double dy = ly - cy;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    return PointI(static_cast<int>(std::lround(cx + dx * c - dy * s)),
                  static_cast<int>(std::lround(cy + dx * s + dy * c)));
}

PointI EmbeddedImageAnnotation::rotateHandlePos(double viewScale, float dpiScale) const {
    const double offset = 24.0 * dpiScale / std::max(0.05, viewScale);
    return mapLocalToCanvas((rect_.x1 + rect_.x2) / 2.0, rect_.y1 - offset);
}

RegionAnnotation::Handle EmbeddedImageAnnotation::hitHandle(PointI p, int tolerance) const {
    return RegionAnnotation::hitRectHandle(rect_, mapPointToLocal(p), tolerance);
}

bool EmbeddedImageAnnotation::hitRotateHandle(PointI p, int tolerance, double viewScale, float dpiScale) const {
    const PointI h = rotateHandlePos(viewScale, dpiScale);
    const long long dx = p.x - h.x;
    const long long dy = p.y - h.y;
    const long long r = std::max(tolerance + 4, static_cast<int>(std::ceil(8.0 * dpiScale / std::max(0.05, viewScale))));
    return dx * dx + dy * dy <= r * r;
}

std::wstring EmbeddedImageAnnotation::detailText() const {
    std::wostringstream oss;
    oss << L"#" << number() << L"  " << kindLabel() << L"  " << (name_.empty() ? L"未命名图片" : name_) << L"\r\n"
        << rect_.width() << L"×" << rect_.height() << L"（原图 " << naturalSize_.width << L"×" << naturalSize_.height
        << L"）";
    if (std::abs(rotationDeg_) >= 0.01) {
        oss << L"  旋转 " << std::fixed << std::setprecision(1) << rotationDeg_ << L"°";
    }
    return oss.str();
}

std::wstring EmbeddedImageAnnotation::summary() const {
    std::wostringstream oss;
    oss << L"#" << number() << L" [" << kindLabel() << L"] " << (name_.empty() ? L"图片" : name_) << L" "
        << rect_.width() << L"×" << rect_.height();
    if (std::abs(rotationDeg_) >= 0.01) {
        oss << L" " << static_cast<int>(std::lround(rotationDeg_)) << L"°";
    }
    if (hasComment()) {
        oss << L" · " << TextUtil::ellipsize(TextUtil::trim(comment()), 24);
    }
    return oss.str();
}

RectI EmbeddedImageAnnotation::bounds() const {
    const PointI c[4] = {
        mapLocalToCanvas(rect_.x1, rect_.y1),
        mapLocalToCanvas(rect_.x2, rect_.y1),
        mapLocalToCanvas(rect_.x2, rect_.y2),
        mapLocalToCanvas(rect_.x1, rect_.y2),
    };
    int minX = c[0].x, maxX = c[0].x, minY = c[0].y, maxY = c[0].y;
    for (int i = 1; i < 4; ++i) {
        minX = std::min(minX, c[i].x);
        maxX = std::max(maxX, c[i].x);
        minY = std::min(minY, c[i].y);
        maxY = std::max(maxY, c[i].y);
    }
    return RectI(minX, minY, maxX, maxY);
}

bool EmbeddedImageAnnotation::hitTest(PointI p, int tolerance) const {
    return rect_.inflated(tolerance).contains(mapPointToLocal(p));
}

void EmbeddedImageAnnotation::translate(int dx, int dy, SizeI canvas) {
    rect_ = rect_.translated(dx, dy).keptInside(canvas);
}

void EmbeddedImageAnnotation::paint(const PaintContext& ctx) const {
    const RectF dst = ctx.view.toScreen(rect_);
    const REAL cx = dst.X + dst.Width * 0.5f;
    const REAL cy = dst.Y + dst.Height * 0.5f;
    const REAL s = ctx.dpiScale;
    const Color accent(255, 16, 185, 129);

    const GraphicsState state = ctx.g.Save();
    if (std::abs(rotationDeg_) >= 0.01) {
        ctx.g.TranslateTransform(cx, cy);
        ctx.g.RotateTransform(static_cast<REAL>(rotationDeg_));
        ctx.g.TranslateTransform(-cx, -cy);
    }
    if (bitmap_) {
        ctx.g.DrawImage(bitmap_.get(), dst);
    } else {
        SolidBrush placeholder(Color(90, 148, 163, 184));
        ctx.g.FillRectangle(&placeholder, dst);
    }
    if (!ctx.hideAnnotations) {
        Pen border(accent, (ctx.selected ? 2.5f : 1.5f) * s);
        ctx.g.DrawRectangle(&border, dst);
        if (ctx.selected) {
            RegionAnnotation::paintRectHandles(ctx.g, dst, accent, s);
            const REAL stem = 24.0f * s;
            const REAL knobR = 5.5f * s;
            Pen stemPen(accent, 1.5f * s);
            ctx.g.DrawLine(&stemPen, cx, dst.Y, cx, dst.Y - stem);
            SolidBrush knobFill(Color(255, 255, 255, 255));
            ctx.g.FillEllipse(&knobFill, cx - knobR, dst.Y - stem - knobR, knobR * 2.0f, knobR * 2.0f);
            ctx.g.DrawEllipse(&stemPen, cx - knobR, dst.Y - stem - knobR, knobR * 2.0f, knobR * 2.0f);
        }
    }
    ctx.g.Restore(state);

    if (!ctx.hideAnnotations) {
        const PointI badgeAnchor = mapLocalToCanvas(rect_.x1, rect_.y1);
        paintBadge(ctx.g, ctx.view.toScreen(badgeAnchor), accent, s);
    }
}

void EmbeddedImageAnnotation::validateSelf(SizeI canvas, std::vector<ValidationIssue>& out) const {
    if (rect_.width() < kMinSize || rect_.height() < kMinSize) {
        out.push_back({Severity::Error, id(), L"贴图尺寸过小"});
    }
    if (bounds().intersected(RectI(0, 0, canvas.width, canvas.height)).isEmpty()) {
        out.push_back({Severity::Error, id(), L"贴图完全位于画布之外"});
    }
}

JsonValue EmbeddedImageAnnotation::toFeedback() const {
    return toFeedback(SizeI(std::max(1, rect_.x2), std::max(1, rect_.y2)));
}

JsonValue EmbeddedImageAnnotation::toFeedback(SizeI canvas) const {
    const double cw = std::max(1, canvas.width);
    const double ch = std::max(1, canvas.height);
    JsonValue o = feedbackBase("region");
    o.set("source", rectToJson(bounds().clamped(canvas)));
    JsonValue emb = JsonValue::object();
    emb.set("name", TextUtil::toUtf8(name_));
    emb.set("naturalWidth", naturalSize_.width);
    emb.set("naturalHeight", naturalSize_.height);
    JsonValue rel = JsonValue::object();
    rel.set("x1", round4(rect_.x1 / cw));
    rel.set("y1", round4(rect_.y1 / ch));
    rel.set("x2", round4(rect_.x2 / cw));
    rel.set("y2", round4(rect_.y2 / ch));
    emb.set("relativeRect", rel);
    if (!imagePath_.empty()) {
        emb.set("sourcePath", TextUtil::toUtf8(imagePath_));
    }
    if (std::abs(rotationDeg_) >= 0.01) {
        emb.set("rotation", rotationDeg_);
    }
    o.set("embeddedImage", emb);
    o.set("annotations", annotationTexts(comment()));
    return o;
}

JsonValue EmbeddedImageAnnotation::toProject() const {
    JsonValue o = projectBase("embeddedImage");
    o.set("path", TextUtil::toUtf8(imagePath_));
    o.set("name", TextUtil::toUtf8(name_));
    o.set("naturalWidth", naturalSize_.width);
    o.set("naturalHeight", naturalSize_.height);
    o.set("rect", rectToJson(rect_));
    if (std::abs(rotationDeg_) >= 0.01) {
        o.set("rotation", rotationDeg_);
    }
    return o;
}

#include "theme.h"
#include <unordered_map>
#include <memory>
#include <cmath>

using namespace Gdiplus;

namespace ui {

Color Mix(const Color& a, const Color& b, float t) {
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    auto mixc = [t](BYTE x, BYTE y) { return (BYTE)std::lround(x + (y - x) * t); };
    return Color((ARGB)((a.GetA() + (b.GetA() - a.GetA()) * t)), mixc(a.GetR(), b.GetR()), mixc(a.GetG(), b.GetG()), mixc(a.GetB(), b.GetB()));
}

Color WithAlpha(const Color& c, int a) { return Color((ARGB)a, c.GetR(), c.GetG(), c.GetB()); }

const Color& accentForGame(int t) {
    // Indexed by GameType: Go, Xiangqi, Chess, Junqi, Gomoku.
    static const Color cols[5] = {C(196, 143, 65), C(183, 67, 51), C(47, 106, 85), C(52, 81, 126), C(28, 116, 113)};
    return cols[t < 0 || t > 4 ? 0 : t];
}

const Color& accentSoftForGame(int t) {
    static const Color cols[5] = {C(247, 236, 217), C(250, 232, 226), C(227, 241, 233), C(230, 236, 247), C(224, 242, 241)};
    return cols[t < 0 || t > 4 ? 0 : t];
}

void AddRoundRect(GraphicsPath& path, const RectF& r, float radius) {
    float rad = radius;
    float maxRad = std::min(r.Width, r.Height) / 2.0f;
    if (rad > maxRad) rad = maxRad;
    if (rad < 0) rad = 0;
    if (rad <= 0.01f) {
        path.AddRectangle(r);
        return;
    }
    float d = rad * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRound(Graphics& g, const RectF& r, float radius, const Color& color) {
    GraphicsPath path;
    AddRoundRect(path, r, radius);
    SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void StrokeRound(Graphics& g, const RectF& r, float radius, const Color& color, float width) {
    GraphicsPath path;
    AddRoundRect(path, r, radius);
    Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

void FillRoundGradient(Graphics& g, const RectF& r, float radius, const Color& c1, const Color& c2, float angle) {
    GraphicsPath path;
    AddRoundRect(path, r, radius);
    LinearGradientBrush brush(r, c1, c2, angle);
    g.FillPath(&brush, &path);
}

void ShadowRound(Graphics& g, const RectF& r, float radius, float dy, int alpha) {
    RectF s(r.X + 2.0f, r.Y + dy, r.Width, r.Height);
    FillRound(g, s, radius, Color((ARGB)alpha, 30, 36, 30));
}

void GradientRect(Graphics& g, const RectF& r, const Color& c1, const Color& c2, float angle) {
    LinearGradientBrush brush(r, c1, c2, angle);
    g.FillRectangle(&brush, r);
}

const FontFamily& Family(const wchar_t* name) {
    static std::unordered_map<std::wstring, std::unique_ptr<FontFamily>> cache;
    std::wstring key = name ? name : L"";
    auto it = cache.find(key);
    if (it != cache.end()) return *it->second;
    FontFamily* fam = nullptr;
    if (!key.empty()) {
        FontFamily probe(key.c_str());
        if (probe.GetLastStatus() == Ok && probe.IsAvailable()) fam = new FontFamily(key.c_str());
    }
    if (!fam || fam->GetLastStatus() != Ok) {
        delete fam;
        static const wchar_t* fallback = L"Microsoft YaHei UI";
        fam = new FontFamily(fallback);
        if (fam->GetLastStatus() != Ok) {
            delete fam;
            fam = new FontFamily(L"Microsoft YaHei");
        }
    }
    std::unique_ptr<FontFamily> owner(fam);
    const FontFamily* ptr = owner.get();
    cache.emplace(key, std::move(owner));
    return *ptr;
}

static void MakeFormat(Gdiplus::StringFormat& fmt, int align, int valign, bool wrap, bool ellipsis) {
    fmt.SetAlignment(align == 1 ? Gdiplus::StringAlignmentCenter : (align == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentNear));
    fmt.SetLineAlignment(valign == 1 ? Gdiplus::StringAlignmentCenter : (valign == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentNear));
    fmt.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (!wrap) fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    if (ellipsis) fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    else fmt.SetTrimming(Gdiplus::StringTrimmingNone);
}

void Text(Graphics& g, const std::wstring& s, const RectF& rc, float size, const Color& color,
          int style, int align, int valign, const wchar_t* face, bool wrap, bool ellipsis) {
    if (s.empty()) return;
    Font font(&Family(face), size, style, Gdiplus::UnitPixel);
    SolidBrush brush(color);
    Gdiplus::StringFormat fmt;
    MakeFormat(fmt, align, valign, wrap, ellipsis);
    g.DrawString(s.c_str(), (INT)s.size(), &font, rc, &fmt, &brush);
}

SizeF Measure(Graphics& g, const std::wstring& s, float size, int style, const wchar_t* face) {
    if (s.empty()) return SizeF(0, 0);
    Font font(&Family(face), size, style, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt;
    MakeFormat(fmt, 0, 0, true, false);
    RectF bounds;
    g.MeasureString(s.c_str(), (INT)s.size(), &font, RectF(0, 0, 4000, 4000), &fmt, &bounds);
    return SizeF(bounds.Width, bounds.Height);
}

void TextGradient(Graphics& g, const std::wstring& s, const RectF& rc, float size, const Color& c1, const Color& c2,
                  int style, int align, int valign, const wchar_t* face) {
    if (s.empty()) return;
    Font font(&Family(face), size, style, Gdiplus::UnitPixel);
    LinearGradientBrush brush(rc, c1, c2, 90.0f);
    Gdiplus::StringFormat fmt;
    MakeFormat(fmt, align, valign, false, false);
    g.DrawString(s.c_str(), (INT)s.size(), &font, rc, &fmt, &brush);
}

} // namespace ui

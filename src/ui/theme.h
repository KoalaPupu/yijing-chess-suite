#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>

namespace ui {

using Gdiplus::Graphics;
using Gdiplus::RectF;
using Gdiplus::PointF;
using Gdiplus::Color;
using Gdiplus::FontFamily;
using Gdiplus::SizeF;

inline Color C(int r, int g, int b, int a = 255) { return Color((Gdiplus::ARGB)((a << 24) | (r << 16) | (g << 8) | b)); }
Color Mix(const Color& a, const Color& b, float t);
Color WithAlpha(const Color& c, int a);

// Palette
inline const Color kInk = C(30, 42, 36);
inline const Color kInkSoft = C(58, 68, 61);
inline const Color kMuted = C(112, 117, 108);
inline const Color kFaint = C(164, 161, 149);
inline const Color kLine = C(222, 212, 195);
inline const Color kPaper = C(248, 244, 236);
inline const Color kPaperDeep = C(239, 231, 217);
inline const Color kPanel = C(253, 250, 244);
inline const Color kDark = C(17, 37, 31);
inline const Color kDark2 = C(28, 59, 48);
inline const Color kGold = C(216, 170, 86);
inline const Color kGoldLight = C(243, 214, 151);
inline const Color kCream = C(246, 238, 222);
inline const Color kWhite = C(255, 255, 255);

const Color& accentForGame(int gameType);   // GameType index 0..3
const Color& accentSoftForGame(int gameType);

// Drawing helpers (all coordinates are DIPs; callers set the DPI transform).
void AddRoundRect(Gdiplus::GraphicsPath& path, const RectF& r, float radius);
void FillRound(Graphics& g, const RectF& r, float radius, const Color& color);
void StrokeRound(Graphics& g, const RectF& r, float radius, const Color& color, float width = 1.0f);
void FillRoundGradient(Graphics& g, const RectF& r, float radius, const Color& c1, const Color& c2, float angle = 90.0f);
void ShadowRound(Graphics& g, const RectF& r, float radius, float dy = 5.0f, int alpha = 28);
void GradientRect(Graphics& g, const RectF& r, const Color& c1, const Color& c2, float angle = 90.0f);

const FontFamily& Family(const wchar_t* name);
// style: bitwise Gdiplus::FontStyle (0 regular, 1 bold, 2 italic).
// align: 0 near/left, 1 center, 2 far/right. valign: 0 near/top, 1 center, 2 far/bottom.
void Text(Graphics& g, const std::wstring& s, const RectF& rc, float size, const Color& color,
          int style = 0, int align = 0, int valign = 0, const wchar_t* face = L"Microsoft YaHei UI",
          bool wrap = false, bool ellipsis = false);
SizeF Measure(Graphics& g, const std::wstring& s, float size, int style = 0,
              const wchar_t* face = L"Microsoft YaHei UI");
void TextGradient(Graphics& g, const std::wstring& s, const RectF& rc, float size, const Color& c1, const Color& c2,
                  int style, int align, int valign, const wchar_t* face);

} // namespace ui

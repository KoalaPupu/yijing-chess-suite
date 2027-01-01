#include "main_window.h"
#include "app.h"
#include "game_window.h"
#include "records_window.h"
#include "theme.h"
#include "../resource.h"

#include <algorithm>
#include <vector>
#include <string>
#include <cmath>

using namespace Gdiplus;
using namespace ui;

namespace {

bool Hit(const RectF& r, float x, float y) {
    return x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height;
}

std::wstring PercentText(int wins, int losses, int draws) {
    int played = wins + losses + draws;
    if (played <= 0) return L"";
    int pct = (int)((wins * 100.0) / played + 0.5);
    return L"胜率 " + std::to_wstring(pct) + L"%";
}

} // namespace

ATOM MainWindow::registerClass(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &MainWindow::wndProc;
    wc.hInstance = inst;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, LR_DEFAULTSIZE);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kMainWindowClass;
    return RegisterClassExW(&wc);
}

MainWindow::MainWindow(HINSTANCE inst, Database* db) : inst_(inst), db_(db) {
    overall_ = Stats{};
    for (auto& s : perGame_) s = Stats{};
    refreshStats();
}

MainWindow::~MainWindow() {
    game_.reset();
    records_.reset();
}

bool MainWindow::create(int nCmdShow) {
    int dpi = 96;
    HDC dc = GetDC(nullptr);
    if (dc) { dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc); }
    if (dpi <= 0) dpi = 96;
    dpi_ = dpi;
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT rc{0, 0, ScaleDpi(1320, dpi), ScaleDpi(860, dpi)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    RECT pos = CenterRectOn(nullptr, rc.right - rc.left, rc.bottom - rc.top);
    hwnd_ = CreateWindowExW(0, kMainWindowClass, L"弈境 · 五棋合一", style, pos.left, pos.top,
                            pos.right - pos.left, pos.bottom - pos.top, nullptr, nullptr, inst_, this);
    if (!hwnd_) return false;
    dpi_ = DpiOf(hwnd_);
    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);
    return true;
}

void MainWindow::refreshStats() {
    overall_ = Stats{};
    for (auto& s : perGame_) s = Stats{};
    if (db_ && db_->available()) {
        overall_ = db_->stats();
        const auto& order = gameTypeOrder();
        for (GameType gt : order) perGame_[(int)gt] = db_->stats(gameTypeKey(gt));
    }
    statsLoaded_ = true;
}

LRESULT CALLBACK MainWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->handle(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void MainWindow::layout(float w, float h) {
    width_ = w;
    height_ = h;
    const float leftW = std::clamp(w * 0.33f, 330.0f, 412.0f);
    const float rightX = leftW + 42.0f;
    const float rightW = w - rightX - 42.0f;
    const float gap = 20.0f;
    const float top = 132.0f;
    const float bottom = 30.0f;
    const float cardW = (rightW - 2.0f * gap) / 3.0f;
    const float cardH = (h - top - bottom - gap) / 2.0f;
    cards_.clear();
    const auto& order = gameTypeOrder();
    for (int i = 0; i < (int)order.size(); ++i) {
        int col = i % 3, row = i / 3;
        CardGeom c;
        c.type = order[(size_t)i];
        c.rect = RectF(rightX + col * (cardW + gap), top + row * (cardH + gap), cardW, cardH);
        cards_.push_back(c);
    }
    recordsTile_ = RectF(rightX + 2.0f * (cardW + gap), top + (cardH + gap), cardW, cardH);

    // Left archive button.
    float cardX = 34.0f;
    float cardWLeft = leftW - 68.0f;
    recordsRect_ = RectF(cardX + 20.0f, h - 32.0f - 170.0f + 108.0f, cardWLeft - 40.0f, 42.0f);

    // AI difficulty segmented control (top right).
    const float pillW = 52.0f, pillGap = 6.0f, labelW = 60.0f;
    const float total = labelW + 8.0f + 3.0f * pillW + 2.0f * pillGap;
    const float dx = w - 42.0f - total;
    for (int i = 0; i < 3; ++i) {
        diffRects_[(size_t)i] = RectF(dx + labelW + 8.0f + i * (pillW + pillGap), 40.0f, pillW, 34.0f);
    }
}

void MainWindow::paint(HDC hdc) {
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    int pw = cr.right - cr.left;
    int ph = cr.bottom - cr.top;
    if (pw <= 0 || ph <= 0) return;
    dpi_ = DpiOf(hwnd_);
    scale_ = dpi_ / 96.0f;
    Bitmap bmp(pw, ph);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.ScaleTransform(scale_, scale_);
    float w = pw / scale_, h = ph / scale_;
    layout(w, h);

    g.Clear(kPaper);
    GradientRect(g, RectF(0, 0, w, h), C(251, 248, 241), C(236, 226, 209), 62.0f);

    drawLeftPanel(g);
    drawCards(g);

    Graphics screen(hdc);
    screen.SetCompositingMode(CompositingModeSourceCopy);
    screen.DrawImage(&bmp, 0, 0);
}

void MainWindow::drawLeftPanel(Graphics& g) const {
    float leftW = std::clamp(width_ * 0.33f, 330.0f, 412.0f);
    RectF panel(-46.0f, -46.0f, leftW + 46.0f, height_ + 92.0f);
    FillRound(g, RectF(leftW - 4.0f, -30.0f, 28.0f, height_ + 60.0f), 26.0f, C(20, 30, 24, 18));
    FillRoundGradient(g, panel, 54.0f, C(13, 32, 26), C(29, 61, 49), 112.0f);
    Pen ring(C(216, 170, 86, 22), 1.3f);
    g.DrawEllipse(&ring, leftW - 210.0f, height_ - 330.0f, 360.0f, 360.0f);
    g.DrawEllipse(&ring, leftW - 150.0f, height_ - 270.0f, 240.0f, 240.0f);
    g.DrawEllipse(&ring, -150.0f, 90.0f, 320.0f, 320.0f);
    Text(g, L"弈", RectF(leftW - 176.0f, 288.0f, 190.0f, 240.0f), 190.0f, C(245, 232, 206, 13), 0, 2, 0, L"KaiTi");

    float x = 44.0f;
    std::wstring tag = L"五棋合一 · 人机对弈";
    SizeF tagSize = Measure(g, tag, 12.5f, 0);
    float tagW = std::max(152.0f, tagSize.Width + 28.0f);
    RectF tagRc(x, 38.0f, tagW, 30.0f);
    FillRound(g, tagRc, 15.0f, C(216, 170, 86, 30));
    StrokeRound(g, tagRc, 15.0f, C(216, 170, 86, 95), 1.0f);
    Text(g, tag, tagRc, 12.5f, C(244, 219, 166), 0, 1, 1);

    TextGradient(g, L"弈境", RectF(x - 6.0f, 76.0f, 360.0f, 140.0f), 108.0f, C(250, 228, 178), C(197, 145, 63), 0, 0, 0, L"KaiTi");
    Text(g, L"Y I   J I N G   ·   C H E S S   A T E L I E R", RectF(x + 4.0f, 200.0f, leftW - 70.0f, 20.0f), 10.5f, C(246, 238, 222, 150), 0, 0, 0);

    Text(g, L"落子有声，胜负有痕。", RectF(x, 248.0f, leftW - 70.0f, 30.0f), 20.0f, C(246, 238, 222, 232), 0, 0, 0);
    Text(g, L"围棋 · 五子棋 · 中国象棋 · 国际象棋 · 军棋", RectF(x, 286.0f, leftW - 54.0f, 24.0f), 12.5f, C(246, 238, 222, 150), 1, 0, 0, L"Microsoft YaHei UI", false, true);

    SolidBrush gold(C(216, 170, 86, 170));
    g.FillRectangle(&gold, x, 330.0f, 34.0f, 2.0f);
    Text(g, L"善弈者，谋势；", RectF(x, 348.0f, leftW - 78.0f, 30.0f), 20.0f, C(246, 238, 222, 205), 0, 0, 0, L"KaiTi");
    Text(g, L"不善弈者，谋子。", RectF(x, 380.0f, leftW - 78.0f, 30.0f), 20.0f, C(246, 238, 222, 205), 0, 0, 0, L"KaiTi");
    Text(g, L"A GAME IS A STORY TOLD IN MOVES.", RectF(x, 424.0f, leftW - 78.0f, 20.0f), 9.5f, C(246, 238, 222, 95), 0, 0, 0);

    float cardX = 34.0f;
    float cardW = leftW - 68.0f;
    float cardY = height_ - 32.0f - 170.0f;
    RectF archive(cardX, cardY, cardW, 170.0f);
    FillRound(g, archive, 20.0f, C(255, 255, 255, 20));
    StrokeRound(g, archive, 20.0f, C(246, 238, 222, 34), 1.0f);
    SolidBrush dot(C(216, 170, 86));
    g.FillEllipse(&dot, cardX + 20.0f, cardY + 21.0f, 7.0f, 7.0f);
    Text(g, L"棋 谱 档 案", RectF(cardX + 34.0f, cardY + 14.0f, cardW - 54.0f, 22.0f), 12.0f, C(243, 214, 151), 0, 0, 0);
    Text(g, L"已收录 " + std::to_wstring(overall_.total) + L" 局对弈", RectF(cardX + 20.0f, cardY + 38.0f, cardW - 40.0f, 32.0f), 21.0f, C(248, 243, 232), 1, 0, 0);
    std::wstring summary = L"胜 " + std::to_wstring(overall_.humanWins) + L"   ·   负 " + std::to_wstring(overall_.aiWins) +
                           L"   ·   和 " + std::to_wstring(overall_.draws) + L"   ·   未完成 " + std::to_wstring(overall_.unfinished);
    Text(g, summary, RectF(cardX + 20.0f, cardY + 72.0f, cardW - 40.0f, 20.0f), 11.5f, C(246, 238, 222, 155), 0, 0, 0);

    RectF br(recordsRect_.X, recordsRect_.Y, recordsRect_.Width, recordsRect_.Height);
    Color top = hoverRecords_ ? C(248, 224, 173) : C(227, 190, 118);
    Color bottom = hoverRecords_ ? C(231, 190, 112) : C(206, 157, 75);
    ShadowRound(g, br, 21.0f, 4.0f, 40);
    FillRoundGradient(g, br, 21.0f, top, bottom, 90.0f);
    Text(g, L"对局记录", RectF(br.X, br.Y, br.Width - 26.0f, br.Height), 14.0f, C(28, 37, 31), 1, 1, 1);
    Text(g, L"→", RectF(br.X + br.Width - 42.0f, br.Y, 26.0f, br.Height), 17.0f, C(28, 37, 31), 0, 1, 1, L"Segoe UI Symbol");
}

void MainWindow::drawIcon(Graphics& g, int type, float cx, float cy, float r) const {
    SolidBrush disc(accentSoftForGame(type));
    g.FillEllipse(&disc, cx - r, cy - r, r * 2.0f, r * 2.0f);
    Pen rim(WithAlpha(accentForGame(type), 70), 1.2f);
    g.DrawEllipse(&rim, cx - r, cy - r, r * 2.0f, r * 2.0f);
    const Color accent = accentForGame(type);
    if (type == 0) {
        // Go: small board with stones
        float step = 8.2f;
        float ox = cx - 2.0f * step, oy = cy - 2.0f * step;
        Pen line(WithAlpha(accent, 150), 1.1f);
        for (int i = 0; i < 5; ++i) {
            g.DrawLine(&line, ox, oy + i * step, ox + 4 * step, oy + i * step);
            g.DrawLine(&line, ox + i * step, oy, ox + i * step, oy + 4 * step);
        }
        auto stone = [&](int col, int row, bool black) {
            float px = ox + col * step, py = oy + row * step;
            SolidBrush fill(black ? C(37, 44, 40) : C(252, 248, 240));
            g.FillEllipse(&fill, px - 4.8f, py - 4.8f, 9.6f, 9.6f);
            Pen edge(black ? C(12, 16, 14) : C(176, 167, 150), 0.8f);
            g.DrawEllipse(&edge, px - 4.8f, py - 4.8f, 9.6f, 9.6f);
            if (!black) {
                SolidBrush hl(C(255, 255, 255, 180));
                g.FillEllipse(&hl, px - 2.6f, py - 3.0f, 3.2f, 2.6f);
            }
        };
        stone(1, 1, true); stone(3, 2, false); stone(2, 3, true); stone(3, 3, false); stone(1, 3, true);
    } else if (type == 1) {
        // Xiangqi: stacked round piece with 帅
        SolidBrush back(C(141, 66, 46, 80));
        g.FillEllipse(&back, cx - 24.0f, cy - 21.0f, 47.0f, 47.0f);
        SolidBrush face(C(249, 235, 207));
        g.FillEllipse(&face, cx - 26.0f, cy - 26.0f, 49.0f, 49.0f);
        Pen outer(C(176, 67, 50), 2.0f);
        g.DrawEllipse(&outer, cx - 25.0f, cy - 25.0f, 47.0f, 47.0f);
        Pen inner(WithAlpha(C(176, 67, 50), 150), 1.0f);
        g.DrawEllipse(&inner, cx - 20.0f, cy - 20.0f, 37.0f, 37.0f);
        Text(g, L"帅", RectF(cx - 24.0f, cy - 25.0f, 46.0f, 48.0f), 26.0f, C(169, 53, 40), 1, 1, 1, L"KaiTi");
    } else if (type == 2) {
        Text(g, L"♞", RectF(cx - 32.0f, cy - 35.0f, 64.0f, 68.0f), 47.0f, C(40, 85, 67), 0, 1, 1, L"Segoe UI Symbol");
        SolidBrush corner(C(40, 85, 67, 150));
        g.FillEllipse(&corner, cx + 17.0f, cy - 25.0f, 6.0f, 6.0f);
    } else if (type == 3) {
        auto tile = [&](float tx, float ty, float tw, float th, const wchar_t* label, Color fill, Color edge) {
            RectF tr(tx, ty, tw, th);
            ShadowRound(g, tr, 7.0f, 2.0f, 35);
            FillRound(g, tr, 7.0f, fill);
            StrokeRound(g, tr, 7.0f, edge, 1.2f);
            Text(g, label, tr, 15.0f, C(249, 241, 226), 1, 1, 1);
        };
        tile(cx - 13.0f, cy - 2.0f, 30.0f, 35.0f, L"军", C(44, 72, 114), C(110, 139, 177, 160));
        tile(cx - 24.0f, cy - 22.0f, 30.0f, 35.0f, L"令", C(174, 63, 48), C(243, 202, 169, 170));
        SolidBrush star(C(245, 208, 140));
        g.FillEllipse(&star, cx + 12.0f, cy - 24.0f, 5.0f, 5.0f);
        g.FillEllipse(&star, cx + 19.0f, cy - 16.0f, 3.0f, 3.0f);
    } else {
        // Gomoku: five stones in a row with a gold linking line
        Pen link(WithAlpha(accent, 130), 1.4f);
        g.DrawLine(&link, cx - 21.0f, cy + 1.0f, cx + 21.0f, cy - 4.0f);
        for (int i = 0; i < 5; ++i) {
            float px = cx - 21.0f + i * 10.5f, py = cy + 1.0f - i * 1.25f;
            SolidBrush sh(C(0, 0, 0, 40));
            g.FillEllipse(&sh, px - 5.0f, py - 4.2f, 10.6f, 10.6f);
            SolidBrush fill(C(32, 39, 36));
            g.FillEllipse(&fill, px - 5.2f, py - 5.6f, 10.4f, 10.4f);
            SolidBrush gloss(C(80, 255, 255, 255));
            g.FillEllipse(&gloss, px - 3.3f, py - 4.0f, 3.4f, 2.0f);
        }
        SolidBrush star(C(28, 116, 113));
        g.FillEllipse(&star, cx - 3.0f, cy + 15.0f, 6.0f, 6.0f);
    }
}

void MainWindow::drawDifficultyControl(Graphics& g) const {
    float startX = diffRects_[0].X;
    Text(g, L"AI 难度", RectF(startX - 68.0f, 40.0f, 60.0f, 34.0f), 11.5f, kMuted, 0, 2, 1);
    for (int i = 0; i < 3; ++i) {
        RectF r = diffRects_[(size_t)i];
        bool active = (int)difficulty_ == i;
        bool hover = (hoverDiff_ == i) && !active;
        if (active) {
            FillRoundGradient(g, r, 17.0f, C(40, 74, 61), C(23, 49, 40), 90.0f);
            StrokeRound(g, r, 17.0f, C(28, 56, 46), 1.0f);
        } else {
            FillRound(g, r, 17.0f, hover ? C(255, 252, 245) : C(255, 253, 249, 155));
            StrokeRound(g, r, 17.0f, hover ? C(202, 166, 108) : C(220, 210, 194), 1.0f);
        }
        Text(g, difficultyName((AiDifficulty)i), r, 12.0f, active ? kCream : (hover ? C(122, 85, 32) : kInkSoft), active ? 1 : 0, 1, 1);
    }
}

void MainWindow::drawCard(Graphics& g, const CardGeom& card, bool hover) const {
    const int typeIndex = (int)card.type;
    const Color accent = accentForGame(typeIndex);
    RectF r = card.rect;
    float off = hover ? -4.0f : 0.0f;
    RectF drawRc(r.X, r.Y + off, r.Width, r.Height);
    ShadowRound(g, drawRc, 22.0f, hover ? 9.0f : 5.0f, hover ? 38 : 24);
    Color top = C(255, 253, 248);
    Color bottom = hover ? Mix(accentSoftForGame(typeIndex), C(255, 252, 246), 0.25f) : Mix(kWhite, accentSoftForGame(typeIndex), 0.62f);
    FillRoundGradient(g, drawRc, 22.0f, top, bottom, 80.0f);
    StrokeRound(g, drawRc, 22.0f, hover ? WithAlpha(accent, 210) : C(226, 216, 200), hover ? 1.6f : 1.0f);

    float cardH = drawRc.Height;
    float iconCy = drawRc.Y + std::clamp(cardH * 0.175f, 44.0f, 58.0f);
    float arrowCy = drawRc.Y + std::clamp(cardH * 0.112f, 32.0f, 38.0f);
    float titleY = drawRc.Y + std::clamp(cardH * 0.29f, 82.0f, 100.0f);
    float tagY = titleY + 38.0f;
    float lineY = drawRc.Y + cardH - 86.0f;
    float tagH = std::max(16.0f, std::min(40.0f, lineY - tagY - 4.0f));

    float cx = drawRc.X + 56.0f;
    drawIcon(g, typeIndex, cx, iconCy, 31.0f);

    float ax = drawRc.GetRight() - 38.0f;
    SolidBrush arrowBg(hover ? accent : C(255, 255, 255, 190));
    g.FillEllipse(&arrowBg, ax - 17.0f, arrowCy - 17.0f, 34.0f, 34.0f);
    Pen arrowEdge(hover ? accent : C(218, 207, 190), 1.0f);
    g.DrawEllipse(&arrowEdge, ax - 17.0f, arrowCy - 17.0f, 34.0f, 34.0f);
    Text(g, L"→", RectF(ax - 17.0f, arrowCy - 18.0f, 34.0f, 36.0f), 17.0f, hover ? kWhite : accent, 0, 1, 1, L"Segoe UI Symbol");

    Text(g, gameTypeName(card.type), RectF(drawRc.X + 24.0f, titleY, drawRc.Width - 48.0f, 40.0f),
         28.0f, kInk, 1, 0, 0);
    Text(g, gameTypeTagline(card.type), RectF(drawRc.X + 24.0f, tagY, drawRc.Width - 48.0f, tagH),
         12.0f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", true, true);

    Pen divider(C(224, 214, 197), 1.0f);
    g.DrawLine(&divider, drawRc.X + 24.0f, lineY, drawRc.GetRight() - 24.0f, lineY);
    const Stats& s = perGame_[typeIndex];
    std::wstring left1, right1, left2;
    if (s.total == 0) {
        left1 = L"尚无对局";
        right1 = L"";
        left2 = L"点击卡片，开始第一局";
    } else {
        left1 = L"已下 " + std::to_wstring(s.total) + L" 局";
        right1 = PercentText(s.humanWins, s.aiWins, s.draws);
        left2 = L"胜 " + std::to_wstring(s.humanWins) + L"  ·  负 " + std::to_wstring(s.aiWins) + L"  ·  和 " + std::to_wstring(s.draws);
    }
    SolidBrush accentDot(accent);
    g.FillEllipse(&accentDot, drawRc.X + 24.0f, lineY + 17.0f, 6.0f, 6.0f);
    Text(g, left1, RectF(drawRc.X + 36.0f, lineY + 9.0f, drawRc.Width - 60.0f, 22.0f), 12.5f, accent, 1, 0, 0);
    if (!right1.empty()) Text(g, right1, RectF(drawRc.X + 24.0f, lineY + 9.0f, drawRc.Width - 48.0f, 22.0f), 11.5f, kMuted, 0, 2, 0);
    Text(g, left2, RectF(drawRc.X + 24.0f, lineY + 33.0f, drawRc.Width - 48.0f, 22.0f), 11.5f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
}

void MainWindow::drawRecordsTile(Graphics& g) const {
    bool hover = hoverRecordTile_;
    RectF r = recordsTile_;
    float off = hover ? -4.0f : 0.0f;
    RectF drawRc(r.X, r.Y + off, r.Width, r.Height);
    ShadowRound(g, drawRc, 22.0f, hover ? 9.0f : 5.0f, hover ? 42 : 28);
    FillRoundGradient(g, drawRc, 22.0f, hover ? C(36, 74, 59) : C(27, 59, 47), C(13, 32, 25), 105.0f);
    StrokeRound(g, drawRc, 22.0f, hover ? C(236, 195, 117) : C(117, 104, 72, 130), hover ? 1.8f : 1.1f);

    float cardH = drawRc.Height;
    float iconCy = drawRc.Y + std::clamp(cardH * 0.175f, 44.0f, 58.0f);
    float arrowCy = drawRc.Y + std::clamp(cardH * 0.112f, 32.0f, 38.0f);
    float titleY = drawRc.Y + std::clamp(cardH * 0.29f, 82.0f, 100.0f);
    float tagY = titleY + 38.0f;
    float lineY = drawRc.Y + cardH - 86.0f;
    float tagH = std::max(16.0f, std::min(40.0f, lineY - tagY - 4.0f));

    float cx = drawRc.X + 56.0f;
    SolidBrush disc(C(216, 170, 86, 26));
    g.FillEllipse(&disc, cx - 31.0f, iconCy - 31.0f, 62.0f, 62.0f);
    Pen rim(C(216, 170, 86, 150), 1.2f);
    g.DrawEllipse(&rim, cx - 31.0f, iconCy - 31.0f, 62.0f, 62.0f);
    Text(g, L"谱", RectF(cx - 26.0f, iconCy - 28.0f, 52.0f, 54.0f), 29.0f, C(244, 212, 146), 0, 1, 1, L"KaiTi");

    float ax = drawRc.GetRight() - 38.0f;
    SolidBrush arrowBg(hover ? C(216, 170, 86) : C(246, 238, 222, 20));
    g.FillEllipse(&arrowBg, ax - 17.0f, arrowCy - 17.0f, 34.0f, 34.0f);
    Pen arrowEdge(C(216, 170, 86, 160), 1.0f);
    g.DrawEllipse(&arrowEdge, ax - 17.0f, arrowCy - 17.0f, 34.0f, 34.0f);
    Text(g, L"→", RectF(ax - 17.0f, arrowCy - 18.0f, 34.0f, 36.0f), 17.0f, hover ? C(24, 37, 30) : C(238, 207, 145), 0, 1, 1, L"Segoe UI Symbol");

    Text(g, L"对局记录", RectF(drawRc.X + 24.0f, titleY, drawRc.Width - 48.0f, 40.0f), 28.0f, C(248, 242, 230), 1, 0, 0);
    Text(g, L"复盘 · 断点续下 · 从任意步开局", RectF(drawRc.X + 24.0f, tagY, drawRc.Width - 48.0f, tagH), 12.0f, C(246, 238, 222, 150), 0, 0, 0, L"Microsoft YaHei UI", true, true);

    Pen divider(C(246, 238, 222, 45), 1.0f);
    g.DrawLine(&divider, drawRc.X + 24.0f, lineY, drawRc.GetRight() - 24.0f, lineY);
    SolidBrush accentDot(C(216, 170, 86));
    g.FillEllipse(&accentDot, drawRc.X + 24.0f, lineY + 17.0f, 6.0f, 6.0f);
    Text(g, L"已收录 " + std::to_wstring(overall_.total) + L" 局", RectF(drawRc.X + 36.0f, lineY + 9.0f, drawRc.Width - 60.0f, 22.0f), 12.5f, C(244, 212, 146), 1, 0, 0);
    Text(g, L"打开本地棋谱库", RectF(drawRc.X + 24.0f, lineY + 33.0f, drawRc.Width - 48.0f, 22.0f), 11.5f, C(246, 238, 222, 155), 0, 0, 0, L"Microsoft YaHei UI", false, true);
}

void MainWindow::drawCards(Graphics& g) const {
    float leftW = std::clamp(width_ * 0.33f, 330.0f, 412.0f);
    float rightX = leftW + 42.0f;
    Text(g, L"选择棋种", RectF(rightX, 40.0f, 320.0f, 46.0f), 30.0f, kInk, 1, 0, 0);
    Text(g, L"点击卡片，开启一局人机对弈。落子、应对与胜负，都会自动写进棋谱。", RectF(rightX, 86.0f, width_ - rightX - 50.0f, 26.0f), 13.0f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    drawDifficultyControl(g);
    for (int i = 0; i < (int)cards_.size(); ++i) drawCard(g, cards_[(size_t)i], hoverCard_ == i);
    drawRecordsTile(g);
}

LRESULT MainWindow::handle(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        paint(hdc);
        EndPaint(hwnd_, &ps);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        int dpi = DpiOf(hwnd_);
        RECT rc{0, 0, ScaleDpi(1050, dpi), ScaleDpi(700, dpi)};
        DWORD style = (DWORD)GetWindowLongPtrW(hwnd_, GWL_STYLE);
        AdjustWindowRectEx(&rc, style, FALSE, 0);
        mmi->ptMinTrackSize.x = rc.right - rc.left;
        mmi->ptMinTrackSize.y = rc.bottom - rc.top;
        return 0;
    }
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wParam);
        auto* r = reinterpret_cast<RECT*>(lParam);
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        float s = DpiOf(hwnd_) / 96.0f;
        x /= s; y /= s;
        int newHover = -1;
        for (int i = 0; i < (int)cards_.size(); ++i) if (Hit(cards_[(size_t)i].rect, x, y)) { newHover = i; break; }
        bool newRec = Hit(recordsRect_, x, y);
        bool newTile = Hit(recordsTile_, x, y);
        int newDiff = -1;
        for (int i = 0; i < 3; ++i) if (Hit(diffRects_[(size_t)i], x, y)) { newDiff = i; break; }
        if (newHover != hoverCard_ || newRec != hoverRecords_ || newTile != hoverRecordTile_ || newDiff != hoverDiff_) {
            hoverCard_ = newHover;
            hoverRecords_ = newRec;
            hoverRecordTile_ = newTile;
            hoverDiff_ = newDiff;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hoverCard_ != -1 || hoverRecords_ || hoverRecordTile_ || hoverDiff_ != -1) {
            hoverCard_ = -1;
            hoverRecords_ = false;
            hoverRecordTile_ = false;
            hoverDiff_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(hwnd_, &p);
            float s = DpiOf(hwnd_) / 96.0f;
            float x = p.x / s, y = p.y / s;
            bool clickable = Hit(recordsRect_, x, y) || Hit(recordsTile_, x, y);
            for (const auto& c : cards_) if (Hit(c.rect, x, y)) { clickable = true; break; }
            for (const auto& dr : diffRects_) if (Hit(dr, x, y)) clickable = true;
            if (clickable) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN: {
        float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        float s = DpiOf(hwnd_) / 96.0f;
        x /= s; y /= s;
        for (int i = 0; i < 3; ++i) {
            if (Hit(diffRects_[(size_t)i], x, y)) {
                difficulty_ = (AiDifficulty)i;
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
        }
        if (Hit(recordsRect_, x, y) || Hit(recordsTile_, x, y)) { openRecords(); return 0; }
        for (int i = 0; i < (int)cards_.size(); ++i) {
            if (Hit(cards_[(size_t)i].rect, x, y)) { openGame(cards_[(size_t)i].type); return 0; }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        if (wParam >= '1' && wParam <= '5') {
            const auto& order = gameTypeOrder();
            openGame(order[(size_t)(wParam - '1')]);
            return 0;
        }
        if (wParam == 'R') { openRecords(); return 0; }
        break;
    }
    case kMsgChildClosed:
        game_.reset();
        records_.reset();
        refreshStats();
        InvalidateRect(hwnd_, nullptr, FALSE);
        SetForegroundWindow(hwnd_);
        return 0;
    case WM_CLOSE:
        if (game_) game_->closeNow();
        if (records_) records_->closeNow();
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

void MainWindow::openGame(GameType type) {
    if (game_ || records_) return;
    auto gw = std::make_unique<GameWindow>(inst_, hwnd_, db_, type, difficulty_);
    if (!gw->create()) {
        MessageBoxW(hwnd_, L"无法创建对弈窗口。", L"弈境", MB_OK | MB_ICONERROR);
        return;
    }
    game_ = std::move(gw);
}

void MainWindow::openRecords() {
    if (game_ || records_) return;
    auto rw = std::make_unique<RecordsWindow>(inst_, hwnd_, db_);
    if (!rw->create()) {
        MessageBoxW(hwnd_, L"无法创建棋谱窗口。", L"弈境", MB_OK | MB_ICONERROR);
        return;
    }
    records_ = std::move(rw);
}

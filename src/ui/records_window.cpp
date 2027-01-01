#include "records_window.h"
#include "app.h"
#include "game_window.h"
#include "theme.h"
#include "../resource.h"
#include "../util.h"

#include <windowsx.h>
#include <algorithm>
#include <cmath>

using namespace Gdiplus;
using namespace ui;

namespace {

bool InRect(const RectF& r, float x, float y) {
    return x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height;
}

} // namespace

ATOM RecordsWindow::registerClass(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &RecordsWindow::wndProc;
    wc.hInstance = inst;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, LR_DEFAULTSIZE);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kRecordsWindowClass;
    return RegisterClassExW(&wc);
}

RecordsWindow::RecordsWindow(HINSTANCE inst, HWND parent, Database* db) : inst_(inst), parent_(parent), db_(db) {}

RecordsWindow::~RecordsWindow() {
    if (viewer_) {
        viewer_->closeNow();
        viewer_.reset();
    }
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool RecordsWindow::create() {
    int dpi = parent_ ? DpiOf(parent_) : 96;
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT rc{0, 0, ScaleDpi(1046, dpi), ScaleDpi(744, dpi)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    RECT pos = CenterRectOn(parent_, rc.right - rc.left, rc.bottom - rc.top);
    hwnd_ = CreateWindowExW(0, kRecordsWindowClass, L"弈境 · 对局记录", style, pos.left, pos.top,
                            pos.right - pos.left, pos.bottom - pos.top, parent_, nullptr, inst_, this);
    if (!hwnd_) return false;
    dpi_ = DpiOf(hwnd_);
    reload();
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    if (parent_) EnableWindow(parent_, FALSE);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    return true;
}

void RecordsWindow::closeNow() {
    if (viewer_) {
        viewer_->closeNow();
        viewer_.reset();
    }
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    HWND h = hwnd_;
    DestroyWindow(h);
    hwnd_ = nullptr;
}

LRESULT CALLBACK RecordsWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    RecordsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<RecordsWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        // Continue below; hwnd_ must be valid before DefWindowProc handles WM_NCCREATE.
    } else {
        self = reinterpret_cast<RecordsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->handle(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring RecordsWindow::filterKey() const {
    if (filter_ <= 0 || filter_ > 5) return L"";
    return gameTypeKey(gameTypeOrder()[(size_t)(filter_ - 1)]);
}

void RecordsWindow::reload() {
    moves_.clear();
    stats_ = Stats{};
    if (db_ && db_->available()) {
        games_ = db_->listGames(filterKey(), 500);
        stats_ = db_->stats(filterKey());
    } else {
        games_.clear();
    }
    listScroll_ = 0;
    detailScroll_ = 0;
    hoverAction_ = -1;
    bool found = false;
    for (const auto& g : games_) if (g.id == selectedId_) { found = true; break; }
    if (!found) selectedId_ = games_.empty() ? 0 : games_.front().id;
    if (selectedId_ && db_ && db_->available()) moves_ = db_->moves(selectedId_);
}

void RecordsWindow::selectGame(long long id, bool resetDetail) {
    selectedId_ = id;
    hoverAction_ = -1;
    detailScroll_ = 0;
    if (id && db_ && db_->available()) moves_ = db_->moves(id);
    else moves_.clear();
    if (resetDetail) detailScroll_ = 0;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring RecordsWindow::resultLabel(const std::wstring& key) const {
    if (key == L"human_win") return L"你胜";
    if (key == L"ai_win") return L"电脑胜";
    if (key == L"draw") return L"和棋";
    if (key == L"abandoned") return L"未完成";
    if (key == L"ongoing") return L"进行中";
    return L"未知";
}

Color RecordsWindow::resultColor(const std::wstring& key) const {
    if (key == L"human_win") return C(45, 112, 82);
    if (key == L"ai_win") return C(180, 63, 48);
    if (key == L"draw") return C(125, 105, 68);
    if (key == L"ongoing") return C(52, 81, 126);
    return C(133, 127, 115);
}

void RecordsWindow::layout(float w, float h) {
    width_ = w;
    height_ = h;
    backRect_ = RectF(26.0f, 20.0f, 128.0f, 40.0f);
    filters_.clear();
    static const float widths[6] = {66.0f, 70.0f, 70.0f, 100.0f, 100.0f, 70.0f};
    float x = 26.0f;
    for (int i = 0; i < 6; ++i) {
        FilterPill p;
        p.index = i;
        p.label = i == 0 ? L"全部" : gameTypeName(gameTypeOrder()[(size_t)(i - 1)]);
        p.rect = RectF(x, 88.0f, widths[i], 32.0f);
        filters_.push_back(p);
        x += widths[i] + 8.0f;
    }
    float top = 136.0f, bottom = 26.0f, gap = 20.0f, margin = 26.0f;
    float contentW = w - 2.0f * margin;
    float leftW = contentW * 0.46f;
    listRect_ = RectF(margin, top, leftW, h - top - bottom);
    detailRect_ = RectF(margin + leftW + gap, top, contentW - leftW - gap, h - top - bottom);
    listRowsRect_ = RectF(listRect_.X + 16.0f, listRect_.Y + 96.0f, listRect_.Width - 32.0f, listRect_.Height - 96.0f - 16.0f);
    replayRect_ = RectF(detailRect_.X + 22.0f, detailRect_.Y + 150.0f, 96.0f, 34.0f);
    resumeRect_ = RectF(replayRect_.GetRight() + 10.0f, replayRect_.Y, 96.0f, 34.0f);
    detailMovesRect_ = RectF(detailRect_.X + 22.0f, detailRect_.Y + 220.0f, detailRect_.Width - 44.0f, detailRect_.Height - 220.0f - 18.0f);
}

const RecordsWindow::FilterPill* RecordsWindow::pillAt(float x, float y) const {
    for (const auto& p : filters_) if (InRect(p.rect, x, y)) return &p;
    return nullptr;
}

int RecordsWindow::rowAt(float x, float y) const {
    if (!InRect(listRowsRect_, x, y) || games_.empty()) return -1;
    int row = (int)((y - listRowsRect_.Y) / 50.0f);
    int idx = listScroll_ + row;
    if (row < 0 || idx < 0 || idx >= (int)games_.size()) return -1;
    return idx;
}

const GameRecord* RecordsWindow::selectedRecord() const {
    for (const auto& g : games_) if (g.id == selectedId_) return &g;
    return nullptr;
}

bool RecordsWindow::canReplaySelected() const {
    const GameRecord* g = selectedRecord();
    return g && g->archiveVersion >= 2;
}

bool RecordsWindow::canResumeSelected() const {
    const GameRecord* g = selectedRecord();
    if (!g || g->archiveVersion < 2) return false;
    return g->result == L"ongoing" || g->result == L"abandoned";
}

void RecordsWindow::openRecordViewer(long long id, bool resume) {
    if (viewer_ || id <= 0) return;
    auto gw = std::make_unique<GameWindow>(inst_, hwnd_, db_, id, resume);
    if (!gw->create()) {
        std::wstring msg = gw->loadError();
        if (msg.empty()) msg = L"无法打开棋盘窗口。";
        MessageBoxW(hwnd_, msg.c_str(), resume ? L"断点续下" : L"棋盘复盘", MB_OK | MB_ICONWARNING);
        return;
    }
    viewer_ = std::move(gw);
}

void RecordsWindow::paint(HDC hdc) {
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    int pw = cr.right - cr.left, ph = cr.bottom - cr.top;
    if (pw <= 0 || ph <= 0) return;
    dpi_ = DpiOf(hwnd_);
    scale_ = dpi_ / 96.0f;
    Bitmap bmp(pw, ph);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.ScaleTransform(scale_, scale_);
    width_ = pw / scale_;
    height_ = ph / scale_;
    layout(width_, height_);
    g.Clear(kPaper);
    GradientRect(g, RectF(0, 0, width_, height_), C(251, 248, 241), C(236, 226, 209), 62.0f);
    drawHeader(g);
    drawList(g);
    drawDetail(g);
    Graphics screen(hdc);
    screen.SetCompositingMode(CompositingModeSourceCopy);
    screen.DrawImage(&bmp, 0, 0);
}

void RecordsWindow::drawHeader(Graphics& g) const {
    bool hb = hoverBack_ == 1;
    ShadowRound(g, backRect_, 20.0f, 3.0f, 28);
    FillRoundGradient(g, backRect_, 20.0f, hb ? C(34, 67, 55) : C(26, 53, 43), hb ? C(18, 41, 33) : C(15, 35, 29), 90.0f);
    Text(g, L"← 返回大厅", backRect_, 13.0f, hb ? kGoldLight : kCream, 0, 1, 1);
    Text(g, L"对局记录", RectF(172.0f, 12.0f, 500.0f, 38.0f), 26.0f, kInk, 1, 0, 0);
    Text(g, L"每一局对弈的胜负与全部着法，都保存在本地 SQLite 棋谱库中；棋盘复盘可逐步查看，未完成对局可断点续下。",
         RectF(174.0f, 49.0f, width_ - 200.0f, 20.0f), 11.5f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    for (const auto& p : filters_) {
        bool active = (p.index == filter_);
        bool hover = (p.index == hoverFilter_);
        if (active) FillRoundGradient(g, p.rect, 16.0f, C(40, 74, 61), C(23, 49, 40), 90.0f);
        else FillRound(g, p.rect, 16.0f, hover ? C(255, 252, 246) : C(255, 253, 249, 160));
        StrokeRound(g, p.rect, 16.0f, active ? C(28, 56, 46) : (hover ? C(205, 179, 132) : C(221, 211, 195)), 1.0f);
        Text(g, p.label, p.rect, 12.5f, active ? kCream : (hover ? C(122, 85, 32) : kInkSoft), active ? 1 : 0, 1, 1);
    }
}

void RecordsWindow::drawList(Graphics& g) const {
    RectF panel = listRect_;
    ShadowRound(g, panel, 22.0f, 5.0f, 22);
    FillRound(g, panel, 22.0f, C(253, 250, 244, 246));
    StrokeRound(g, panel, 22.0f, C(226, 216, 199), 1.1f);
    float x = panel.X + 18.0f, w = panel.Width - 36.0f;
    SolidBrush dot(C(196, 143, 65));
    g.FillEllipse(&dot, x, panel.Y + 23.0f, 7.0f, 7.0f);
    Text(g, L"对 局 列 表", RectF(x + 14.0f, panel.Y + 16.0f, 130.0f, 22.0f), 13.0f, kInkSoft, 1, 0, 0);
    std::wstring st = L"共 " + std::to_wstring(stats_.total) + L" 局  ·  胜 " + std::to_wstring(stats_.humanWins) +
                      L"  ·  负 " + std::to_wstring(stats_.aiWins) + L"  ·  和 " + std::to_wstring(stats_.draws);
    if (stats_.unfinished > 0) st += L"  ·  未完 " + std::to_wstring(stats_.unfinished);
    Text(g, st, RectF(x, panel.Y + 39.0f, w, 20.0f), 11.0f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    Pen divider(C(226, 216, 199), 1.0f);
    g.DrawLine(&divider, x, panel.Y + 66.0f, x + w, panel.Y + 66.0f);

    if (games_.empty()) {
        std::wstring title = L"还没有对局记录";
        std::wstring sub = (db_ && !db_->available()) ? L"本地棋谱库暂时不可用，请检查数据目录权限。" : L"返回大厅，选择一种棋开始第一局吧。";
        if (filter_ != 0 && db_ && db_->available()) { title = L"这个棋种还没有对局"; sub = L"切换到其他筛选，或返回大厅下上一局。"; }
        Text(g, title, RectF(panel.X + 24.0f, panel.Y + panel.Height * 0.40f, panel.Width - 48.0f, 32.0f), 18.0f, kInkSoft, 1, 1, 1);
        Text(g, sub, RectF(panel.X + 32.0f, panel.Y + panel.Height * 0.40f + 42.0f, panel.Width - 64.0f, 44.0f), 12.0f, kFaint, 0, 1, 0, L"Microsoft YaHei UI", true);
        return;
    }

    // column headers
    float c0 = listRowsRect_.X, cw = listRowsRect_.Width;
    float yHead = listRowsRect_.Y - 24.0f;
    Text(g, L"#", RectF(c0, yHead, 34.0f, 20.0f), 11.0f, kFaint, 0, 0, 1);
    Text(g, L"棋种", RectF(c0 + 38.0f, yHead, 84.0f, 20.0f), 11.0f, kFaint, 0, 0, 1);
    Text(g, L"结果", RectF(c0 + 132.0f, yHead, 64.0f, 20.0f), 11.0f, kFaint, 0, 0, 1);
    Text(g, L"手数", RectF(c0 + 202.0f, yHead, 44.0f, 20.0f), 11.0f, kFaint, 0, 1, 1);
    Text(g, L"开始时间", RectF(c0 + 254.0f, yHead, cw - 254.0f, 20.0f), 11.0f, kFaint, 0, 0, 1);

    int visible = std::max(1, (int)(listRowsRect_.Height / 50.0f));
    int maxScroll = std::max(0, (int)games_.size() - visible);
    int scroll = std::clamp(listScroll_, 0, maxScroll);
    GraphicsState state = g.Save();
    g.SetClip(listRowsRect_);
    for (int row = 0; row < visible; ++row) {
        int idx = scroll + row;
        if (idx >= (int)games_.size()) break;
        const GameRecord& gr = games_[(size_t)idx];
        float ry = listRowsRect_.Y + row * 50.0f;
        RectF rr(listRowsRect_.X, ry, listRowsRect_.Width, 50.0f);
        bool selected = (gr.id == selectedId_);
        if (selected) {
            FillRound(g, RectF(rr.X - 6.0f, rr.Y + 2.0f, rr.Width + 12.0f, rr.Height - 4.0f), 10.0f, C(245, 235, 215));
            SolidBrush bar(C(196, 143, 65));
            g.FillRectangle(&bar, rr.X - 6.0f, rr.Y + 12.0f, 3.0f, 26.0f);
        } else if (hoverRow_ == idx) {
            FillRound(g, RectF(rr.X - 6.0f, rr.Y + 2.0f, rr.Width + 12.0f, rr.Height - 4.0f), 10.0f, C(249, 245, 237));
        }
        Text(g, L"#" + std::to_wstring(gr.id), RectF(c0, ry, 34.0f, 50.0f), 11.5f, kMuted, 0, 0, 1);
        Text(g, gr.gameName, RectF(c0 + 38.0f, ry, 90.0f, 50.0f), 13.0f, kInk, 1, 0, 1);
        Color rc = resultColor(gr.result);
        SolidBrush rdot(rc);
        g.FillEllipse(&rdot, c0 + 132.0f, ry + 22.0f, 6.0f, 6.0f);
        Text(g, resultLabel(gr.result), RectF(c0 + 144.0f, ry, 58.0f, 50.0f), 12.0f, rc, 0, 0, 1);
        Text(g, std::to_wstring(gr.moveCount) + L" 手", RectF(c0 + 202.0f, ry, 46.0f, 50.0f), 11.5f, kMuted, 0, 1, 1);
        Text(g, util::shortDateTime(gr.startedAt), RectF(c0 + 254.0f, ry, cw - 254.0f, 50.0f), 11.5f, kMuted, 0, 0, 1, L"Microsoft YaHei UI", false, true);
        if (row < visible - 1) {
            Pen sep(C(232, 224, 211), 1.0f);
            g.DrawLine(&sep, rr.X, ry + 50.0f, rr.GetRight(), ry + 50.0f);
        }
    }
    g.Restore(state);
    // scrollbar
    if (maxScroll > 0) {
        float trackX = listRect_.GetRight() - 9.0f, trackY = listRowsRect_.Y + 2.0f, trackH = listRowsRect_.Height - 4.0f;
        SolidBrush track(C(0, 0, 0, 18));
        g.FillRectangle(&track, trackX, trackY, 3.0f, trackH);
        float thumbH = std::max(24.0f, trackH * visible / (float)games_.size());
        float thumbY = trackY + (trackH - thumbH) * (maxScroll > 0 ? (float)scroll / maxScroll : 0.0f);
        SolidBrush thumb(C(196, 173, 131));
        g.FillRectangle(&thumb, trackX, thumbY, 3.0f, thumbH);
    }
}

void RecordsWindow::drawDetail(Graphics& g) const {
    RectF panel = detailRect_;
    ShadowRound(g, panel, 22.0f, 5.0f, 22);
    FillRound(g, panel, 22.0f, C(253, 250, 244, 246));
    StrokeRound(g, panel, 22.0f, C(226, 216, 199), 1.1f);
    const GameRecord* gr = nullptr;
    for (const auto& x : games_) if (x.id == selectedId_) { gr = &x; break; }
    if (!gr) {
        Text(g, L"从左侧选择一局", RectF(panel.X + 24.0f, panel.Y + panel.Height * 0.40f, panel.Width - 48.0f, 32.0f), 18.0f, kInkSoft, 1, 1, 1);
        Text(g, L"这里会显示对局结果与完整着法。", RectF(panel.X + 32.0f, panel.Y + panel.Height * 0.40f + 42.0f, panel.Width - 64.0f, 40.0f), 12.0f, kFaint, 0, 1, 0);
        return;
    }
    float x = panel.X + 22.0f, w = panel.Width - 44.0f;
    float y = panel.Y + 18.0f;
    std::wstring heading = L"#" + std::to_wstring(gr->id) + L" · " + gr->gameName;
    if (gr->sourceGameId > 0) heading += L"  ·  续弈自 #" + std::to_wstring(gr->sourceGameId);
    Text(g, heading, RectF(x, y, w - 90.0f, 32.0f), 21.0f, kInk, 1, 0, 0, L"Microsoft YaHei UI", false, true);
    Color rc = resultColor(gr->result);
    RectF pill(x + w - 78.0f, y + 2.0f, 78.0f, 28.0f);
    FillRound(g, pill, 14.0f, WithAlpha(rc, 24));
    StrokeRound(g, pill, 14.0f, WithAlpha(rc, 110), 1.0f);
    Text(g, resultLabel(gr->result), pill, 12.0f, rc, 1, 1, 1);

    Text(g, gr->humanLabel + L"   对   " + gr->aiLabel, RectF(x, y + 38.0f, w, 22.0f), 12.5f, kInkSoft, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    std::wstring timeLine = L"开始  " + gr->startedAt;
    if (!gr->finishedAt.empty()) timeLine += L"   ·   结束  " + util::shortDateTime(gr->finishedAt);
    Text(g, timeLine, RectF(x, y + 60.0f, w, 20.0f), 11.0f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    std::wstring resultLine = L"结果  " + resultLabel(gr->result);
    if (!gr->reason.empty()) resultLine += L"  ·  " + gr->reason;
    if (gr->durationSec > 0) resultLine += L"  ·  用时 " + util::formatDuration(gr->durationSec);
    resultLine += L"  ·  AI 难度 " + std::wstring(difficultyName(difficultyFromKey(gr->difficulty)));
    Text(g, resultLine, RectF(x, y + 82.0f, w, 36.0f), 12.0f, gr->result == L"ai_win" ? C(148, 70, 52) : kInkSoft, 0, 0, 0, L"Microsoft YaHei UI", true, true);
    Pen divider(C(226, 216, 199), 1.0f);
    g.DrawLine(&divider, x, y + 124.0f, x + w, y + 124.0f);

    const bool replayEnabled = gr->archiveVersion >= 2;
    const bool resumeEnabled = replayEnabled && (gr->result == L"ongoing" || gr->result == L"abandoned");
    auto drawAction = [&](const RectF& r, const wchar_t* label, bool primary, bool enabled, bool hover) {
        if (!enabled) {
            FillRound(g, r, 17.0f, C(232, 224, 211, 150));
            Text(g, label, r, 12.5f, kFaint, 1, 1, 1);
            return;
        }
        if (primary) {
            ShadowRound(g, r, 17.0f, 2.0f, 20);
            FillRoundGradient(g, r, 17.0f, hover ? C(248, 223, 171) : C(230, 193, 121),
                              hover ? C(229, 185, 105) : C(205, 156, 74), 90.0f);
            Text(g, label, r, 12.5f, C(29, 38, 32), 1, 1, 1);
        } else {
            FillRound(g, r, 17.0f, hover ? C(252, 246, 233) : C(255, 253, 249, 200));
            StrokeRound(g, r, 17.0f, hover ? kGold : C(213, 198, 173), hover ? 1.5f : 1.0f);
            Text(g, label, r, 12.5f, hover ? C(144, 100, 37) : kInkSoft, 1, 1, 1);
        }
    };
    drawAction(replayRect_, L"棋盘复盘", false, replayEnabled, hoverAction_ == 0);
    drawAction(resumeRect_, L"继续对局", true, resumeEnabled, hoverAction_ == 1);
    std::wstring hint;
    if (!replayEnabled) hint = L"旧版记录：仅支持文字回看";
    else if (resumeEnabled) hint = L"可断点续下，或从任意一步开始新棋局";
    else hint = L"可逐步复盘，或从某一步开始新棋局";
    Text(g, hint, RectF(resumeRect_.GetRight() + 12.0f, replayRect_.Y, panel.GetRight() - resumeRect_.GetRight() - 34.0f, replayRect_.Height),
         11.0f, resumeEnabled ? kMuted : kFaint, 0, 0, 1, L"Microsoft YaHei UI", false, true);

    Text(g, L"着 法 过 程", RectF(x, y + 176.0f, 150.0f, 22.0f), 12.5f, kInkSoft, 1, 0, 0);
    Text(g, L"共 " + std::to_wstring(moves_.size()) + L" 手", RectF(x, y + 176.0f, w, 22.0f), 10.5f, kFaint, 0, 2, 0);

    RectF area = detailMovesRect_;
    if (moves_.empty()) {
        Text(g, L"这一局还没有落子记录。", RectF(area.X, area.Y + 14.0f, area.Width, 30.0f), 12.0f, kFaint, 0, 0, 0);
        return;
    }
    const float lineH = 23.0f;
    int visible = std::max(1, (int)(area.Height / lineH));
    int maxScroll = std::max(0, (int)moves_.size() - visible);
    int scroll = std::clamp(detailScroll_, 0, maxScroll);
    GraphicsState state = g.Save();
    g.SetClip(area);
    int accentIndex = 0;
    if (gr->typeKey == L"go") accentIndex = 0;
    else if (gr->typeKey == L"gomoku") accentIndex = 4;
    else if (gr->typeKey == L"xiangqi") accentIndex = 1;
    else if (gr->typeKey == L"chess") accentIndex = 2;
    else if (gr->typeKey == L"junqi") accentIndex = 3;
    Color accent = accentForGame(accentIndex);
    for (int row = 0; row < visible; ++row) {
        int idx = scroll + row;
        if (idx >= (int)moves_.size()) break;
        const MoveRecord& mv = moves_[(size_t)idx];
        float ry = area.Y + row * lineH;
        if (row % 2 == 1) {
            SolidBrush stripe(C(247, 242, 233, 120));
            g.FillRectangle(&stripe, area.X - 6.0f, ry, area.Width + 12.0f, lineH);
        }
        if (mv.human) {
            Text(g, std::to_wstring(idx / 2 + 1) + L".", RectF(area.X, ry, 26.0f, lineH), 11.0f, kFaint, 0, 0, 1);
            Text(g, L"你", RectF(area.X + 26.0f, ry, 34.0f, lineH), 11.5f, accent, 1, 0, 1);
        } else {
            Text(g, L"电脑", RectF(area.X + 26.0f, ry, 36.0f, lineH), 11.5f, C(86, 98, 90), 1, 0, 1);
        }
        Text(g, mv.notation, RectF(area.X + 64.0f, ry, area.Width - 64.0f, lineH), 12.0f, kInkSoft, 0, 0, 1, L"Microsoft YaHei UI", false, true);
    }
    g.Restore(state);
    if (maxScroll > 0) {
        float trackX = panel.GetRight() - 9.0f, trackY = area.Y + 2.0f, trackH = area.Height - 4.0f;
        SolidBrush track(C(0, 0, 0, 18));
        g.FillRectangle(&track, trackX, trackY, 3.0f, trackH);
        float thumbH = std::max(24.0f, trackH * visible / (float)moves_.size());
        float thumbY = trackY + (trackH - thumbH) * (maxScroll > 0 ? (float)scroll / maxScroll : 0.0f);
        SolidBrush thumb(C(196, 173, 131));
        g.FillRectangle(&thumb, trackX, thumbY, 3.0f, thumbH);
    }
}

LRESULT RecordsWindow::handle(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == kMsgChildClosed) {
        viewer_.reset();
        hoverAction_ = -1;
        hoverRow_ = -1;
        reload();
        InvalidateRect(hwnd_, nullptr, FALSE);
        SetForegroundWindow(hwnd_);
        return 0;
    }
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
        RECT rc{0, 0, ScaleDpi(880, dpi), ScaleDpi(620, dpi)};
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
        float s = DpiOf(hwnd_) / 96.0f;
        float x = GET_X_LPARAM(lParam) / s, y = GET_Y_LPARAM(lParam) / s;
        int nf = -1;
        if (const FilterPill* p = pillAt(x, y)) nf = p->index;
        int nb = InRect(backRect_, x, y) ? 1 : -1;
        int nr = rowAt(x, y);
        int na = -1;
        if (InRect(replayRect_, x, y) && canReplaySelected()) na = 0;
        else if (InRect(resumeRect_, x, y) && canResumeSelected()) na = 1;
        if (nf != hoverFilter_ || nb != hoverBack_ || nr != hoverRow_ || na != hoverAction_) {
            hoverFilter_ = nf; hoverBack_ = nb; hoverRow_ = nr; hoverAction_ = na;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hoverFilter_ != -1 || hoverBack_ != -1 || hoverRow_ != -1 || hoverAction_ != -1) {
            hoverFilter_ = -1; hoverBack_ = -1; hoverRow_ = -1; hoverAction_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(hwnd_, &p);
            float s = dpi_ / 96.0f;
            float x = p.x / s, y = p.y / s;
            bool action = (InRect(replayRect_, x, y) && canReplaySelected()) ||
                          (InRect(resumeRect_, x, y) && canResumeSelected());
            if (InRect(backRect_, x, y) || pillAt(x, y) || rowAt(x, y) >= 0 || action) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN: {
        float s = dpi_ / 96.0f;
        float x = GET_X_LPARAM(lParam) / s, y = GET_Y_LPARAM(lParam) / s;
        if (InRect(backRect_, x, y)) { PostMessageW(hwnd_, WM_CLOSE, 0, 0); return 0; }
        if (const FilterPill* p = pillAt(x, y)) {
            if (p->index != filter_) {
                filter_ = p->index;
                selectedId_ = 0;
                reload();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        if (InRect(replayRect_, x, y)) {
            if (canReplaySelected()) openRecordViewer(selectedId_, false);
            return 0;
        }
        if (InRect(resumeRect_, x, y)) {
            if (canResumeSelected()) openRecordViewer(selectedId_, true);
            return 0;
        }
        int row = rowAt(x, y);
        if (row >= 0) {
            selectGame(games_[(size_t)row].id, true);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT p{};
        GetCursorPos(&p);
        ScreenToClient(hwnd_, &p);
        float s = dpi_ / 96.0f;
        float x = p.x / s, y = p.y / s;
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int step = delta > 0 ? -2 : 2;
        if (InRect(listRect_, x, y)) {
            int visible = std::max(1, (int)(listRowsRect_.Height / 50.0f));
            int maxScroll = std::max(0, (int)games_.size() - visible);
            listScroll_ = std::clamp(listScroll_ + step, 0, maxScroll);
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (InRect(detailRect_, x, y)) {
            int visible = std::max(1, (int)(detailMovesRect_.Height / 23.0f));
            int maxScroll = std::max(0, (int)moves_.size() - visible);
            detailScroll_ = std::clamp(detailScroll_ + step, 0, maxScroll);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        if (wParam == VK_ESCAPE) { PostMessageW(hwnd_, WM_CLOSE, 0, 0); return 0; }
        if (wParam == VK_UP || wParam == VK_DOWN) {
            if (!games_.empty()) {
                int cur = -1;
                for (int i = 0; i < (int)games_.size(); ++i) if (games_[(size_t)i].id == selectedId_) { cur = i; break; }
                if (wParam == VK_UP) cur = std::max(0, cur - 1);
                else cur = std::min((int)games_.size() - 1, cur + 1);
                selectGame(games_[(size_t)cur].id, true);
                int visible = std::max(1, (int)(listRowsRect_.Height / 50.0f));
                if (cur < listScroll_) listScroll_ = cur;
                if (cur >= listScroll_ + visible) listScroll_ = cur - visible + 1;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
        } else if (wParam == VK_PRIOR || wParam == VK_NEXT) {
            int visible = std::max(1, (int)(detailMovesRect_.Height / 23.0f));
            int maxScroll = std::max(0, (int)moves_.size() - visible);
            if (wParam == VK_PRIOR) detailScroll_ = std::clamp(detailScroll_ - visible, 0, maxScroll);
            else detailScroll_ = std::clamp(detailScroll_ + visible, 0, maxScroll);
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (wParam == VK_RETURN) {
            if (canReplaySelected()) openRecordViewer(selectedId_, false);
        }
        return 0;
    }
    case WM_CLOSE:
        if (viewer_) {
            viewer_->closeNow();
            viewer_.reset();
        }
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        if (parent_ && IsWindow(parent_)) {
            EnableWindow(parent_, TRUE);
            SetForegroundWindow(parent_);
            PostMessageW(parent_, kMsgChildClosed, 0, 0);
        }
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

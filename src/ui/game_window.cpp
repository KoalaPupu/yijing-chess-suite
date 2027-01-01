#include "game_window.h"
#include "app.h"
#include "theme.h"
#include "../core/go_engine.h"
#include "../core/gomoku_engine.h"
#include "../core/xiangqi_engine.h"
#include "../core/chess_engine.h"
#include "../core/junqi_engine.h"
#include "../util.h"
#include "../resource.h"

#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Gdiplus;
using namespace ui;

namespace {

bool InRect(const RectF& r, float x, float y) {
    return x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height;
}

Color CheckerColor(int row, int col) {
    return ((row + col) & 1) ? C(181, 137, 96) : C(240, 222, 191);
}

std::wstring resultWinner(GameResult r) {
    if (r == GameResult::HumanWin) return L"human";
    if (r == GameResult::AIWin) return L"ai";
    if (r == GameResult::Draw) return L"draw";
    return L"";
}

bool IsUnfinishedResult(const std::wstring& r) {
    return r == L"ongoing" || r == L"abandoned";
}

std::wstring ArchiveResultLabel(const std::wstring& r) {
    if (r == L"human_win") return L"你胜";
    if (r == L"ai_win") return L"电脑胜";
    if (r == L"draw") return L"和棋";
    if (r == L"abandoned") return L"未完成";
    if (r == L"ongoing") return L"进行中";
    return L"未知";
}

std::vector<ArchiveMove> ToArchiveMoves(const std::vector<MoveRecord>& source, int count) {
    std::vector<ArchiveMove> out;
    int n = std::min<int>(count, (int)source.size());
    if (n < 0) n = 0;
    out.reserve((size_t)n);
    for (int i = 0; i < n; ++i) {
        const MoveRecord& mr = source[(size_t)i];
        Move m;
        m.from = mr.fromCell;
        m.to = mr.toCell;
        m.promo = mr.promo;
        m.pass = mr.pass;
        out.push_back(ArchiveMove{mr.human, m});
    }
    return out;
}

void DrawGoStone(Graphics& g, float cx, float cy, float radius, bool black) {
    SolidBrush shadow(Color(44, 20, 16, 10));
    g.FillEllipse(&shadow, cx - radius + radius * 0.06f, cy - radius + radius * 0.10f, radius * 2.0f, radius * 2.0f);
    GraphicsPath p;
    p.AddEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    PathGradientBrush pg(&p);
    pg.SetCenterPoint(PointF(cx - radius * 0.30f, cy - radius * 0.34f));
    pg.SetCenterColor(black ? C(96, 100, 96) : C(255, 254, 249));
    Color ring[1] = {black ? C(5, 7, 7) : C(196, 185, 166)};
    INT count = 1;
    pg.SetSurroundColors(ring, &count);
    g.FillPath(&pg, &p);
    Pen outline(black ? C(8, 9, 9, 200) : C(134, 121, 101, 220), 1.0f);
    g.DrawEllipse(&outline, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    if (black) {
        SolidBrush gloss(Color(62, 255, 255, 255));
        g.FillEllipse(&gloss, cx - radius * 0.55f, cy - radius * 0.58f, radius * 0.48f, radius * 0.26f);
    }
}

void DrawCoordMarks(Graphics& g, float px, float py, float cell, int col, int colCount, const Color& color) {
    float d = cell * 0.115f, arm = cell * 0.15f;
    Pen pen(color, 1.35f);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            if ((col == 0 && sx < 0) || (col == colCount - 1 && sx > 0)) continue;
            float x = px + sx * d, y = py + sy * d;
            g.DrawLine(&pen, x, y, x + sx * arm, y);
            g.DrawLine(&pen, x, y, x, y + sy * arm);
        }
    }
}

void DrawChessGlyph(Graphics& g, const wchar_t* glyph, float cx, float cy, float em, bool white) {
    FontFamily& fam = const_cast<FontFamily&>(Family(L"Segoe UI Symbol"));
    GraphicsPath path;
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentNear);
    fmt.SetLineAlignment(StringAlignmentNear);
    path.AddString(glyph, 1, &fam, FontStyleRegular, em, PointF(0, 0), &fmt);
    if (path.GetPointCount() <= 0) return;
    RectF b;
    path.GetBounds(&b);
    Matrix mat;
    mat.Translate(cx - b.X - b.Width / 2.0f, cy - b.Y - b.Height / 2.0f);
    path.Transform(&mat);

    GraphicsState st = g.Save();
    g.TranslateTransform(em * 0.035f, em * 0.055f);
    SolidBrush sh(C(0, 0, 0, 55));
    g.FillPath(&sh, &path);
    g.Restore(st);

    if (white) {
        SolidBrush fill(C(250, 244, 232));
        g.FillPath(&fill, &path);
        Pen outline(C(52, 43, 34), std::max(1.3f, em * 0.032f));
        g.DrawPath(&outline, &path);
        Pen inner(C(255, 255, 255, 130), 0.7f);
        g.DrawPath(&inner, &path);
    } else {
        SolidBrush fill(C(43, 40, 36));
        g.FillPath(&fill, &path);
        Pen outline(C(22, 19, 16), std::max(1.0f, em * 0.026f));
        g.DrawPath(&outline, &path);
    }
}

const wchar_t* ChessGlyph(int piece) {
    switch (std::abs(piece)) {
    case 6: return L"♚";
    case 5: return L"♛";
    case 4: return L"♜";
    case 3: return L"♝";
    case 2: return L"♞";
    case 1: return L"♟";
    default: return L"";
    }
}

const wchar_t* XiangqiChar(int piece) {
    static const wchar_t* red[7] = {L"帅", L"仕", L"相", L"马", L"车", L"炮", L"兵"};
    static const wchar_t* black[7] = {L"将", L"士", L"象", L"马", L"车", L"炮", L"卒"};
    if (piece <= 0) return L"";
    int t = (piece - 1) % 7;
    return piece <= 7 ? red[t] : black[t];
}

} // namespace

ATOM GameWindow::registerClass(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &GameWindow::wndProc;
    wc.hInstance = inst;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, LR_DEFAULTSIZE);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kGameWindowClass;
    return RegisterClassExW(&wc);
}

GameWindow::GameWindow(HINSTANCE inst, HWND parent, Database* db, GameType type, AiDifficulty difficulty)
    : inst_(inst), parent_(parent), db_(db), type_(type), difficulty_(difficulty) {
    engine_ = createEngine(type_);
    if (engine_) engine_->setDifficulty(difficulty_);
}

GameWindow::GameWindow(HINSTANCE inst, HWND parent, Database* db, long long archiveId, bool resume)
    : inst_(inst), parent_(parent), db_(db), type_(GameType::Go), archiveWindow_(true),
      resumeWindow_(resume), fromRecords_(true), archiveId_(archiveId) {
    mode_ = resume ? Mode::Live : Mode::Replay;
    if (!db_ || !db_->available()) {
        archiveError_ = L"棋谱库暂时不可用。";
        return;
    }
    if (!db_->gameById(archiveId, &archiveRecord_)) {
        archiveError_ = L"找不到这局棋谱。";
        return;
    }
    if (!gameTypeFromKey(archiveRecord_.typeKey, type_)) {
        archiveError_ = L"无法识别这局棋谱的棋种。";
        return;
    }
    difficulty_ = difficultyFromKey(archiveRecord_.difficulty);
    archiveMoves_ = db_->moves(archiveId);
    if (archiveRecord_.archiveVersion < 2) {
        archiveError_ = L"该记录由旧版本写入，缺少棋盘还原数据；只能查看文字着法。";
        return;
    }
    if (resume && !IsUnfinishedResult(archiveRecord_.result)) {
        archiveError_ = L"这局对弈已经结束，不能断点续下。";
        return;
    }
    if (!loadArchiveEngine((int)archiveMoves_.size())) return;
    if (resume && engine_->isOver()) {
        archiveError_ = L"该局面已经终局，无法续下。";
        engine_.reset();
        return;
    }
}

GameWindow::~GameWindow() {
    if (hwnd_ && IsWindow(hwnd_)) {
        KillTimer(hwnd_, kAiTimerId);
        abandonCurrent();
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool GameWindow::create() {
    if (!engine_) return false;
    int dpi = parent_ ? DpiOf(parent_) : 96;
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT rc{0, 0, ScaleDpi(1168, dpi), ScaleDpi(836, dpi)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    RECT pos = CenterRectOn(parent_, rc.right - rc.left, rc.bottom - rc.top);
    std::wstring title = windowTitle();
    hwnd_ = CreateWindowExW(0, kGameWindowClass, title.c_str(), style, pos.left, pos.top,
                            pos.right - pos.left, pos.bottom - pos.top, parent_, nullptr, inst_, this);
    if (!hwnd_) return false;
    dpi_ = DpiOf(hwnd_);
    if (archiveWindow_) {
        if (resumeWindow_) {
            if (!beginLiveResume()) {
                DestroyWindow(hwnd_);
                hwnd_ = nullptr;
                return false;
            }
        }
    } else {
        startNewGame();
    }
    SetWindowTextW(hwnd_, windowTitle().c_str());
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    if (parent_) EnableWindow(parent_, FALSE);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    return true;
}

LRESULT CALLBACK GameWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    GameWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<GameWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<GameWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->handle(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

float GameWindow::dipX(LPARAM lParam) const { return (float)GET_X_LPARAM(lParam) / scale_; }
float GameWindow::dipY(LPARAM lParam) const { return (float)GET_Y_LPARAM(lParam) / scale_; }

void GameWindow::clearSelection() {
    selected_ = -1;
    targets_.clear();
}

void GameWindow::createGameRecord() {
    if (!engine_ || engine_->inSetup() || !db_ || !db_->available()) return;
    gameId_ = db_->createGame(gameTypeKey(type_), gameTypeName(type_), engine_->humanLabel(), engine_->aiLabel(),
                              difficultyKey(difficulty_), util::nowLocalString(), 2, engine_->archiveInitialState());
    recordedMoves_ = 0;
    carriedDurationSec_ = 0;
    resultSaved_ = false;
    startTick_ = GetTickCount64();
}

void GameWindow::startNewGame() {
    if (hwnd_ && IsWindow(hwnd_)) KillTimer(hwnd_, kAiTimerId);
    if (!engine_) engine_ = createEngine(type_);
    engine_->setDifficulty(difficulty_);
    engine_->newGame();
    mode_ = Mode::Live;
    archiveWindow_ = false;
    resumeWindow_ = false;
    basePly_ = 0;
    carriedDurationSec_ = 0;
    thinking_ = false;
    resultSaved_ = false;
    recordedMoves_ = 0;
    selected_ = -1;
    targets_.clear();
    historyScroll_ = 0;
    hoverCell_ = -1;
    startTick_ = GetTickCount64();
    gameId_ = 0;
    if (!engine_->inSetup()) createGameRecord();
    updateWindowTitle();
}

std::wstring GameWindow::windowTitle() const {
    if (mode_ == Mode::Replay) {
        return std::wstring(L"弈境 · ") + gameTypeName(type_) + L" · 棋谱复盘 #" + std::to_wstring(archiveId_);
    }
    if (resumeWindow_) {
        return std::wstring(L"弈境 · ") + gameTypeName(type_) + L" · 断点续下 #" + std::to_wstring(archiveId_);
    }
    return std::wstring(L"弈境 · ") + gameTypeName(type_);
}

void GameWindow::updateWindowTitle() {
    if (hwnd_ && IsWindow(hwnd_)) SetWindowTextW(hwnd_, windowTitle().c_str());
}

bool GameWindow::loadArchiveEngine(int step) {
    if (step < 0 || step > (int)archiveMoves_.size()) return false;
    std::vector<ArchiveMove> moves = ToArchiveMoves(archiveMoves_, (int)archiveMoves_.size());
    std::wstring err;
    auto e = buildEngineFromArchive(type_, difficulty_, archiveRecord_.initialState, moves, step, &err);
    if (!e) {
        archiveError_ = err.empty() ? L"无法还原棋谱局面" : err;
        return false;
    }
    engine_ = std::move(e);
    replayStep_ = step;
    thinking_ = false;
    clearSelection();
    historyScroll_ = 0;
    hoverCell_ = -1;
    return true;
}

void GameWindow::setReplayStep(int step) {
    if (mode_ != Mode::Replay) return;
    int maxStep = (int)archiveMoves_.size();
    int next = std::clamp(step, 0, maxStep);
    if (engine_ && next == replayStep_) return;
    if (!loadArchiveEngine(next)) {
        MessageBoxW(hwnd_, archiveError_.c_str(), L"棋谱复盘", MB_OK | MB_ICONWARNING);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool GameWindow::beginLiveResume() {
    if (!archiveWindow_ || !engine_ || !db_ || !db_->available()) {
        archiveError_ = L"棋谱库暂时不可用，无法恢复这局对弈。";
        return false;
    }
    if (!db_->reopenGame(archiveId_)) {
        archiveError_ = L"无法在棋谱库中恢复这局对弈。";
        return false;
    }
    mode_ = Mode::Live;
    resumeWindow_ = true;
    gameId_ = archiveId_;
    recordedMoves_ = (int)engine_->history().size();
    basePly_ = recordedMoves_;
    carriedDurationSec_ = archiveRecord_.durationSec;
    startTick_ = GetTickCount64();
    resultSaved_ = false;
    thinking_ = false;
    clearSelection();
    historyScroll_ = 0;
    if (hwnd_ && IsWindow(hwnd_)) {
        KillTimer(hwnd_, kAiTimerId);
        if (!engine_->isOver() && !engine_->humanTurn()) {
            thinking_ = true;
            SetTimer(hwnd_, kAiTimerId, 300, nullptr);
        }
        updateWindowTitle();
    }
    return true;
}

bool GameWindow::continueOriginal() {
    if (mode_ != Mode::Replay || !engine_ || !IsUnfinishedResult(archiveRecord_.result)) return false;
    if (replayStep_ != (int)archiveMoves_.size() || engine_->isOver()) return false;
    if (!beginLiveResume()) return false;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

bool GameWindow::branchAtCurrentStep() {
    if (mode_ != Mode::Replay || !engine_ || engine_->isOver()) return false;
    if (!db_ || !db_->available()) {
        archiveError_ = L"棋谱库暂时不可用，无法创建新棋局。";
        return false;
    }
    int prefix = replayStep_;
    if (prefix < 0 || prefix > (int)archiveMoves_.size()) return false;
    long long newId = db_->createGame(gameTypeKey(type_), gameTypeName(type_), engine_->humanLabel(), engine_->aiLabel(),
                                      difficultyKey(difficulty_), util::nowLocalString(), 2,
                                      archiveRecord_.initialState, archiveId_, prefix);
    if (newId <= 0) {
        archiveError_ = L"无法创建新棋局记录。";
        return false;
    }
    for (int i = 0; i < prefix; ++i) {
        const MoveRecord& mr = archiveMoves_[(size_t)i];
        std::wstring fromSq, toSq;
        if (!mr.pass) {
            fromSq = std::to_wstring(mr.fromCell);
            toSq = std::to_wstring(mr.toCell);
        }
        if (!db_->addMove(newId, i + 1, mr.human, fromSq, toSq, mr.notation,
                          mr.fromCell, mr.toCell, mr.promo, mr.pass)) {
            db_->deleteGame(newId);
            archiveError_ = L"无法把前序着法写入新棋局。";
            return false;
        }
    }
    gameId_ = newId;
    recordedMoves_ = prefix;
    basePly_ = prefix;
    carriedDurationSec_ = 0;
    startTick_ = GetTickCount64();
    resultSaved_ = false;
    thinking_ = false;
    mode_ = Mode::Live;
    resumeWindow_ = false;
    archiveWindow_ = false;
    clearSelection();
    historyScroll_ = 0;
    if (hwnd_ && IsWindow(hwnd_)) {
        KillTimer(hwnd_, kAiTimerId);
        if (!engine_->isOver() && !engine_->humanTurn()) {
            thinking_ = true;
            SetTimer(hwnd_, kAiTimerId, 300, nullptr);
        }
        updateWindowTitle();
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void GameWindow::syncMovesToDb() {
    if (!db_ || !db_->available() || gameId_ <= 0 || !engine_) return;
    const auto& hist = engine_->history();
    for (int i = recordedMoves_; i < (int)hist.size(); ++i) {
        const auto& h = hist[(size_t)i];
        std::wstring from, to;
        if (!h.move.pass) {
            from = std::to_wstring(h.move.from);
            to = std::to_wstring(h.move.to);
        }
        db_->addMove(gameId_, i + 1, h.human, from, to, h.archiveNotation.empty() ? h.notation : h.archiveNotation,
                     h.move.from, h.move.to, h.move.promo, h.move.pass);
    }
    if ((int)hist.size() > recordedMoves_) recordedMoves_ = (int)hist.size();
}

void GameWindow::finalizeGame() {
    if (resultSaved_ || !engine_ || !engine_->isOver()) return;
    if (mode_ != Mode::Replay && db_ && db_->available() && gameId_ > 0) {
        int duration = carriedDurationSec_ + (int)((GetTickCount64() - startTick_) / 1000ULL);
        db_->finishGame(gameId_, resultKey(engine_->result()), engine_->reason(), resultWinner(engine_->result()),
                        util::nowLocalString(), duration, recordedMoves_);
    }
    resultSaved_ = true;
}

void GameWindow::abandonCurrent() {
    if (!engine_ || resultSaved_ || engine_->isOver()) return;
    if (mode_ == Mode::Replay) {
        resultSaved_ = true;
        return;
    }
    if (db_ && db_->available() && gameId_ > 0) {
        if (recordedMoves_ == 0) {
            db_->deleteGame(gameId_);
        } else {
            int duration = carriedDurationSec_ + (int)((GetTickCount64() - startTick_) / 1000ULL);
            db_->finishGame(gameId_, L"abandoned", L"对局中止", L"", util::nowLocalString(), duration, recordedMoves_);
        }
    }
    resultSaved_ = true;
}

void GameWindow::closeNow() {
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    KillTimer(hwnd_, kAiTimerId);
    thinking_ = false;
    abandonCurrent();
    HWND h = hwnd_;
    DestroyWindow(h);
    hwnd_ = nullptr;
}

void GameWindow::undoMove() {
    if (replayMode() || !engine_ || thinking_ || engine_->isOver() || engine_->inSetup()) return;
    if ((int)engine_->history().size() < basePly_ + 2) return;
    if (!engine_->undo()) return;
    KillTimer(hwnd_, kAiTimerId);
    thinking_ = false;
    clearSelection();
    historyScroll_ = 0;
    int count = (int)engine_->history().size();
    if (db_ && db_->available() && gameId_ > 0) db_->truncateMoves(gameId_, count);
    recordedMoves_ = count;
    resultSaved_ = false;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

int GameWindow::choosePromotion() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return 5;
    AppendMenuW(menu, MF_STRING | MF_DISABLED | MF_GRAYED, 0, L"兵升变为：");
    AppendMenuW(menu, MF_STRING, 1, L"后　Queen");
    AppendMenuW(menu, MF_STRING, 2, L"车　Rook");
    AppendMenuW(menu, MF_STRING, 3, L"象　Bishop");
    AppendMenuW(menu, MF_STRING, 4, L"马　Knight");
    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    int cmd = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_TOPALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    switch (cmd) {
    case 1: return 5;
    case 2: return 4;
    case 3: return 3;
    case 4: return 2;
    default: return 0;
    }
}

void GameWindow::handleHumanMove(int from, int to) {
    if (replayMode() || !engine_ || thinking_ || engine_->isOver() || engine_->inSetup() || !engine_->humanTurn()) return;
    Move m;
    m.from = from;
    m.to = to;
    if (engine_->needsPromotion(from, to)) {
        int pr = choosePromotion();
        if (pr == 0) return;
        m.promo = pr;
    }
    if (!engine_->playHuman(m)) {
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    clearSelection();
    syncMovesToDb();
    historyScroll_ = 0;
    if (engine_->isOver()) {
        thinking_ = false;
        finalizeGame();
        MessageBeep(MB_OK);
    } else {
        thinking_ = true;
        SetTimer(hwnd_, kAiTimerId, 300, nullptr);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void GameWindow::onAiTimer() {
    KillTimer(hwnd_, kAiTimerId);
    if (replayMode() || !engine_ || !thinking_) return;
    thinking_ = false;
    if (engine_->isOver()) {
        finalizeGame();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    Move m = engine_->chooseAI();
    if (!engine_->playAI(m)) {
        engine_->forceResult(GameResult::HumanWin, L"电脑无合法着法");
    }
    syncMovesToDb();
    historyScroll_ = 0;
    if (engine_->isOver()) {
        finalizeGame();
        MessageBeep(MB_OK);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void GameWindow::onButton(int id) {
    switch (id) {
    case BtnBack:
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        break;
    case BtnNew:
        if (replayMode() || thinking_ || setupMode()) return;
        abandonCurrent();
        startNewGame();
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    case BtnUndo:
        undoMove();
        break;
    case BtnResign:
        if (replayMode() || !engine_ || thinking_ || engine_->isOver() || engine_->inSetup()) return;
        engine_->resign();
        clearSelection();
        finalizeGame();
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    case BtnFirstStep:
        setReplayStep(0);
        break;
    case BtnPrevStep:
        setReplayStep(replayStep_ - 1);
        break;
    case BtnNextStep:
        setReplayStep(replayStep_ + 1);
        break;
    case BtnLastStep:
        setReplayStep((int)archiveMoves_.size());
        break;
    case BtnBranch:
        if (!branchAtCurrentStep()) {
            if (!archiveError_.empty()) MessageBoxW(hwnd_, archiveError_.c_str(), L"从当前步开始对弈", MB_OK | MB_ICONWARNING);
        }
        break;
    case BtnContinue:
        if (!continueOriginal()) {
            if (!archiveError_.empty()) MessageBoxW(hwnd_, archiveError_.c_str(), L"断点续下", MB_OK | MB_ICONWARNING);
        }
        break;
    case BtnStart:
        if (!engine_ || !setupMode()) return;
        if (!engine_->setupStart()) {
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        clearSelection();
        createGameRecord();
        thinking_ = false;
        historyScroll_ = 0;
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    case BtnShuffle:
        if (!engine_ || !setupMode()) return;
        engine_->setupRandomize();
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    case BtnPass: {
        if (!engine_ || thinking_ || engine_->isOver() || !engine_->isPassAvailable()) return;
        Move m;
        m.pass = true;
        if (engine_->playHuman(m)) {
            clearSelection();
            syncMovesToDb();
            historyScroll_ = 0;
            if (engine_->isOver()) {
                finalizeGame();
                MessageBeep(MB_OK);
            } else {
                thinking_ = true;
                SetTimer(hwnd_, kAiTimerId, 300, nullptr);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        break;
    }
    default:
        break;
    }
}

void GameWindow::handleSetupClick(int cell) {
    if (!engine_ || !engine_->inSetup()) return;
    if (cell < 0) {
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    const auto* jq = static_cast<const JunqiEngine*>(engine_.get());
    JunqiEngine::Cell c = jq->cellAt(cell);
    if (c.owner != 0 || JunqiEngine::isCampNode(cell)) {
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (selected_ < 0) {
        selected_ = cell;
    } else if (selected_ == cell) {
        clearSelection();
    } else {
        engine_->setupSwap(selected_, cell);
        clearSelection();
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void GameWindow::onBoardClick(float x, float y) {
    if (replayMode() || !engine_ || engine_->isOver() || thinking_) return;
    int cell = hitCell(x, y);
    if (engine_->inSetup()) {
        handleSetupClick(cell);
        return;
    }
    if (!engine_->humanTurn()) return;
    if (cell < 0) {
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (type_ == GameType::Go) {
        // Go is a placement game: clicking any legal empty intersection places a stone.
        const auto* go = static_cast<const GoEngine*>(engine_.get());
        if (go->pieceAt(cell) != 0) return;
        std::vector<int> places = go->placements();
        if (std::find(places.begin(), places.end(), cell) != places.end()) {
            handleHumanMove(cell, cell);
        }
        return;
    }
    if (type_ == GameType::Gomoku) {
        const auto* gm = static_cast<const GomokuEngine*>(engine_.get());
        if (gm->pieceAt(cell) == 0) handleHumanMove(cell, cell);
        return;
    }
    if (selected_ >= 0 && std::find(targets_.begin(), targets_.end(), cell) != targets_.end()) {
        int from = selected_;
        handleHumanMove(from, cell);
        return;
    }
    if (engine_->canSelect(cell)) {
        if (selected_ == cell) {
            clearSelection();
        } else {
            selected_ = cell;
            targets_ = engine_->targets(cell);
        }
    } else {
        clearSelection();
    }
    hoverCell_ = -1;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

const GameWindow::Button* GameWindow::hitButton(float x, float y) const {
    for (const auto& b : buttons_) if (b.enabled && InRect(b.rect, x, y)) return &b;
    return nullptr;
}

int GameWindow::hitCell(float x, float y) const {
    if (!engine_) return -1;
    if (type_ == GameType::Go || type_ == GameType::Gomoku) {
        if (!InRect(boardRect_, x, y)) return -1;
        int n = engine_->cols();
        int c = (int)std::lround((x - gridX_) / cellW_);
        int r = (int)std::lround((y - gridY_) / cellH_);
        if (c < 0 || c >= n || r < 0 || r >= n) return -1;
        float px = gridX_ + c * cellW_, py = gridY_ + r * cellH_;
        if (std::hypot(x - px, y - py) > cellW_ * 0.55f) return -1;
        return r * n + c;
    }
    if (type_ == GameType::Xiangqi) {
        if (!InRect(boardRect_, x, y)) return -1;
        int c = (int)std::lround((x - gridX_) / cellW_);
        int r = (int)std::lround((y - gridY_) / cellH_);
        if (c < 0 || c >= 9 || r < 0 || r >= 10) return -1;
        float px = gridX_ + c * cellW_, py = gridY_ + r * cellH_;
        if (std::hypot(x - px, y - py) > cellW_ * 0.60f) return -1;
        return r * 9 + c;
    }
    if (!InRect(boardRect_, x, y)) return -1;
    if (x < gridX_ || y < gridY_ || x >= gridX_ + gridW_ || y >= gridY_ + gridH_) return -1;
    int c = (int)std::floor((x - gridX_) / cellW_);
    int r = (int)std::floor((y - gridY_) / cellH_);
    if (c < 0 || c >= engine_->cols() || r < 0 || r >= engine_->rows()) return -1;
    return r * engine_->cols() + c;
}

void GameWindow::layout(float w, float h) {
    width_ = w;
    height_ = h;
    const float pad = 26.0f, top = 92.0f, bottom = 24.0f, sideW = 312.0f;
    sideRect_ = RectF(w - pad - sideW, top, sideW, h - top - bottom);
    boardArea_ = RectF(pad, top, sideRect_.X - pad - 22.0f, h - top - bottom);
    RectF area = boardArea_;
    if (area.Width < 80.0f || area.Height < 80.0f) { boardRect_ = area; }
    else if (type_ == GameType::Go || type_ == GameType::Gomoku) {
        int n = engine_ ? engine_->cols() : (type_ == GameType::Go ? 19 : 15);
        float side = std::min(area.Width, area.Height);
        boardRect_ = RectF(area.X + (area.Width - side) / 2.0f, area.Y + (area.Height - side) / 2.0f, side, side);
        float margin = side * (type_ == GameType::Go ? 0.115f : 0.105f);
        gridX_ = boardRect_.X + margin;
        gridY_ = boardRect_.Y + margin;
        cellW_ = cellH_ = (side - 2.0f * margin) / (float)(n - 1);
        gridW_ = gridH_ = cellW_ * (float)(n - 1);
    } else if (type_ == GameType::Xiangqi) {
        float margin = 40.0f;
        float cell = std::min((area.Width - 2.0f * margin) / 8.0f, (area.Height - 2.0f * margin) / 9.0f);
        float bw = 8.0f * cell + 2.0f * margin, bh = 9.0f * cell + 2.0f * margin;
        boardRect_ = RectF(area.X + (area.Width - bw) / 2.0f, area.Y + (area.Height - bh) / 2.0f, bw, bh);
        gridX_ = boardRect_.X + margin;
        gridY_ = boardRect_.Y + margin;
        cellW_ = cellH_ = cell;
        gridW_ = cell * 8.0f;
        gridH_ = cell * 9.0f;
    } else if (type_ == GameType::Chess) {
        float margin = 12.0f;
        float cell = std::min((area.Width - 2.0f * margin) / 8.0f, (area.Height - 2.0f * margin) / 8.0f);
        float side = 8.0f * cell + 2.0f * margin;
        boardRect_ = RectF(area.X + (area.Width - side) / 2.0f, area.Y + (area.Height - side) / 2.0f, side, side);
        gridX_ = boardRect_.X + margin;
        gridY_ = boardRect_.Y + margin;
        cellW_ = cellH_ = cell;
        gridW_ = gridH_ = cell * 8.0f;
    } else { // Junqi
        float margin = 14.0f;
        float ch = (area.Height - 2.0f * margin) / 12.0f;
        float cw = std::min((area.Width - 2.0f * margin) / 5.0f, ch * 1.65f);
        float bw = 5.0f * cw + 2.0f * margin, bh = 12.0f * ch + 2.0f * margin;
        boardRect_ = RectF(area.X + (area.Width - bw) / 2.0f, area.Y + (area.Height - bh) / 2.0f, bw, bh);
        gridX_ = boardRect_.X + margin;
        gridY_ = boardRect_.Y + margin;
        cellW_ = cw;
        cellH_ = ch;
        gridW_ = 5.0f * cw;
        gridH_ = 12.0f * ch;
    }

    // Sidebar geometry and buttons.
    buttons_.clear();
    const float sidePad = 22.0f;
    buttons_.push_back(Button{BtnBack, fromRecords_ ? L"← 返回记录" : L"← 返回大厅", RectF(pad, 20.0f, 128.0f, 40.0f), true});
    float totalW = 100.0f + 84.0f + 84.0f + 20.0f;
    float x0 = w - pad - totalW;
    bool busy = thinking_ || !engine_;
    bool ended = engine_ && engine_->isOver();
    bool setup = setupMode();
    passRect_ = RectF();
    startRect_ = RectF();
    shuffleRect_ = RectF();
    firstRect_ = prevRect_ = nextRect_ = lastRect_ = branchRect_ = continueRect_ = RectF();
    float xSide = sideRect_.X + sidePad;
    float wSide = sideRect_.Width - 2.0f * sidePad;
    int infoCount = engine_ ? (int)engine_->infoLines().size() : 0;
    float afterInfo = sideRect_.Y + 270.0f + infoCount * 20.0f + 8.0f;

    if (replayMode()) {
        const float gap = 6.0f;
        const float navW = (wSide - 3.0f * gap) / 4.0f;
        firstRect_ = RectF(xSide, afterInfo, navW, 36.0f);
        prevRect_ = RectF(xSide + navW + gap, afterInfo, navW, 36.0f);
        nextRect_ = RectF(xSide + 2.0f * (navW + gap), afterInfo, navW, 36.0f);
        lastRect_ = RectF(xSide + 3.0f * (navW + gap), afterInfo, navW, 36.0f);
        int maxStep = (int)archiveMoves_.size();
        buttons_.push_back(Button{BtnFirstStep, L"开局", firstRect_, replayStep_ > 0});
        buttons_.push_back(Button{BtnPrevStep, L"上一步", prevRect_, replayStep_ > 0});
        buttons_.push_back(Button{BtnNextStep, L"下一步", nextRect_, replayStep_ < maxStep});
        buttons_.push_back(Button{BtnLastStep, L"终局", lastRect_, replayStep_ < maxStep});
        float y = firstRect_.GetBottom() + 10.0f;
        branchRect_ = RectF(xSide, y, wSide, 44.0f);
        bool canBranch = engine_ && !engine_->isOver();
        buttons_.push_back(Button{BtnBranch, L"从当前步开始对弈", branchRect_, canBranch});
        y = branchRect_.GetBottom() + 10.0f;
        if (IsUnfinishedResult(archiveRecord_.result)) {
            bool canContinue = engine_ && !engine_->isOver() && replayStep_ >= maxStep;
            continueRect_ = RectF(xSide, y, wSide, 38.0f);
            buttons_.push_back(Button{BtnContinue, L"继续原对局", continueRect_, canContinue});
            y = continueRect_.GetBottom() + 10.0f;
        }
        float histTop = y + 26.0f;
        float histBottom = sideRect_.GetBottom() - 30.0f;
        historyRect_ = RectF(xSide, histTop, wSide, std::max(24.0f, histBottom - histTop));
        return;
    }

    buttons_.push_back(Button{BtnNew, L"新对局", RectF(x0, 20.0f, 100.0f, 40.0f), !busy && !setup});
    buttons_.push_back(Button{BtnUndo, L"悔棋", RectF(x0 + 110.0f, 20.0f, 84.0f, 40.0f), engine_ && !busy && !ended && !setup && engine_->canUndo() && (int)engine_->history().size() >= basePly_ + 2});
    buttons_.push_back(Button{BtnResign, L"认输", RectF(x0 + 204.0f, 20.0f, 84.0f, 40.0f), engine_ && !busy && !ended && !setup});

    if (setup) {
        startRect_ = RectF(xSide, afterInfo, wSide, 44.0f);
        shuffleRect_ = RectF(xSide, startRect_.GetBottom() + 10.0f, wSide, 38.0f);
        buttons_.push_back(Button{BtnStart, L"开始对局", startRect_, true});
        buttons_.push_back(Button{BtnShuffle, L"随机布阵", shuffleRect_, true});
        float guideTop = shuffleRect_.GetBottom() + 16.0f;
        float guideBottom = sideRect_.GetBottom() - 30.0f;
        historyRect_ = RectF(xSide, guideTop, wSide, std::max(60.0f, guideBottom - guideTop));
    } else if (type_ == GameType::Go) {
        passRect_ = RectF(xSide, afterInfo, wSide, 36.0f);
        bool canPass = engine_ && !busy && !ended && engine_->isPassAvailable();
        buttons_.push_back(Button{BtnPass, L"停一手", passRect_, canPass});
        float histTop = passRect_.GetBottom() + 12.0f + 26.0f;
        float histBottom = sideRect_.GetBottom() - 30.0f;
        historyRect_ = RectF(xSide, histTop, wSide, std::max(24.0f, histBottom - histTop));
    } else {
        float histTop = afterInfo + 26.0f;
        float histBottom = sideRect_.GetBottom() - 30.0f;
        historyRect_ = RectF(xSide, histTop, wSide, std::max(24.0f, histBottom - histTop));
    }
}

void GameWindow::paint(HDC hdc) {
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
    GradientRect(g, RectF(0, 0, width_, height_), C(250, 247, 240), C(236, 227, 212), 70.0f);

    drawBoard(g);
    if (engine_ && engine_->isOver() && !replayMode()) drawResultOverlay(g);
    drawSidebar(g);
    drawHeader(g);

    Graphics screen(hdc);
    screen.SetCompositingMode(CompositingModeSourceCopy);
    screen.DrawImage(&bmp, 0, 0);
}

void GameWindow::drawButton(Graphics& g, const Button& b) const {
    bool hover = (hoverBtn_ == b.id) && b.enabled;
    RectF r = b.rect;
    if (b.id == BtnBack) {
        ShadowRound(g, r, 20.0f, 3.0f, 28);
        FillRoundGradient(g, r, 20.0f, hover ? C(34, 67, 55) : C(26, 53, 43), hover ? C(18, 41, 33) : C(15, 35, 29), 90.0f);
        Text(g, b.label, r, 13.0f, hover ? kGoldLight : kCream, 0, 1, 1);
        return;
    }
    if (b.id == BtnNew || b.id == BtnStart || b.id == BtnBranch) {
        if (b.enabled) {
            ShadowRound(g, r, 20.0f, 3.0f, 24);
            FillRoundGradient(g, r, 20.0f, hover ? C(248, 223, 171) : C(230, 193, 121), hover ? C(229, 185, 105) : C(205, 156, 74), 90.0f);
            Text(g, b.label, r, 13.0f, C(29, 38, 32), 1, 1, 1);
        } else {
            FillRound(g, r, 20.0f, C(230, 222, 208, 180));
            Text(g, b.label, r, 13.0f, kFaint, 0, 1, 1);
        }
        return;
    }
    if (b.id == BtnPass) {
        if (b.enabled) {
            FillRound(g, r, 18.0f, hover ? C(252, 246, 233) : C(255, 253, 249, 200));
            StrokeRound(g, r, 18.0f, hover ? kGold : C(213, 198, 173), hover ? 1.5f : 1.0f);
            Text(g, b.label, r, 13.0f, hover ? C(144, 100, 37) : kInkSoft, 1, 1);
        } else {
            FillRound(g, r, 18.0f, C(232, 224, 211, 120));
            Text(g, b.label, r, 13.0f, kFaint, 1, 1);
        }
        return;
    }
    if (b.enabled) {
        FillRound(g, r, 20.0f, hover ? C(255, 252, 245) : C(255, 253, 249, 190));
        StrokeRound(g, r, 20.0f, hover ? C(198, 166, 109) : C(219, 208, 189), hover ? 1.4f : 1.0f);
        Text(g, b.label, r, 13.0f, hover ? C(125, 86, 30) : kInkSoft, 0, 1, 1);
    } else {
        FillRound(g, r, 20.0f, C(232, 224, 211, 120));
        Text(g, b.label, r, 13.0f, kFaint, 0, 1, 1);
    }
}

void GameWindow::drawHeader(Graphics& g) const {
    Pen divider(C(221, 211, 194), 1.0f);
    g.DrawLine(&divider, 26.0f, 79.0f, width_ - 26.0f, 79.0f);
    Text(g, gameTypeName(type_), RectF(172.0f, 12.0f, width_ - 520.0f, 38.0f), 26.0f, kInk, 1, 0, 0);
    std::wstring subtitle = std::wstring(gameTypeTagline(type_)) + L" · AI " + difficultyName(difficulty_);
    if (replayMode()) {
        subtitle = L"棋谱复盘 · 第 " + std::to_wstring(replayStep_) + L" / " +
                   std::to_wstring(archiveMoves_.size()) + L" 手 · AI " + difficultyName(difficulty_);
    } else {
        if (resumeWindow_) subtitle += L" · 断点续下";
        if (setupMode()) subtitle += L" · 布阵中";
    }
    Text(g, subtitle, RectF(174.0f, 49.0f, width_ - 520.0f, 20.0f), 11.5f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    for (const auto& b : buttons_) drawButton(g, b);
}

void GameWindow::drawSidebar(Graphics& g) const {
    if (!engine_) return;
    RectF s = sideRect_;
    ShadowRound(g, s, 22.0f, 5.0f, 22);
    FillRound(g, s, 22.0f, C(253, 250, 244, 244));
    StrokeRound(g, s, 22.0f, C(226, 216, 199), 1.1f);
    const float x = s.X + 22.0f, w = s.Width - 44.0f;
    const Color accent = accentForGame((int)type_);

    SolidBrush dot(accent);
    g.FillEllipse(&dot, x, s.Y + 24.0f, 7.0f, 7.0f);
    Text(g, L"对 局 信 息", RectF(x + 14.0f, s.Y + 17.0f, w - 14.0f, 22.0f), 12.5f, kInkSoft, 1, 0, 0);

    bool ended = engine_->isOver();
    bool setup = engine_->inSetup();
    bool humanActive = !ended && (setup || engine_->humanTurn());
    bool aiActive = !ended && !setup && !engine_->humanTurn();
    auto playerBox = [&](float y, const std::wstring& label, bool active, bool human) {
        RectF r(x, y, w, 54.0f);
        FillRound(g, r, 14.0f, active ? C(255, 251, 241) : C(247, 242, 233, 170));
        StrokeRound(g, r, 14.0f, active ? WithAlpha(accent, 190) : C(230, 222, 207), active ? 1.5f : 1.0f);
        SolidBrush chip(active ? accent : (human ? C(172, 144, 102) : C(123, 133, 127)));
        g.FillEllipse(&chip, r.X + 14.0f, r.Y + 21.0f, 11.0f, 11.0f);
        Text(g, label, RectF(r.X + 34.0f, r.Y, r.Width - 92.0f, r.Height), 14.0f, active ? kInk : kInkSoft, 1, 0, 1);
        std::wstring tag;
        if (human) {
            if (setup) tag = L"布阵中";
            else if (active) tag = L"行棋中";
            else if (!ended) tag = L"等待";
        } else {
            if (active) tag = L"行棋中";
            else if (!ended && !setup) tag = L"等待";
        }
        if (!tag.empty()) {
            float tw = 54.0f;
            RectF tr(r.GetRight() - tw - 12.0f, r.Y + 15.0f, tw, 24.0f);
            FillRound(g, tr, 12.0f, active ? WithAlpha(accent, 28) : C(236, 230, 219, 180));
            Text(g, tag, tr, 10.5f, active ? accent : kFaint, 0, 1, 1);
        }
    };
    playerBox(s.Y + 52.0f, engine_->humanLabel(), humanActive, true);
    playerBox(s.Y + 114.0f, engine_->aiLabel(), aiActive, false);

    // status
    RectF sr(x, s.Y + 180.0f, w, 76.0f);
    if (ended) {
        FillRound(g, sr, 16.0f, Mix(accentSoftForGame((int)type_), C(255, 252, 246), 0.25f));
        StrokeRound(g, sr, 16.0f, WithAlpha(accent, 160), 1.3f);
    } else if (setup) {
        FillRound(g, sr, 16.0f, C(247, 238, 219));
        StrokeRound(g, sr, 16.0f, C(226, 203, 157), 1.1f);
    } else if (thinking_ || aiActive) {
        FillRound(g, sr, 16.0f, C(238, 232, 221));
        StrokeRound(g, sr, 16.0f, C(222, 212, 196), 1.0f);
    } else {
        FillRound(g, sr, 16.0f, C(247, 238, 219));
        StrokeRound(g, sr, 16.0f, C(229, 212, 176), 1.0f);
    }
    if (replayMode()) {
        std::wstring stepLine = L"第 " + std::to_wstring(replayStep_) + L" / " + std::to_wstring(archiveMoves_.size()) + L" 手";
        Text(g, stepLine, RectF(sr.X + 14.0f, sr.Y + 9.0f, sr.Width - 28.0f, 28.0f), 17.0f,
             kInk, 1, 0, 0, L"Microsoft YaHei UI", true, false);
        std::wstring src = L"原对局：" + ArchiveResultLabel(archiveRecord_.result);
        if (engine_->isOver()) src += L" · 当前局面已终局";
        Text(g, src, RectF(sr.X + 14.0f, sr.Y + 40.0f, sr.Width - 28.0f, 22.0f), 11.5f, kMuted, 0, 0, 1);
    } else {
        Text(g, engine_->statusLine(), RectF(sr.X + 14.0f, sr.Y + 8.0f, sr.Width - 28.0f, sr.Height - 16.0f), 14.0f,
             ended ? kInk : kInkSoft, ended ? 1 : 0, 1, 1, L"Microsoft YaHei UI", true, true);
    }

    // info lines
    auto info = engine_->infoLines();
    float infoY = s.Y + 270.0f;
    for (size_t i = 0; i < info.size(); ++i) {
        Text(g, info[i], RectF(x, infoY + i * 20.0f, w, 18.0f), 11.5f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
    }

    if (setup) {
        drawSetupGuide(g, historyRect_);
        Text(g, L"开始对局后，每一步才会写入棋谱", RectF(x, s.GetBottom() - 25.0f, w, 16.0f), 10.0f, kFaint, 0, 1, 0);
        return;
    }

    // history header
    float histHeaderY = historyRect_.Y - 26.0f;
    Pen divider(C(226, 216, 199), 1.0f);
    g.DrawLine(&divider, x, histHeaderY - 5.0f, x + w, histHeaderY - 5.0f);
    std::wstring histHeader = replayMode()
        ? L"当前 " + std::to_wstring(replayStep_) + L" / " + std::to_wstring(archiveMoves_.size()) + L" 手"
        : L"共 " + std::to_wstring(engine_->history().size()) + L" 手";
    Text(g, L"棋 谱", RectF(x, histHeaderY, 100.0f, 20.0f), 12.5f, kInkSoft, 1, 0, 0);
    Text(g, histHeader, RectF(x, histHeaderY, w, 20.0f), 10.5f, kFaint, 0, 2, 0);

    const auto& hist = engine_->history();
    const float lineH = 21.0f;
    int visible = std::max(1, (int)(historyRect_.Height / lineH));
    int count = (int)hist.size();
    int maxScroll = std::max(0, count - visible);
    int scroll = std::clamp(historyScroll_, 0, maxScroll);
    GraphicsState state = g.Save();
    g.SetClip(historyRect_);
    if (count == 0) {
        Text(g, replayMode() ? L"这是开局前的局面。\n选择步数后可在该局面开始新对局。" : L"还没有落子。\n点击棋盘上的棋子开始对局。",
             RectF(x, historyRect_.Y + 4.0f, w, 54.0f), 12.0f, kFaint, 0, 0, 0, L"Microsoft YaHei UI", true);
    } else {
        int end = count - scroll;
        int start = std::max(0, end - visible);
        float y = historyRect_.Y + 2.0f;
        for (int i = start; i < end; ++i) {
            const auto& h = hist[(size_t)i];
            Color c = h.human ? accent : C(86, 98, 90);
            SolidBrush b(c);
            g.FillEllipse(&b, x + 1.0f, y + 7.5f, 5.0f, 5.0f);
            std::wstring line = std::to_wstring(i / 2 + 1) + (h.human ? L". " : L"… ") + (h.human ? L"你  " : L"电脑  ") + h.notation;
            Text(g, line, RectF(x + 14.0f, y, w - 14.0f, 20.0f), 12.0f, h.human ? kInkSoft : kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
            y += lineH;
        }
    }
    g.Restore(state);

    Text(g, replayMode() ? L"选择步数后，可在此局面开始新对局" : L"每一步都会自动写入本地棋谱",
         RectF(x, s.GetBottom() - 25.0f, w, 16.0f), 10.0f, kFaint, 0, 1, 0);
}

void GameWindow::drawSetupGuide(Graphics& g, const RectF& area) const {
    if (area.Height < 30.0f) return;
    FillRound(g, area, 16.0f, C(247, 243, 234, 185));
    StrokeRound(g, area, 16.0f, C(227, 216, 197), 1.0f);
    float x = area.X + 16.0f, y = area.Y + 12.0f;
    SolidBrush dot(C(196, 143, 65));
    g.FillEllipse(&dot, x, y + 7.0f, 6.0f, 6.0f);
    Text(g, L"布阵说明", RectF(x + 12.0f, y, area.Width - 40.0f, 22.0f), 12.5f, kInkSoft, 1, 0, 0);
    y += 30.0f;
    static const wchar_t* lines[] = {
        L"点选两枚己方棋子，交换位置。",
        L"军旗必须放在大本营。",
        L"地雷只能放在最后两排。",
        L"炸弹不能放在第一排。",
        L"行营保持为空。",
        L"完成后点击「开始对局」。",
    };
    for (const wchar_t* line : lines) {
        if (y + 22.0f > area.GetBottom() - 6.0f) break;
        Text(g, line, RectF(x, y, area.Width - 28.0f, 22.0f), 11.5f, kMuted, 0, 0, 0, L"Microsoft YaHei UI", false, true);
        y += 24.0f;
    }
}

void GameWindow::drawResultOverlay(Graphics& g) const {
    if (!engine_) return;
    float w = std::min(510.0f, boardRect_.Width - 30.0f);
    if (w < 180.0f) w = boardRect_.Width - 12.0f;
    float h = 112.0f;
    RectF r(boardRect_.X + (boardRect_.Width - w) / 2.0f, boardRect_.GetBottom() - h - 24.0f, w, h);
    ShadowRound(g, r, 22.0f, 7.0f, 65);
    FillRoundGradient(g, r, 22.0f, C(22, 45, 36, 244), C(13, 29, 24, 248), 90.0f);
    StrokeRound(g, r, 22.0f, C(216, 170, 86, 150), 1.2f);
    TextGradient(g, resultHeadline(engine_->result()), RectF(r.X, r.Y + 11.0f, r.Width, 42.0f), 28.0f, C(250, 228, 178), C(207, 158, 78), 1, 1, 0, L"Microsoft YaHei UI");
    Text(g, engine_->reason(), RectF(r.X + 22.0f, r.Y + 53.0f, r.Width - 44.0f, 36.0f), 12.5f, C(245, 237, 221, 220), 0, 1, 0, L"Microsoft YaHei UI", true, true);
    Text(g, L"点击上方「新对局」再来一局", RectF(r.X, r.GetBottom() - 22.0f, r.Width, 16.0f), 10.5f, C(245, 237, 221, 125), 0, 1, 0);
}

void GameWindow::drawBoard(Graphics& g) const {
    switch (type_) {
    case GameType::Go: drawGoBoard(g); break;
    case GameType::Gomoku: drawGomokuBoard(g); break;
    case GameType::Xiangqi: drawXiangqiBoard(g); break;
    case GameType::Chess: drawChessBoard(g); break;
    case GameType::Junqi: drawJunqiBoard(g); break;
    }
}

void GameWindow::drawGoBoard(Graphics& g) const {
    const auto* go = static_cast<const GoEngine*>(engine_.get());
    const int n = go->cols();
    RectF b = boardRect_;
    ShadowRound(g, b, 22.0f, 7.0f, 34);
    FillRoundGradient(g, b, 22.0f, C(236, 203, 143), C(205, 158, 91), 68.0f);
    for (int i = 0; i < 13; ++i) {
        Pen grain(C(112, 74, 34, 12), 1.0f + (i % 3) * 0.4f);
        float yy = b.Y + 20.0f + i * (b.Height - 40.0f) / 12.0f;
        g.DrawLine(&grain, b.X + 14.0f, yy, b.GetRight() - 14.0f, yy + 5.0f);
    }
    StrokeRound(g, b, 22.0f, C(127, 88, 43, 210), 1.4f);

    float step = cellW_;
    Pen gridPen(C(83, 58, 31, 185), 0.85f);
    for (int i = 0; i < n; ++i) {
        float x = gridX_ + i * step, y = gridY_ + i * step;
        g.DrawLine(&gridPen, gridX_, y, gridX_ + gridW_, y);
        g.DrawLine(&gridPen, x, gridY_, x, gridY_ + gridH_);
    }
    Pen borderPen(C(75, 51, 26, 235), 1.8f);
    g.DrawRectangle(&borderPen, gridX_, gridY_, gridW_, gridH_);
    SolidBrush star(C(75, 51, 26, 225));
    std::vector<int> starCoords;
    if (n == 19) starCoords = {3, 9, 15};
    else if (n == 15) starCoords = {3, 7, 11};
    else if (n == 9) starCoords = {2, 4, 6};
    else if (n >= 13) starCoords = {3, n / 2, n - 4};
    for (int sr : starCoords) {
        for (int sc : starCoords) {
            float sx = gridX_ + sc * step, sy = gridY_ + sr * step;
            float rr = std::max(1.5f, step * 0.062f);
            g.FillEllipse(&star, sx - rr, sy - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    // coordinate labels (Go convention skips the letter I)
    std::wstring letters;
    for (int i = 0; i < n; ++i) letters.push_back((wchar_t)(L'A' + i + (i >= 8 ? 1 : 0)));
    Color coordColor = C(86, 58, 30, 200);
    float labelPx = std::clamp(step * 0.30f, 7.0f, 11.0f);
    for (int c = 0; c < n; ++c) {
        float px = gridX_ + c * step;
        std::wstring label(1, letters[(size_t)c]);
        Text(g, label, RectF(px - step * 0.5f, gridY_ + gridH_ + step * 0.56f, step, 20.0f), labelPx, coordColor, 0, 1, 0);
    }
    for (int r = 0; r < n; ++r) {
        float py = gridY_ + r * step;
        Text(g, std::to_wstring(n - r), RectF(gridX_ - step * 1.30f, py - 10.0f, step * 0.72f, 20.0f), labelPx, coordColor, 0, 2, 1);
    }

    auto center = [&](int idx, float& x, float& y) { x = gridX_ + (idx % n) * step; y = gridY_ + (idx / n) * step; };
    float radius = step * 0.47f;
    int lt = go->lastMoveTo();
    if (lt >= 0) {
        float x, y; center(lt, x, y);
        SolidBrush halo(C(245, 204, 105, 65));
        g.FillEllipse(&halo, x - radius - 2.5f, y - radius - 2.5f, (radius + 2.5f) * 2.0f, (radius + 2.5f) * 2.0f);
    }

    for (int i = 0; i < GoEngine::CELLS; ++i) {
        int v = go->pieceAt(i);
        if (!v) continue;
        float x, y; center(i, x, y);
        DrawGoStone(g, x, y, radius, v == GoEngine::BLACK);
    }

    // ghost stone under the cursor (Go places directly on any legal empty intersection)
    if (!replayMode() && !go->isOver() && go->humanTurn() && hoverCell_ >= 0 && go->pieceAt(hoverCell_) == 0) {
        std::vector<int> places = go->placements();
        float x, y; center(hoverCell_, x, y);
        if (std::find(places.begin(), places.end(), hoverCell_) != places.end()) {
            SolidBrush ghost(C(12, 14, 13, 82));
            g.FillEllipse(&ghost, x - radius, y - radius, radius * 2.0f, radius * 2.0f);
            Pen gp(C(240, 228, 202, 130), std::max(0.8f, step * 0.035f));
            g.DrawEllipse(&gp, x - radius, y - radius, radius * 2.0f, radius * 2.0f);
        } else {
            float rr = step * 0.20f;
            Pen bad(C(170, 55, 42, 135), 1.8f);
            g.DrawLine(&bad, x - rr, y - rr, x + rr, y + rr);
            g.DrawLine(&bad, x - rr, y + rr, x + rr, y - rr);
        }
    }

    if (lt >= 0) {
        float x, y; center(lt, x, y);
        int v = go->pieceAt(lt);
        bool black = v == GoEngine::BLACK;
        float rr = std::max(2.2f, radius * 0.24f);
        SolidBrush marker(black ? C(244, 201, 111) : C(190, 65, 48));
        g.FillEllipse(&marker, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
        Pen mpen(black ? C(255, 239, 198, 160) : C(255, 244, 233, 190), 0.8f);
        g.DrawEllipse(&mpen, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
    }
}

void GameWindow::drawGomokuBoard(Graphics& g) const {
    const auto* gm = static_cast<const GomokuEngine*>(engine_.get());
    const int n = gm->cols();
    RectF b = boardRect_;
    ShadowRound(g, b, 22.0f, 7.0f, 34);
    FillRoundGradient(g, b, 22.0f, C(238, 211, 163), C(205, 168, 111), 68.0f);
    for (int i = 0; i < 12; ++i) {
        Pen grain(C(104, 70, 34, 11), 1.0f + (i % 3) * 0.4f);
        float yy = b.Y + 18.0f + i * (b.Height - 36.0f) / 11.0f;
        g.DrawLine(&grain, b.X + 14.0f, yy, b.GetRight() - 14.0f, yy + 4.0f);
    }
    StrokeRound(g, b, 22.0f, C(50, 92, 85, 200), 1.5f);

    float step = cellW_;
    Pen gridPen(C(76, 63, 44, 180), std::max(0.7f, step * 0.032f));
    for (int i = 0; i < n; ++i) {
        float x = gridX_ + i * step, y = gridY_ + i * step;
        g.DrawLine(&gridPen, gridX_, y, gridX_ + gridW_, y);
        g.DrawLine(&gridPen, x, gridY_, x, gridY_ + gridH_);
    }
    Pen borderPen(C(48, 79, 73, 232), 1.9f);
    g.DrawRectangle(&borderPen, gridX_, gridY_, gridW_, gridH_);
    SolidBrush star(C(46, 86, 80, 210));
    static const int stars[3] = {3, 7, 11};
    for (int sr : stars) {
        for (int sc : stars) {
            float sx = gridX_ + sc * step, sy = gridY_ + sr * step;
            float rr = std::max(1.8f, step * 0.062f);
            g.FillEllipse(&star, sx - rr, sy - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    std::wstring letters;
    for (int i = 0; i < n; ++i) letters.push_back((wchar_t)(L'A' + i));
    Color coordColor = C(73, 68, 51, 200);
    float labelPx = std::clamp(step * 0.27f, 7.5f, 11.5f);
    for (int c = 0; c < n; ++c) {
        float px = gridX_ + c * step;
        std::wstring label(1, letters[(size_t)c]);
        Text(g, label, RectF(px - step * 0.5f, gridY_ + gridH_ + step * 0.56f, step, 20.0f), labelPx, coordColor, 0, 1, 0);
    }
    for (int r = 0; r < n; ++r) {
        float py = gridY_ + r * step;
        Text(g, std::to_wstring(n - r), RectF(gridX_ - step * 1.30f, py - 10.0f, step * 0.72f, 20.0f), labelPx, coordColor, 0, 2, 1);
    }

    auto center = [&](int idx, float& x, float& y) { x = gridX_ + (idx % n) * step; y = gridY_ + (idx / n) * step; };
    float radius = step * 0.46f;
    int lt = gm->lastMoveTo();
    if (lt >= 0) {
        float x, y; center(lt, x, y);
        SolidBrush halo(C(46, 133, 125, 66));
        g.FillEllipse(&halo, x - radius - 2.5f, y - radius - 2.5f, (radius + 2.5f) * 2.0f, (radius + 2.5f) * 2.0f);
    }

    for (int i = 0; i < GomokuEngine::CELLS; ++i) {
        int v = gm->pieceAt(i);
        if (!v) continue;
        float x, y; center(i, x, y);
        DrawGoStone(g, x, y, radius, v == GomokuEngine::BLACK);
    }

    // highlight the winning five (or longer) line
    for (int idx : gm->winningLine()) {
        float x, y; center(idx, x, y);
        Pen ring(C(248, 207, 112, 250), std::max(2.0f, step * 0.075f));
        g.DrawEllipse(&ring, x - radius - 3.0f, y - radius - 3.0f, (radius + 3.0f) * 2.0f, (radius + 3.0f) * 2.0f);
        Pen inner(C(255, 238, 196, 170), 0.9f);
        g.DrawEllipse(&inner, x - radius - 1.0f, y - radius - 1.0f, (radius + 1.0f) * 2.0f, (radius + 1.0f) * 2.0f);
    }

    // ghost stone under the cursor
    if (!replayMode() && !gm->isOver() && gm->humanTurn() && hoverCell_ >= 0 && gm->pieceAt(hoverCell_) == 0) {
        float x, y; center(hoverCell_, x, y);
        SolidBrush ghost(C(12, 14, 13, 82));
        g.FillEllipse(&ghost, x - radius, y - radius, radius * 2.0f, radius * 2.0f);
        Pen gp(C(240, 228, 202, 130), std::max(0.8f, step * 0.03f));
        g.DrawEllipse(&gp, x - radius, y - radius, radius * 2.0f, radius * 2.0f);
    }

    if (lt >= 0) {
        float x, y; center(lt, x, y);
        int v = gm->pieceAt(lt);
        bool black = v == GomokuEngine::BLACK;
        float rr = std::max(2.4f, radius * 0.24f);
        SolidBrush marker(black ? C(244, 201, 111) : C(190, 65, 48));
        g.FillEllipse(&marker, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
        Pen mpen(black ? C(255, 239, 198, 160) : C(255, 244, 233, 190), 0.8f);
        g.DrawEllipse(&mpen, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
    }
}

void GameWindow::drawXiangqiBoard(Graphics& g) const {
    const auto* xq = static_cast<const XiangqiEngine*>(engine_.get());
    RectF b = boardRect_;
    ShadowRound(g, b, 22.0f, 7.0f, 34);
    FillRoundGradient(g, b, 22.0f, C(240, 217, 176), C(218, 183, 128), 68.0f);
    for (int i = 0; i < 10; ++i) {
        Pen grain(C(106, 67, 28, 11), 1.0f + (i % 3) * 0.4f);
        float yy = b.Y + 12.0f + i * (b.Height - 24.0f) / 9.0f;
        g.DrawLine(&grain, b.X + 12.0f, yy, b.GetRight() - 12.0f, yy + 4.0f);
    }
    StrokeRound(g, b, 22.0f, C(119, 80, 39, 215), 1.6f);
    float c = cellW_;
    float left = gridX_, top = gridY_, right = gridX_ + gridW_, bottom = gridY_ + gridH_;
    Pen line(C(83, 54, 27, 205), 1.15f);
    for (int r = 0; r < 10; ++r) g.DrawLine(&line, left, top + r * c, right, top + r * c);
    for (int col = 0; col < 9; ++col) {
        float x = left + col * c;
        if (col == 0 || col == 8) g.DrawLine(&line, x, top, x, bottom);
        else {
            g.DrawLine(&line, x, top, x, top + 4.0f * c);
            g.DrawLine(&line, x, top + 5.0f * c, x, bottom);
        }
    }
    Pen border(C(79, 50, 23, 240), 2.0f);
    g.DrawRectangle(&border, left, top, right - left, bottom - top);
    // palace diagonals
    g.DrawLine(&line, left + 3.0f * c, top, left + 5.0f * c, top + 2.0f * c);
    g.DrawLine(&line, left + 5.0f * c, top, left + 3.0f * c, top + 2.0f * c);
    g.DrawLine(&line, left + 3.0f * c, top + 7.0f * c, left + 5.0f * c, top + 9.0f * c);
    g.DrawLine(&line, left + 5.0f * c, top + 7.0f * c, left + 3.0f * c, top + 9.0f * c);

    // cannon / pawn position marks
    static const int marks[14][2] = {
        {1, 2}, {7, 2}, {1, 7}, {7, 7},
        {0, 3}, {2, 3}, {4, 3}, {6, 3}, {8, 3},
        {0, 6}, {2, 6}, {4, 6}, {6, 6}, {8, 6}
    };
    for (const auto& m : marks) {
        float px = left + m[0] * c, py = top + m[1] * c;
        DrawCoordMarks(g, px, py, c, m[0], 9, C(83, 54, 27, 190));
    }
    // river text
    float riverTop = top + 4.0f * c;
    Color river = C(107, 70, 36, 180);
    Text(g, L"楚 河", RectF(left + 0.5f * c, riverTop, 3.0f * c, c), c * 0.36f, river, 0, 1, 1, L"KaiTi");
    Text(g, L"汉 界", RectF(left + 5.5f * c, riverTop, 3.0f * c, c), c * 0.36f, river, 0, 1, 1, L"KaiTi");

    // last-move glow
    int lf = xq->lastMoveFrom(), lt = xq->lastMoveTo();
    if (lt >= 0) {
        float x, y;
        x = left + (lt % 9) * c; y = top + (lt / 9) * c;
        SolidBrush halo(C(245, 202, 96, 62));
        g.FillEllipse(&halo, x - c * 0.47f, y - c * 0.47f, c * 0.94f, c * 0.94f);
    }
    // selection halo
    if (selected_ >= 0) {
        float x = left + (selected_ % 9) * c, y = top + (selected_ / 9) * c;
        SolidBrush halo(C(245, 202, 96, 70));
        g.FillEllipse(&halo, x - c * 0.48f, y - c * 0.48f, c * 0.96f, c * 0.96f);
    }

    // pieces
    float rad = c * 0.43f;
    for (int i = 0; i < XiangqiEngine::CELLS; ++i) {
        int p = xq->pieceAt(i);
        if (!p) continue;
        float x = left + (i % 9) * c, y = top + (i / 9) * c;
        SolidBrush sh(C(38, 22, 8, 48));
        g.FillEllipse(&sh, x - rad + 2.0f, y - rad + 3.2f, rad * 2.0f, rad * 2.0f);
        GraphicsPath path;
        path.AddEllipse(x - rad, y - rad, rad * 2.0f, rad * 2.0f);
        PathGradientBrush pg(&path);
        pg.SetCenterPoint(PointF(x - rad * 0.32f, y - rad * 0.38f));
        pg.SetCenterColor(C(255, 248, 228));
        Color edgeRing[1] = {C(214, 184, 132)};
        INT cnt = 1;
        pg.SetSurroundColors(edgeRing, &cnt);
        g.FillPath(&pg, &path);
        Color inkColor = p <= 7 ? C(174, 45, 34) : C(37, 44, 41);
        Pen outer(WithAlpha(inkColor, 215), std::max(1.6f, c * 0.033f));
        g.DrawEllipse(&outer, x - rad + 1.0f, y - rad + 1.0f, rad * 2.0f - 2.0f, rad * 2.0f - 2.0f);
        Pen inner(WithAlpha(inkColor, 140), 1.0f);
        g.DrawEllipse(&inner, x - rad + rad * 0.18f, y - rad + rad * 0.18f, rad * 1.64f, rad * 1.64f);
        Text(g, XiangqiChar(p), RectF(x - rad, y - rad - 1.0f, rad * 2.0f, rad * 2.0f), rad * 1.08f, inkColor, 1, 1, 1, L"KaiTi");
    }

    // legal target markers
    for (int t : targets_) {
        float x = left + (t % 9) * c, y = top + (t / 9) * c;
        bool occupied = xq->pieceAt(t) != 0;
        bool hov = (hoverCell_ == t);
        if (occupied) {
            Pen ring(C(198, 137, 40, 235), hov ? 3.2f : 2.4f);
            g.DrawEllipse(&ring, x - c * 0.48f, y - c * 0.48f, c * 0.96f, c * 0.96f);
        } else {
            float rr = c * (hov ? 0.155f : 0.115f);
            SolidBrush dot(C(150, 99, 30, hov ? 185 : 130));
            g.FillEllipse(&dot, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    // selected ring
    if (selected_ >= 0) {
        float x = left + (selected_ % 9) * c, y = top + (selected_ / 9) * c;
        Pen sel(C(250, 214, 134), 3.0f);
        g.DrawEllipse(&sel, x - c * 0.49f, y - c * 0.49f, c * 0.98f, c * 0.98f);
        Pen sel2(C(104, 67, 24, 180), 1.0f);
        g.DrawEllipse(&sel2, x - c * 0.52f, y - c * 0.52f, c * 1.04f, c * 1.04f);
    }
    int chk = xq->checkedKingCell();
    if (chk >= 0) {
        float x = left + (chk % 9) * c, y = top + (chk / 9) * c;
        Pen warn(C(206, 52, 38, 240), 3.0f);
        g.DrawEllipse(&warn, x - c * 0.51f, y - c * 0.51f, c * 1.02f, c * 1.02f);
    }
}

void GameWindow::drawChessBoard(Graphics& g) const {
    const auto* ch = static_cast<const ChessEngine*>(engine_.get());
    RectF b = boardRect_;
    ShadowRound(g, b, 18.0f, 7.0f, 38);
    FillRoundGradient(g, b, 18.0f, C(82, 61, 45), C(48, 35, 26), 90.0f);
    StrokeRound(g, b, 18.0f, C(31, 22, 15, 230), 1.6f);
    float c = cellW_;
    // squares
    for (int r = 0; r < 8; ++r) {
        for (int col = 0; col < 8; ++col) {
            SolidBrush sq(CheckerColor(r, col));
            g.FillRectangle(&sq, gridX_ + col * c, gridY_ + r * c, c, c);
        }
    }
    // last-move highlight
    int lf = ch->lastMoveFrom(), lt = ch->lastMoveTo();
    if (lt >= 0) {
        for (int idx : {lf, lt}) {
            if (idx < 0) continue;
            int r = idx / 8, col = idx % 8;
            SolidBrush hl(C(247, 205, 94, 88));
            g.FillRectangle(&hl, gridX_ + col * c, gridY_ + r * c, c, c);
        }
    }
    if (selected_ >= 0) {
        int r = selected_ / 8, col = selected_ % 8;
        SolidBrush hl(C(247, 205, 94, 105));
        g.FillRectangle(&hl, gridX_ + col * c, gridY_ + r * c, c, c);
        Pen sel(C(247, 205, 94, 230), 2.2f);
        g.DrawRectangle(&sel, gridX_ + col * c + 1.0f, gridY_ + r * c + 1.0f, c - 2.0f, c - 2.0f);
    }

    // pieces
    for (int i = 0; i < 64; ++i) {
        int p = ch->pieceAt(i);
        if (!p) continue;
        int r = i / 8, col = i % 8;
        float cx = gridX_ + (col + 0.5f) * c, cy = gridY_ + (r + 0.5f) * c;
        DrawChessGlyph(g, ChessGlyph(p), cx, cy, c * 0.70f, p > 0);
    }

    // coordinate labels
    for (int r = 0; r < 8; ++r) {
        Color col = ((r + 0) & 1) ? C(246, 228, 200, 185) : C(95, 68, 45, 195);
        Text(g, std::wstring(1, (wchar_t)(L'8' - r)), RectF(gridX_ + 3.0f, gridY_ + r * c + 2.0f, 16.0f, 16.0f), c * 0.15f, col, 1, 0, 0);
    }
    for (int col = 0; col < 8; ++col) {
        Color cc = ((7 + col) & 1) ? C(246, 228, 200, 185) : C(95, 68, 45, 195);
        Text(g, std::wstring(1, (wchar_t)(L'a' + col)), RectF(gridX_ + col * c + c - 15.0f, gridY_ + 7.0f * c + c - 17.0f, 14.0f, 15.0f), c * 0.15f, cc, 1, 2, 0);
    }

    // targets
    for (int t : targets_) {
        int r = t / 8, col = t % 8;
        float cx = gridX_ + (col + 0.5f) * c, cy = gridY_ + (r + 0.5f) * c;
        bool occupied = ch->pieceAt(t) != 0;
        bool hov = (hoverCell_ == t);
        if (occupied) {
            Pen ring(C(63, 93, 70, 225), hov ? 3.4f : 2.6f);
            g.DrawEllipse(&ring, cx - c * 0.43f, cy - c * 0.43f, c * 0.86f, c * 0.86f);
        } else {
            float rr = c * (hov ? 0.135f : 0.10f);
            SolidBrush dot(C(54, 83, 61, hov ? 170 : 112));
            g.FillEllipse(&dot, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    int chk = ch->checkedKingCell();
    if (chk >= 0) {
        int r = chk / 8, col = chk % 8;
        float cx = gridX_ + (col + 0.5f) * c, cy = gridY_ + (r + 0.5f) * c;
        SolidBrush glow(C(205, 56, 40, 48));
        g.FillRectangle(&glow, gridX_ + col * c, gridY_ + r * c, c, c);
        Pen warn(C(204, 53, 38, 235), 3.0f);
        g.DrawEllipse(&warn, cx - c * 0.45f, cy - c * 0.45f, c * 0.90f, c * 0.90f);
    }
}

void GameWindow::drawJunqiBoard(Graphics& g) const {
    const auto* jq = static_cast<const JunqiEngine*>(engine_.get());
    RectF b = boardRect_;
    ShadowRound(g, b, 20.0f, 7.0f, 34);
    FillRoundGradient(g, b, 20.0f, C(244, 237, 221), C(229, 219, 199), 72.0f);
    StrokeRound(g, b, 20.0f, C(128, 111, 83, 220), 1.5f);
    float cw = cellW_, ch = cellH_;
    auto center = [&](int idx, float& x, float& y) {
        x = gridX_ + (idx % 5 + 0.5f) * cw;
        y = gridY_ + (idx / 5 + 0.5f) * ch;
    };
    // Half-face tint
    SolidBrush topTint(C(192, 209, 228, 30));
    g.FillRectangle(&topTint, gridX_, gridY_, gridW_, 6.0f * ch);
    SolidBrush bottomTint(C(237, 206, 164, 26));
    g.FillRectangle(&bottomTint, gridX_, gridY_ + 6.0f * ch, gridW_, 6.0f * ch);

    // Roads (non-rail), including diagonals around camps.
    Pen road(C(106, 96, 79, 165), 1.35f);
    for (int a = 0; a < JunqiEngine::CELLS; ++a) {
        for (int bb = a + 1; bb < JunqiEngine::CELLS; ++bb) {
            if (!JunqiEngine::roadEdge(a, bb)) continue;
            float ax, ay, bx, by; center(a, ax, ay); center(bb, bx, by);
            g.DrawLine(&road, ax, ay, bx, by);
        }
    }
    // Railways: thick dark line with a dashed light centre.
    Pen railDark(C(45, 63, 58, 220), 4.6f);
    Pen railDash(C(243, 234, 216, 205), 1.3f);
    REAL dash[2] = {2.4f, 2.2f};
    railDash.SetDashPattern(dash, 2);
    for (int a = 0; a < JunqiEngine::CELLS; ++a) {
        for (int bb = a + 1; bb < JunqiEngine::CELLS; ++bb) {
            if (!JunqiEngine::railEdge(a, bb)) continue;
            float ax, ay, bx, by; center(a, ax, ay); center(bb, bx, by);
            g.DrawLine(&railDark, ax, ay, bx, by);
            g.DrawLine(&railDash, ax, ay, bx, by);
        }
    }

    // Camp rings and HQ frames
    for (int i = 0; i < JunqiEngine::CELLS; ++i) {
        float x, y; center(i, x, y);
        if (JunqiEngine::isCampNode(i)) {
            float rr = std::min(cw, ch) * 0.38f;
            SolidBrush fill(C(238, 226, 202, 185));
            g.FillEllipse(&fill, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
            Pen ring(C(143, 117, 77, 190), 1.2f);
            REAL dp[2] = {2.0f, 1.6f};
            ring.SetDashPattern(dp, 2);
            g.DrawEllipse(&ring, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
            if (jq->cellAt(i).owner == -1) {
                Text(g, L"行营", RectF(x - rr, y - rr, rr * 2.0f, rr * 2.0f), std::max(9.0f, ch * 0.20f), C(133, 111, 77, 200), 0, 1, 1);
            }
        } else if (JunqiEngine::isHQNode(i)) {
            RectF hr(x - cw * 0.44f, y - ch * 0.38f, cw * 0.88f, ch * 0.76f);
            FillRound(g, hr, 8.0f, C(223, 206, 177, 180));
            StrokeRound(g, hr, 8.0f, C(132, 106, 70, 190), 1.3f);
            if (jq->cellAt(i).owner == -1) {
                Text(g, L"大本营", RectF(x - cw * 0.45f, y - ch * 0.35f, cw * 0.90f, ch * 0.70f), std::max(8.5f, ch * 0.19f), C(114, 92, 61, 210), 0, 1, 1);
            }
        } else if (jq->cellAt(i).owner == -1) {
            SolidBrush nd(C(112, 101, 82, 110));
            float rr = std::max(2.2f, std::min(cw, ch) * 0.055f);
            g.FillEllipse(&nd, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    // last move frame
    int lf = jq->lastMoveFrom(), lt = jq->lastMoveTo();
    auto cellFrame = [&](int idx, const Color& fill, const Color& edge, float width) {
        if (idx < 0) return;
        float x = gridX_ + (idx % 5) * cw, y = gridY_ + (idx / 5) * ch;
        RectF r(x + cw * 0.06f, y + ch * 0.09f, cw * 0.88f, ch * 0.82f);
        if (fill.GetA() > 0) FillRound(g, r, 11.0f, fill);
        if (width > 0) StrokeRound(g, r, 11.0f, edge, width);
    };
    if (lt >= 0) {
        cellFrame(lf, C(245, 202, 96, 46), C(0, 0, 0, 0), 0);
        cellFrame(lt, C(245, 202, 96, 46), C(0, 0, 0, 0), 0);
    }

    // Pieces
    for (int i = 0; i < JunqiEngine::CELLS; ++i) {
        auto c = jq->cellAt(i);
        if (c.owner < 0) continue;
        float x, y; center(i, x, y);
        RectF tr(x - cw * 0.39f, y - ch * 0.35f, cw * 0.78f, ch * 0.70f);
        bool human = c.owner == 0;
        bool hidden = !human && !c.revealed;
        ShadowRound(g, tr, 9.0f, 2.4f, 48);
        if (human) {
            FillRoundGradient(g, tr, 9.0f, C(196, 67, 50), C(145, 42, 31), 90.0f);
            StrokeRound(g, tr, 9.0f, C(244, 201, 164, 140), 1.1f);
        } else if (hidden) {
            FillRoundGradient(g, tr, 9.0f, C(54, 82, 122), C(30, 48, 76), 90.0f);
            StrokeRound(g, tr, 9.0f, C(156, 177, 207, 90), 1.0f);
            // small chevrons on the back
            Pen mark(C(202, 213, 228, 26), 1.0f);
            g.DrawLine(&mark, tr.X + 6.0f, tr.Y + 7.0f, tr.GetRight() - 6.0f, tr.Y + 7.0f);
            g.DrawLine(&mark, tr.X + 6.0f, tr.GetBottom() - 7.0f, tr.GetRight() - 6.0f, tr.GetBottom() - 7.0f);
        } else {
            FillRoundGradient(g, tr, 9.0f, C(75, 112, 165), C(43, 72, 114), 90.0f);
            StrokeRound(g, tr, 9.0f, C(244, 221, 156, 180), 1.3f);
        }
        std::wstring label = hidden ? L"军" : JunqiEngine::typeName(c.type);
        float fontSize = std::min(ch * 0.34f, cw * 0.30f);
        if (hidden) {
            Text(g, label, tr, fontSize * 1.06f, C(223, 208, 172, 210), 1, 1, 1);
        } else {
            Text(g, label, tr, fontSize, C(251, 243, 227), 1, 1, 1);
        }
        if (!human && c.revealed) {
            SolidBrush badge(C(247, 210, 128));
            g.FillEllipse(&badge, tr.GetRight() - 10.0f, tr.Y + 4.0f, 6.5f, 6.5f);
        }
    }

    // target markers
    for (int t : targets_) {
        auto c = jq->cellAt(t);
        float x, y; center(t, x, y);
        bool occupied = c.owner != -1;
        bool hov = (hoverCell_ == t);
        if (occupied) {
            cellFrame(t, C(0, 0, 0, 0), C(196, 126, 44, hov ? 255 : 220), hov ? 3.0f : 2.2f);
            if (!c.revealed && c.owner == 1) {
                // unknown enemy target: show a small crossing reticle
                Pen ret(C(239, 200, 126), 1.6f);
                g.DrawLine(&ret, x - cw * 0.14f, y - ch * 0.14f, x + cw * 0.14f, y + ch * 0.14f);
                g.DrawLine(&ret, x + cw * 0.14f, y - ch * 0.14f, x - cw * 0.14f, y + ch * 0.14f);
            }
        } else {
            float rr = std::min(cw, ch) * (hov ? 0.15f : 0.11f);
            SolidBrush dot(C(150, 99, 30, hov ? 190 : 130));
            g.FillEllipse(&dot, x - rr, y - rr, rr * 2.0f, rr * 2.0f);
        }
    }

    // selected frame
    if (selected_ >= 0) cellFrame(selected_, C(0, 0, 0, 0), C(250, 214, 134, 255), 3.0f);
}

LRESULT GameWindow::handle(UINT msg, WPARAM wParam, LPARAM lParam) {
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
        RECT rc{0, 0, ScaleDpi(985, dpi), ScaleDpi(690, dpi)};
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
        float x = dipX(lParam), y = dipY(lParam);
        int nb = -1;
        if (const Button* b = hitButton(x, y)) nb = b->id;
        int nc = hitCell(x, y);
        bool changed = (nb != hoverBtn_) || (nc != hoverCell_);
        hoverBtn_ = nb;
        hoverCell_ = nc;
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        if (changed) InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hoverBtn_ != -1 || hoverCell_ != -1) {
            hoverBtn_ = -1;
            hoverCell_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT && engine_) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(hwnd_, &p);
            float s = dpi_ / 96.0f;
            float x = p.x / s, y = p.y / s;
            bool hand = hitButton(x, y) != nullptr;
            if (!hand && engine_->inSetup()) {
                int cell = hitCell(x, y);
                if (cell >= 0) {
                    const auto* jq = static_cast<const JunqiEngine*>(engine_.get());
                    if (jq->cellAt(cell).owner == 0 && !JunqiEngine::isCampNode(cell)) hand = true;
                }
            } else if (!hand && !replayMode() && !thinking_ && !engine_->isOver() && engine_->humanTurn()) {
                int cell = hitCell(x, y);
                if (type_ == GameType::Go) {
                    if (cell >= 0) {
                        const auto* go = static_cast<const GoEngine*>(engine_.get());
                        if (go->pieceAt(cell) == 0) {
                            std::vector<int> places = go->placements();
                            if (std::find(places.begin(), places.end(), cell) != places.end()) hand = true;
                        }
                    }
                } else if (type_ == GameType::Gomoku) {
                    if (cell >= 0) {
                        const auto* gm = static_cast<const GomokuEngine*>(engine_.get());
                        if (gm->pieceAt(cell) == 0) hand = true;
                    }
                } else if (cell >= 0 && (engine_->canSelect(cell) || std::find(targets_.begin(), targets_.end(), cell) != targets_.end())) {
                    hand = true;
                }
            }
            if (hand) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN: {
        float x = dipX(lParam), y = dipY(lParam);
        if (const Button* b = hitButton(x, y)) {
            int id = b->id;
            onButton(id);
            return 0;
        }
        onBoardClick(x, y);
        return 0;
    }
    case WM_RBUTTONDOWN:
        clearSelection();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p{};
        GetCursorPos(&p);
        ScreenToClient(hwnd_, &p);
        float s = dpi_ / 96.0f;
        float x = p.x / s, y = p.y / s;
        if (InRect(sideRect_, x, y) && engine_) {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int lines = std::max(1, (int)(historyRect_.Height / 21.0f));
            int maxScroll = std::max(0, (int)engine_->history().size() - lines);
            if (delta > 0) historyScroll_ += 2; else historyScroll_ -= 2;
            historyScroll_ = std::clamp(historyScroll_, 0, maxScroll);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (replayMode()) {
            if (wParam == VK_LEFT) setReplayStep(replayStep_ - 1);
            else if (wParam == VK_RIGHT) setReplayStep(replayStep_ + 1);
            else if (wParam == VK_HOME) setReplayStep(0);
            else if (wParam == VK_END) setReplayStep((int)archiveMoves_.size());
            else if (wParam == VK_ESCAPE) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            clearSelection();
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (ctrl && (wParam == 'Z')) {
            undoMove();
        }
        return 0;
    }
    case WM_TIMER:
        if (wParam == kAiTimerId) onAiTimer();
        return 0;
    case WM_CLOSE:
        KillTimer(hwnd_, kAiTimerId);
        thinking_ = false;
        abandonCurrent();
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd_, kAiTimerId);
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

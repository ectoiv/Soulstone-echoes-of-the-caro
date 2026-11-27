#include "GameApp.h"

#include <windowsx.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace game {

namespace {

// Exact pixel geometry of inventory12.png (230 x 310) and inventory20.png (374 x 454).
// Both share identical top HUD slot coordinates and uniform 18px grid pitch (16px slot + 2px border)
// with a 4px hotbar gap before the final row!
constexpr int INV12_TEX_W = 230;
constexpr int INV12_TEX_H = 310;
constexpr int INV20_TEX_W = 374;
constexpr int INV20_TEX_H = 454;
constexpr int INV_SLOT_SIZE = 16;
constexpr int QUICK_SLOT_X = 8;
constexpr int QUICK_SLOT_Y[4] = {8, 26, 44, 62};

inline int invSlotTexX(int col) {
    return 8 + col * 18;
}

inline int invSlotTexY(int row, int boardSize) {
    return (row < boardSize - 1) ? (84 + row * 18) : (84 + (boardSize - 1) * 18 + 4);
}

// Exact opaque bounding box of book.png (256 x 256)
constexpr int BOOK_SRC_X = 20;
constexpr int BOOK_SRC_Y = 1;
constexpr int BOOK_SRC_W = 146;
constexpr int BOOK_SRC_H = 180;

// Button command IDs
enum BtnId {
    // Main menu
    BTN_MAIN_NEW = 100,
    BTN_MAIN_LOAD,
    BTN_MAIN_GUIDE,
    BTN_MAIN_SETTINGS,
    BTN_MAIN_ABOUT,
    BTN_MAIN_EXIT,

    // New game setup
    BTN_SETUP_PVP = 200,
    BTN_SETUP_PVE,
    BTN_SETUP_SIZE12,
    BTN_SETUP_SIZE20,
    BTN_SETUP_EASY,
    BTN_SETUP_NORMAL,
    BTN_SETUP_HARD,
    BTN_SETUP_CLASSIC,
    BTN_SETUP_RUSH,
    BTN_SETUP_P1_ITEM,
    BTN_SETUP_P2_ITEM,
    BTN_SETUP_P1_RAND,
    BTN_SETUP_P2_RAND,
    BTN_SETUP_SWAP,
    BTN_SETUP_START,
    BTN_SETUP_BACK,

    // Item picker
    BTN_PICK_CAT_BASE = 300, // 300..305
    BTN_PICK_RANDOM = 310,
    BTN_PICK_CLEAR_SEARCH,
    BTN_PICK_PREV,
    BTN_PICK_NEXT,
    BTN_PICK_BACK,

    // Playing HUD
    BTN_PLAY_UNDO = 400,
    BTN_PLAY_SAVE,
    BTN_PLAY_LOAD,
    BTN_PLAY_GUIDE,
    BTN_PLAY_PAUSE,
    BTN_PLAY_SHOW_RESULT,

    // Pause overlay
    BTN_PAUSE_RESUME = 450,
    BTN_PAUSE_SAVE,
    BTN_PAUSE_LOAD,
    BTN_PAUSE_GUIDE,
    BTN_PAUSE_SETTINGS,
    BTN_PAUSE_RESTART,
    BTN_PAUSE_MAINMENU,

    // Save dialog & overwrite confirm
    BTN_SAVE_CONFIRM = 470,
    BTN_SAVE_CANCEL,
    BTN_OVERWRITE_YES,
    BTN_OVERWRITE_NO,

    // End match popup
    BTN_END_AGAIN = 480,
    BTN_END_CHANGE_ITEMS,
    BTN_END_INSPECT,
    BTN_END_MAINMENU,

    // Book (How to Play & About)
    BTN_BOOK_PREV = 500,
    BTN_BOOK_NEXT,
    BTN_BOOK_BACK,

    // Load game
    BTN_LOAD_SORT = 600,
    BTN_LOAD_CLEAR,
    BTN_LOAD_PLAY,
    BTN_LOAD_RENAME,
    BTN_LOAD_DELETE,
    BTN_LOAD_PREV,
    BTN_LOAD_NEXT,
    BTN_LOAD_BACK,
    BTN_LOAD_RENAME_OK,
    BTN_LOAD_RENAME_CANCEL,

    // Settings
    BTN_SET_UISCALE = 700,
    BTN_SET_ADV,
    BTN_SET_SOUND,
    BTN_SET_UNDO,
    BTN_SET_RULE,
    BTN_SET_COORDS,
    BTN_SET_P1_ITEM,
    BTN_SET_P2_ITEM,
    BTN_SET_BACK,

    // Exit confirm
    BTN_EXIT_YES = 800,
    BTN_EXIT_NO
};

std::string formatClock(int totalSeconds) {
    int m = std::max(0, totalSeconds) / 60;
    int s = std::max(0, totalSeconds) % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return buf;
}

std::string toLowerCopy(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string truncateFit(const gfx::BitmapFont& font, const std::string& text, int maxW, int scale) {
    if (font.measureWidth(text, scale) <= maxW) return text;
    std::string s = text;
    while (!s.empty() && font.measureWidth(s + "...", scale) > maxW) {
        s.pop_back();
    }
    return s + "...";
}

} // namespace

GameApp::GameApp() = default;

GameApp::~GameApp() {
    stopAIThread();
}

bool GameApp::initialize(const std::wstring& assetDir) {
    assetDir_ = assetDir;
    saveManager_ = SaveManager(assetDir_);
    saveManager_.loadSettings(settings_);
    sound_.setEnabled(settings_.soundEnabled);

    if (!loadAssets()) {
        return false;
    }

    p1Name_ = settings_.defaultP1Name;
    p2Name_ = settings_.defaultP2Name;
    p1ItemIdx_ = catalog_.findByFilename(settings_.defaultP1Item, 0);
    p2ItemIdx_ = catalog_.findByFilename(settings_.defaultP2Item, catalog_.count() > 1 ? 1 : 0);
    if (p1ItemIdx_ == p2ItemIdx_ && catalog_.count() > 1) {
        p2ItemIdx_ = (p1ItemIdx_ + 1) % catalog_.count();
    }

    // Preload default & HUD items so first frame is instant
    catalog_.getImage(p1ItemIdx_);
    catalog_.getImage(p2ItemIdx_);
    if (iconBook_ >= 0) catalog_.getImage(iconBook_);
    if (iconClock_ >= 0) catalog_.getImage(iconClock_);
    if (iconSave_ >= 0) catalog_.getImage(iconSave_);
    if (iconPause_ >= 0) catalog_.getImage(iconPause_);
    if (iconTrophy_ >= 0) catalog_.getImage(iconTrophy_);

    buildHowToPlayPages();
    buildAboutPages();
    refreshItemPickerFilter();
    refreshSavesList();

    lastFrameTime_ = std::chrono::steady_clock::now();
    return true;
}

bool GameApp::loadAssets() {
    fs::path base(assetDir_);
    fs::path assetsDir = base / L"assets";
    fs::path uiDir = assetsDir / L"ui";
    fs::path fontsDir = assetsDir / L"fonts";
    fs::path itemsDir = assetsDir / L"items";

    if (!font_.load((fontsDir / L"ascii.png").wstring())) {
        return false;
    }
    bgRaw_ = gfx::LoadImageFile((uiDir / L"background.png").wstring());
    btnNormal_ = gfx::LoadImageFile((uiDir / L"button.png").wstring());
    btnHighlight_ = gfx::LoadImageFile((uiDir / L"button_highlighted.png").wstring());
    invBoard12_ = gfx::LoadImageFile((uiDir / L"inventory12.png").wstring());
    invBoard20_ = gfx::LoadImageFile((uiDir / L"inventory20.png").wstring());
    bookImg_ = gfx::LoadImageFile((uiDir / L"book.png").wstring());

    if (!bgRaw_.valid() || !btnNormal_.valid() || !btnHighlight_.valid() ||
        !invBoard12_.valid() || !invBoard20_.valid() || !bookImg_.valid()) {
        return false;
    }

    if (!catalog_.scanDirectory(itemsDir.wstring())) {
        return false;
    }

    iconBook_ = catalog_.findByFilename("writable_book.png", 0);
    iconClock_ = catalog_.findByFilename("clock_00.png", 0);
    iconSave_ = catalog_.findByFilename("ender_eye.png", 0);
    iconPause_ = catalog_.findByFilename("oak_door.png", 0);
    iconTrophy_ = catalog_.findByFilename("nether_star.png", 0);

    return true;
}

void GameApp::updateBackgroundCache() {
    if (winW_ <= 0 || winH_ <= 0 || !bgRaw_.valid()) return;
    if (bgScaled_.width == winW_ && bgScaled_.height == winH_) return;
    bgScaled_ = gfx::ResizeImageCover(bgRaw_, winW_, winH_);
}

void GameApp::buildHowToPlayPages() {
    howToPlayPages_.clear();

    howToPlayPages_.push_back({
        "1. WELCOME & GOAL",
        "diamond_sword.png",
        {
            "Welcome to Caro Craft!",
            "Battle on a 12x12 (Normal) or 20x20 (Large) Minecraft inventory grid using any of 792 iconic items as your marker.",
            "> WINNING CONDITION",
            "Take turns placing your item into empty slots. Align 5 items in a row horizontally, vertically, or diagonally to win!",
            "> DRAW & RULES",
            "If all slots fill with no winner, it is a draw. Switch between Standard 5 and Strict Caro (double-blocked 5 does not win) in Settings."
        }
    });

    howToPlayPages_.push_back({
        "2. CONTROLS",
        "compass_00.png",
        {
            "> MOUSE CONTROLS",
            "Hover any slot to preview your item. Left-click an empty slot to place it. Click top-left armor slots or side buttons for quick tools.",
            "> KEYBOARD SHORTCUTS",
            "WASD / Arrows: Move cursor\nEnter / Space: Place marker\nU: Undo last move\nL: Save current match\nT: Load a saved match\nH: Open Guide Book\nESC: Pause Menu / Back\nF11: Toggle Fullscreen"
        }
    });

    howToPlayPages_.push_back({
        "3. MODES & AI BOT",
        "netherite_sword.png",
        {
            "> PLAYER VS PLAYER",
            "Play locally with custom names and any two different Minecraft items.",
            "> PLAYER VS AI",
            "Face our C++ Minimax + Alpha-Beta AI across 3 tiers:",
            "- Easy: Relaxed casual play.\n- Normal: Solid tactics & blocks.\n- Hard: Deep search & forks.",
            "> MATCH TIMER",
            "Classic has no limit. Rush Mode gives 30 seconds per turn; running out forfeits!"
        }
    });

    howToPlayPages_.push_back({
        "4. 792 ITEMS & HUD",
        "golden_apple.png",
        {
            "> PICK ANY ITEM",
            "In Match Setup or Settings, open the Item Picker to browse all 792 items.",
            "Type directly to live-search (sword, apple, egg, diamond), use category tabs, scroll wheel, or click Random!",
            "> INVENTORY HUD",
            "The black portrait shows the active turn. Armor slots are quick tools for Guide, Undo, Save, and Pause. Adjust UI Scale and toggle Live Analysis anytime in Settings."
        }
    });

    howToPlayPages_.push_back({
        "5. SAVING & TIPS",
        "written_book.png",
        {
            "> SAVE & LOAD",
            "Press L anytime to save the board, items, clocks, and score to a .caro file. Press T or open Load Game to resume, rename, or delete saves.",
            "> WINNING STRATEGY",
            "- Claim the center early for strong diagonal lines.\n- Build open 3s (empty on both ends) to force replies.\n- Form double threats (two 3s at once) for an unstoppable win!"
        }
    });
}

void GameApp::buildAboutPages() {
    aboutPages_.clear();

    aboutPages_.push_back({
        "ABOUT CARO CRAFT",
        "nether_star.png",
        {
            "Caro Craft is a 100% English, Minecraft-themed Caro (Gomoku) desktop game built in C++17.",
            "> HIGHLIGHTS",
            "- Normal (12x12) and Large (20x20) Minecraft inventory boards.\n- 792 selectable Minecraft item markers with live search & categories.\n- Custom Mojangles bitmap font renderer (ascii.png) & UI scaling.\n- Interactive written book manual rendered over background.png."
        }
    });

    aboutPages_.push_back({
        "TECHNICAL DESIGN",
        "redstone.png",
        {
            "> BUILT WITH C++17",
            "- Zero external runtime DLLs (pure Win32 + GDI+ PNG decoding + custom 32-bit pixel-exact DIB renderer).\n- Procedural in-memory WAV sound effects via WinMM.\n- Alpha-Beta Minimax AI with threat heuristics & advantage meter.\n- Full file persistence for saves and user settings.",
            "Thank you for playing Caro Craft!"
        }
    });
}

float GameApp::computeEffectiveScale(int physicalW, int physicalH) const {
    // Keep logical viewport >= 1080x690 so every screen (Setup, Item Picker, Board + HUD, Book) fits cleanly.
    constexpr float MIN_LOGICAL_W = 1080.0f;
    constexpr float MIN_LOGICAL_H = 690.0f;
    float maxFit = std::min(static_cast<float>(physicalW) / MIN_LOGICAL_W,
                            static_cast<float>(physicalH) / MIN_LOGICAL_H);
    if (maxFit < 1.0f) maxFit = 1.0f;

    float requested = 1.0f;
    if (settings_.uiScalePercent == 0) {
        // Auto mode: pick the largest crisp step that keeps logical space comfortable (>= 1220x740).
        constexpr float tiers[] = {2.00f, 1.75f, 1.50f, 1.25f, 1.00f};
        for (float t : tiers) {
            if (physicalW / t >= 1220.0f && physicalH / t >= 740.0f) {
                requested = t;
                break;
            }
        }
    } else {
        requested = static_cast<float>(settings_.uiScalePercent) / 100.0f;
    }

    return std::clamp(requested, 1.0f, maxFit);
}

void GameApp::recomputeLogicalViewport() {
    if (physW_ <= 0 || physH_ <= 0) return;
    effScale_ = computeEffectiveScale(physW_, physH_);
    winW_ = std::max(1, static_cast<int>(std::round(physW_ / effScale_)));
    winH_ = std::max(1, static_cast<int>(std::round(physH_ / effScale_)));
    canvas_.resize(winW_, winH_);
    updateBackgroundCache();
}

void GameApp::adjustWindowForScaleIfNeeded() {
    if (!hwnd_ || isFullscreen_ || IsZoomed(hwnd_)) return;

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi);
    int workW = mi.rcWork.right - mi.rcWork.left;
    int workH = mi.rcWork.bottom - mi.rcWork.top;

    float targetScale = (settings_.uiScalePercent == 0)
        ? computeEffectiveScale(static_cast<int>(workW * 0.82f), static_cast<int>(workH * 0.82f))
        : static_cast<float>(settings_.uiScalePercent) / 100.0f;

    int targetClientW = std::min(workW - 40, std::max(1060, static_cast<int>(std::round(1280.0f * targetScale))));
    int targetClientH = std::min(workH - 60, std::max(700,  static_cast<int>(std::round(780.0f  * targetScale))));

    DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE));
    RECT rc{0, 0, targetClientW, targetClientH};
    AdjustWindowRect(&rc, style, FALSE);
    int wndW = std::min(workW, static_cast<int>(rc.right - rc.left));
    int wndH = std::min(workH, static_cast<int>(rc.bottom - rc.top));
    int posX = mi.rcWork.left + (workW - wndW) / 2;
    int posY = mi.rcWork.top + (workH - wndH) / 2;
    SetWindowPos(hwnd_, nullptr, posX, posY, wndW, wndH, SWP_NOZORDER | SWP_NOACTIVATE);
}

void GameApp::physicalToLogical(int px, int py, int& lx, int& ly) const {
    if (physW_ > 0 && physH_ > 0 && (physW_ != winW_ || physH_ != winH_)) {
        lx = (px * winW_) / physW_;
        ly = (py * winH_) / physH_;
    } else {
        lx = px;
        ly = py;
    }
}

std::string GameApp::formatUiScaleLabel() const {
    int effPct = static_cast<int>(std::round(effScale_ * 100.0f));
    if (settings_.uiScalePercent == 0) {
        return "UI Scale: Auto (" + std::to_string(effPct) + "%)";
    }
    if (effPct + 2 < settings_.uiScalePercent) {
        return "UI Scale: " + std::to_string(settings_.uiScalePercent) + "% (Fit " + std::to_string(effPct) + "%)";
    }
    return "UI Scale: " + std::to_string(settings_.uiScalePercent) + "%";
}

int GameApp::run(HINSTANCE hInstance, int nCmdShow) {
    SetProcessDPIAware();

    const wchar_t* className = L"CaroCraftWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = GameApp::WindowProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = className;
    RegisterClassExW(&wc);

    // Choose a comfortable resolution-aware initial window size (generous on 2K/4K displays!)
    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int screenW = workArea.right - workArea.left;
    int screenH = workArea.bottom - workArea.top;

    float initScale = (settings_.uiScalePercent == 0)
        ? computeEffectiveScale(static_cast<int>(screenW * 0.82f), static_cast<int>(screenH * 0.82f))
        : static_cast<float>(settings_.uiScalePercent) / 100.0f;

    physW_ = std::min(screenW - 40, std::max(1060, static_cast<int>(std::round(1280.0f * initScale))));
    physH_ = std::min(screenH - 60, std::max(700,  static_cast<int>(std::round(780.0f  * initScale))));

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc{0, 0, physW_, physH_};
    AdjustWindowRect(&rc, style, FALSE);
    int wndW = std::min(screenW, static_cast<int>(rc.right - rc.left));
    int wndH = std::min(screenH, static_cast<int>(rc.bottom - rc.top));
    int posX = workArea.left + (screenW - wndW) / 2;
    int posY = workArea.top + (screenH - wndH) / 2;

    hwnd_ = CreateWindowExW(
        0, className, L"Caro Craft - Minecraft Caro",
        style, posX, posY, wndW, wndH,
        nullptr, nullptr, hInstance, this);

    if (!hwnd_) return 1;

    RECT clientRc{};
    GetClientRect(hwnd_, &clientRc);
    physW_ = std::max(1, static_cast<int>(clientRc.right - clientRc.left));
    physH_ = std::max(1, static_cast<int>(clientRc.bottom - clientRc.top));
    recomputeLogicalViewport();

    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);

    // 60 FPS animation timer
    SetTimer(hwnd_, 1, 16, nullptr);
    lastFrameTime_ = std::chrono::steady_clock::now();

    MSG msg{};
    while (running_ && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    KillTimer(hwnd_, 1);
    stopAIThread();
    return 0;
}

LRESULT CALLBACK GameApp::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    GameApp* app = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = reinterpret_cast<GameApp*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    } else {
        app = reinterpret_cast<GameApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (app) {
        return app->handleMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT GameApp::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 1040;
            mmi->ptMinTrackSize.y = 700;
            return 0;
        }
        case WM_SIZE: {
            int nw = LOWORD(lParam);
            int nh = HIWORD(lParam);
            if (nw > 0 && nh > 0) {
                physW_ = nw;
                physH_ = nh;
                recomputeLogicalViewport();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_TIMER: {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - lastFrameTime_).count();
            lastFrameTime_ = now;
            dt = std::clamp(dt, 0.0f, 0.1f);
            update(dt);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            render();
            canvas_.presentScaled(hdc, physW_, physH_);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int lx, ly;
            physicalToLogical(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), lx, ly);
            onMouseMove(lx, ly);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            int lx, ly;
            physicalToLogical(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), lx, ly);
            onMouseDown(lx, ly);
            return 0;
        }
        case WM_MOUSEWHEEL:
            onMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam));
            return 0;
        case WM_KEYDOWN:
            onKeyDown(wParam);
            return 0;
        case WM_CHAR:
            onChar(static_cast<wchar_t>(wParam));
            return 0;
        case WM_CLOSE:
            if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::None &&
                board_.result() == caro::MatchResult::Ongoing && board_.moveCount() > 0) {
                returnFromExit_ = screen_;
                screen_ = Screen::ExitConfirm;
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            running_ = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void GameApp::toggleFullscreen() {
    if (!hwnd_) return;
    if (!isFullscreen_) {
        prevStyle_ = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE));
        prevPlacement_.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(hwnd_, &prevPlacement_);

        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi);
        SetWindowLongW(hwnd_, GWL_STYLE, prevStyle_ & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(hwnd_, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        isFullscreen_ = true;
    } else {
        SetWindowLongW(hwnd_, GWL_STYLE, prevStyle_);
        SetWindowPlacement(hwnd_, &prevPlacement_);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        isFullscreen_ = false;
    }
}

void GameApp::goToScreen(Screen next) {
    prevScreen_ = screen_;
    screen_ = next;
    focusedBtnIdx_ = 0;
    usingKeyboardFocus_ = false;
    setupActiveField_ = 0;
    renamingSave_ = false;
}

void GameApp::openItemPicker(int targetPlayer, Screen returnTo) {
    pickerTargetPlayer_ = targetPlayer;
    pickerReturnScreen_ = returnTo;
    pickerCategory_ = ItemCategory::All;
    pickerSearch_.clear();
    pickerPage_ = 0;
    pickerHoverItem_ = -1;
    refreshItemPickerFilter();
    goToScreen(Screen::ItemPicker);
}

void GameApp::refreshItemPickerFilter() {
    pickerFiltered_ = catalog_.filter(pickerCategory_, pickerSearch_);
    const int perPage = 60;
    int maxPage = std::max(0, (static_cast<int>(pickerFiltered_.size()) - 1) / perPage);
    pickerPage_ = std::clamp(pickerPage_, 0, maxPage);
}

void GameApp::refreshSavesList() {
    saves_ = saveManager_.listSaves(loadNewestFirst_);
    if (selectedSaveIdx_ >= static_cast<int>(saves_.size())) {
        selectedSaveIdx_ = saves_.empty() ? -1 : static_cast<int>(saves_.size()) - 1;
    }
}

void GameApp::showToast(const std::string& msg, float duration) {
    toastMsg_ = msg;
    toastTimer_ = duration;
}

void GameApp::stopAIThread() {
    aiCancel_.store(true);
    if (aiThread_.joinable()) {
        aiThread_.join();
    }
    aiThinking_.store(false);
    aiReady_.store(false);
    aiCancel_.store(false);
}

void GameApp::startNewMatch(bool resetSeriesScore) {
    stopAIThread();
    board_.reset(selectedBoardSize_);
    if (resetSeriesScore) {
        p1Wins_ = 0;
        p2Wins_ = 0;
        draws_ = 0;
    }
    cursorRow_ = (board_.size() - 1) / 2;
    cursorCol_ = (board_.size() - 1) / 2;
    matchElapsed_ = 0.0f;
    turnTimeLeft_ = 30.0f;
    advantageScore_ = 0.0f;
    endMatchDelay_ = 0.0f;
    inspectingEndBoard_ = false;
    matchScoreRecorded_ = false;
    endMatchReason_.clear();
    playOverlay_ = PlayOverlay::None;
    particles_.clear();

    if (p1Name_.empty()) p1Name_ = "Player 1";
    if (p2Name_.empty()) p2Name_ = (mode_ == caro::GameMode::PvE ? "AI Bot" : "Player 2");

    catalog_.getImage(p1ItemIdx_);
    catalog_.getImage(p2ItemIdx_);

    goToScreen(Screen::Playing);
}

void GameApp::triggerAIMoveIfNeeded() {
    if (screen_ != Screen::Playing || playOverlay_ != PlayOverlay::None) return;
    if (mode_ != caro::GameMode::PvE) return;
    if (board_.result() != caro::MatchResult::Ongoing) return;
    if (board_.currentTurn() != 2) return;
    if (aiThinking_.load() || aiReady_.load()) return;

    stopAIThread();
    aiThinking_.store(true);
    aiReady_.store(false);
    aiCancel_.store(false);
    aiVisualDelay_ = 0.22f;

    caro::Board snapshot = board_;
    auto diff = difficulty_;
    bool strictRule = settings_.strictBlockedEnds;

    aiThread_ = std::thread([this, snapshot, diff, strictRule]() {
        auto [r, c] = caro::CaroAI::chooseMove(snapshot, 2, diff, strictRule);
        if (!aiCancel_.load()) {
            aiResultRow_ = r;
            aiResultCol_ = c;
            aiReady_.store(true);
        }
        aiThinking_.store(false);
    });
}

void GameApp::applyPlaceMove(int row, int col) {
    if (board_.result() != caro::MatchResult::Ongoing) return;
    int mover = board_.currentTurn();
    if (!board_.placeMove(row, col, settings_.strictBlockedEnds)) {
        sound_.playInvalid();
        showToast("That slot is already occupied!", 1.4f);
        return;
    }

    cursorRow_ = row;
    cursorCol_ = col;
    turnTimeLeft_ = 30.0f;
    advantageScore_ = caro::CaroAI::evaluateAdvantage(board_, settings_.strictBlockedEnds);

    if (mover == 1) sound_.playPlaceP1();
    else sound_.playPlaceP2();

    auto res = board_.result();
    if (res != caro::MatchResult::Ongoing) {
        if (!matchScoreRecorded_) {
            if (res == caro::MatchResult::P1Win) {
                ++p1Wins_;
                endMatchReason_ = "5 in a Row!";
            } else if (res == caro::MatchResult::P2Win) {
                ++p2Wins_;
                endMatchReason_ = "5 in a Row!";
            } else {
                ++draws_;
                endMatchReason_ = "Board Full - Draw!";
            }
            matchScoreRecorded_ = true;
        }
        if (res == caro::MatchResult::Draw) {
            sound_.playDraw();
            spawnVictoryParticles(true);
        } else {
            sound_.playWin();
            spawnVictoryParticles(false);
        }
        endMatchDelay_ = 0.85f;
        inspectingEndBoard_ = false;
    } else {
        triggerAIMoveIfNeeded();
    }
}

void GameApp::handleUndo() {
    if (!settings_.undoAllowed) {
        sound_.playInvalid();
        showToast("Undo is disabled in Settings.", 1.8f);
        return;
    }
    if (board_.moveCount() == 0) {
        sound_.playInvalid();
        showToast("No moves to undo.", 1.4f);
        return;
    }
    stopAIThread();

    bool wasFinished = (board_.result() != caro::MatchResult::Ongoing);
    if (wasFinished && matchScoreRecorded_) {
        if (board_.result() == caro::MatchResult::P1Win && p1Wins_ > 0) --p1Wins_;
        else if (board_.result() == caro::MatchResult::P2Win && p2Wins_ > 0) --p2Wins_;
        else if (board_.result() == caro::MatchResult::Draw && draws_ > 0) --draws_;
        matchScoreRecorded_ = false;
        playOverlay_ = PlayOverlay::None;
        inspectingEndBoard_ = false;
        particles_.clear();
    }

    if (mode_ == caro::GameMode::PvE) {
        // Undo back to human player 1's turn
        if (board_.currentTurn() == 1 && board_.moveCount() >= 2) {
            board_.undoLastMove();
            board_.undoLastMove();
        } else {
            board_.undoLastMove();
        }
    } else {
        board_.undoLastMove();
    }

    turnTimeLeft_ = 30.0f;
    advantageScore_ = caro::CaroAI::evaluateAdvantage(board_, settings_.strictBlockedEnds);
    sound_.playUndo();
    showToast("Move undone.", 1.2f);
}

void GameApp::spawnVictoryParticles(bool isDraw) {
    particles_.clear();
    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> rx(winW_ * 0.18f, winW_ * 0.82f);
    std::uniform_real_distribution<float> ry(winH_ * 0.18f, winH_ * 0.58f);
    std::uniform_real_distribution<float> rvx(-240.0f, 240.0f);
    std::uniform_real_distribution<float> rvy(-360.0f, -60.0f);
    std::uniform_real_distribution<float> rlife(1.6f, 3.2f);
    std::uniform_int_distribution<int> rsz(5, 11);

    const std::vector<gfx::Color> palette = isDraw
        ? std::vector<gfx::Color>{gfx::Color::fromHex(0xCCCCCC), gfx::Color::fromHex(0x55FFFF), gfx::Color::fromHex(0xAAAAAA)}
        : std::vector<gfx::Color>{gfx::Color::fromHex(0xFFDD33), gfx::Color::fromHex(0x55FF55),
                                  gfx::Color::fromHex(0x55FFFF), gfx::Color::fromHex(0xFF5555),
                                  gfx::Color::fromHex(0xFFAA00), gfx::Color::fromHex(0xFFFFFF)};
    std::uniform_int_distribution<size_t> rcol(0, palette.size() - 1);

    int count = isDraw ? 45 : 110;
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.x = rx(rng);
        p.y = ry(rng);
        p.vx = rvx(rng);
        p.vy = rvy(rng);
        p.maxLife = rlife(rng);
        p.life = p.maxLife;
        p.size = rsz(rng);
        p.color = palette[rcol(rng)];
        particles_.push_back(p);
    }
}

void GameApp::update(float dt) {
    animTime_ += dt;
    if (toastTimer_ > 0.0f) {
        toastTimer_ = std::max(0.0f, toastTimer_ - dt);
    }

    // Update particles
    for (auto it = particles_.begin(); it != particles_.end();) {
        it->life -= dt;
        if (it->life <= 0.0f) {
            it = particles_.erase(it);
        } else {
            it->x += it->vx * dt;
            it->y += it->vy * dt;
            it->vy += 420.0f * dt; // Gravity
            ++it;
        }
    }

    if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::None) {
        if (board_.result() == caro::MatchResult::Ongoing) {
            matchElapsed_ += dt;

            // Rush mode countdown
            if (rushMode_) {
                turnTimeLeft_ -= dt;
                if (turnTimeLeft_ <= 0.0f) {
                    turnTimeLeft_ = 0.0f;
                    stopAIThread();
                    // Active player ran out of time -> opponent wins!
                    board_.forfeitCurrentTurn();
                    if (!matchScoreRecorded_) {
                        if (board_.result() == caro::MatchResult::P2Win) ++p2Wins_;
                        else ++p1Wins_;
                        matchScoreRecorded_ = true;
                    }
                    endMatchReason_ = "Time Out!";
                    sound_.playWin();
                    spawnVictoryParticles(false);
                    playOverlay_ = PlayOverlay::EndMatchPopup;
                    return;
                }
            }

            // Deliver AI move once computed and brief visual delay passed
            if (mode_ == caro::GameMode::PvE && board_.currentTurn() == 2) {
                if (aiVisualDelay_ > 0.0f) {
                    aiVisualDelay_ -= dt;
                }
                if (aiReady_.load() && aiVisualDelay_ <= 0.0f) {
                    int r = aiResultRow_;
                    int c = aiResultCol_;
                    stopAIThread();
                    if (r >= 0 && c >= 0) {
                        applyPlaceMove(r, c);
                    }
                } else if (!aiThinking_.load() && !aiReady_.load()) {
                    triggerAIMoveIfNeeded();
                }
            }
        } else {
            // Match finished: wait briefly so player sees winning 5-in-a-row glow, then show popup
            if (!inspectingEndBoard_ && endMatchDelay_ > 0.0f) {
                endMatchDelay_ -= dt;
                if (endMatchDelay_ <= 0.0f) {
                    playOverlay_ = PlayOverlay::EndMatchPopup;
                }
            }
        }
    }
}

GameApp::BoardGeometry GameApp::computeBoardGeometry() const {
    BoardGeometry g;
    const bool isLarge = (board_.size() == caro::LARGE_BOARD_SIZE);
    g.texW = isLarge ? INV20_TEX_W : INV12_TEX_W;
    g.texH = isLarge ? INV20_TEX_H : INV12_TEX_H;

    int coordLeft = settings_.showCoordinates ? 24 : 6;
    int coordBot = settings_.showCoordinates ? 22 : 6;
    int minSidePanel = 228;
    int sideMargin = 14;
    int availW = std::max(g.texW, winW_ - 2 * (minSidePanel + sideMargin * 2) - coordLeft);
    int availH = std::max(g.texH, winH_ - 24 - coordBot);

    float maxScaleW = static_cast<float>(availW) / g.texW;
    float maxScaleH = static_cast<float>(availH) / g.texH;
    float maxScale = std::min(maxScaleW, maxScaleH);

    if (!isLarge && maxScale >= 2.0f) {
        g.scale = std::floor(maxScale);
    } else {
        // Snap to clean 0.125 increments so 16*scale stays an exact even pixel count (16, 18, 20, 22, 24, 26, 28, 32...)
        g.scale = std::max(1.0f, std::floor(maxScale * 8.0f) / 8.0f);
    }

    g.w = static_cast<int>(std::round(g.texW * g.scale));
    g.h = static_cast<int>(std::round(g.texH * g.scale));
    g.x = (winW_ - g.w) / 2;
    g.y = std::max(10, (winH_ - coordBot - g.h) / 2);
    return g;
}

gfx::Rect GameApp::texRectToScreen(const BoardGeometry& g, int tx, int ty, int tw, int th) const {
    int x0 = g.x + (tx * g.w) / g.texW;
    int y0 = g.y + (ty * g.h) / g.texH;
    int x1 = g.x + ((tx + tw) * g.w) / g.texW;
    int y1 = g.y + ((ty + th) * g.h) / g.texH;
    return {x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)};
}

gfx::Rect GameApp::slotRectOnScreen(const BoardGeometry& g, int row, int col) const {
    return texRectToScreen(g, invSlotTexX(col), invSlotTexY(row, board_.size()), INV_SLOT_SIZE, INV_SLOT_SIZE);
}

bool GameApp::screenToBoardCell(int mx, int my, int& outRow, int& outCol) const {
    BoardGeometry g = computeBoardGeometry();
    int sz = board_.size();
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            if (slotRectOnScreen(g, r, c).contains(mx, my)) {
                outRow = r;
                outCol = c;
                return true;
            }
        }
    }
    return false;
}

gfx::Rect GameApp::quickSlotRect(const BoardGeometry& g, int idx) const {
    return texRectToScreen(g, QUICK_SLOT_X, QUICK_SLOT_Y[idx], INV_SLOT_SIZE, INV_SLOT_SIZE);
}

void GameApp::beginButtons() {
    buttons_.clear();
}

void GameApp::addButton(int id, const gfx::Rect& r, const std::string& label, bool enabled, bool activeToggle) {
    buttons_.push_back({id, r, label, enabled, activeToggle});
}

void GameApp::drawAllButtons() {
    for (int i = 0; i < static_cast<int>(buttons_.size()); ++i) {
        const auto& b = buttons_[i];
        bool hovered = b.enabled && b.rect.contains(mouseX_, mouseY_);
        bool focused = b.enabled && usingKeyboardFocus_ && (focusedBtnIdx_ == i);
        bool hi = hovered || focused || b.activeToggle;

        const gfx::Image& tex = hi ? btnHighlight_ : btnNormal_;
        canvas_.drawButtonTexture(tex, b.rect.x, b.rect.y, b.rect.w, b.rect.h, 2);

        if (!b.enabled) {
            canvas_.fillRect(b.rect.x + 2, b.rect.y + 2, b.rect.w - 4, b.rect.h - 4, gfx::Color{0, 0, 0, 120});
        } else if (b.activeToggle && !hovered) {
            // Subtle emerald glow tint for selected toggle buttons
            canvas_.fillRect(b.rect.x + 4, b.rect.y + 4, b.rect.w - 8, b.rect.h - 8, gfx::Color{50, 200, 90, 58});
        }

        int scale = (b.rect.h >= 38) ? 2 : 2;
        if (font_.measureWidth(b.label, scale) > b.rect.w - 16) {
            scale = 1;
        }
        gfx::Color textCol = !b.enabled
            ? gfx::Color::fromHex(0x888888)
            : (hi ? gfx::Color::fromHex(0xFFFFA0) : gfx::Color::fromHex(0xF0F0F0));

        int ty = b.rect.y + (b.rect.h - font_.lineHeight(scale)) / 2 + 1;
        font_.drawTextCentered(canvas_, b.label, b.rect.x + b.rect.w / 2, ty, scale, textCol, true);
    }
}

void GameApp::renderTooltip(const std::string& title, const std::string& subtitle, int mx, int my) {
    if (title.empty()) return;
    int scale = 2;
    int subScale = 1;
    int tw = font_.measureWidth(title, scale);
    int sw = subtitle.empty() ? 0 : font_.measureWidth(subtitle, subScale);
    int boxW = std::max(tw, sw) + 22;
    int boxH = subtitle.empty() ? (font_.lineHeight(scale) + 16)
                                : (font_.lineHeight(scale) + font_.lineHeight(subScale) + 22);

    int tx = mx + 16;
    int ty = my - boxH - 8;
    if (tx + boxW > winW_ - 8) tx = mx - boxW - 14;
    if (tx < 8) tx = 8;
    if (ty < 8) ty = my + 20;
    if (ty + boxH > winH_ - 8) ty = winH_ - boxH - 8;

    canvas_.drawTooltipBox(tx, ty, boxW, boxH);
    font_.drawText(canvas_, title, tx + 11, ty + 8, scale, gfx::Color::fromHex(0xFFFFFF), true);
    if (!subtitle.empty()) {
        font_.drawText(canvas_, subtitle, tx + 11, ty + 12 + font_.lineHeight(scale),
                       subScale, gfx::Color::fromHex(0xAAAAAA), true);
    }
}

void GameApp::renderToast() {
    if (toastTimer_ <= 0.0f || toastMsg_.empty()) return;
    uint8_t alpha = static_cast<uint8_t>(std::clamp(toastTimer_ * 2.0f, 0.0f, 1.0f) * 240.0f);
    int w = font_.measureWidth(toastMsg_, 2) + 32;
    int h = 36;
    int x = (winW_ - w) / 2;
    int y = 18;
    canvas_.fillRect(x, y, w, h, gfx::Color{18, 12, 26, alpha});
    canvas_.drawRectOutline(x, y, w, h, 2, gfx::Color{255, 215, 80, alpha});
    font_.drawTextCentered(canvas_, toastMsg_, winW_ / 2, y + 10, 2,
                           gfx::Color{255, 245, 170, alpha}, true);
}

void GameApp::renderParticles() {
    for (const auto& p : particles_) {
        float t = std::clamp(p.life / p.maxLife, 0.0f, 1.0f);
        uint8_t a = static_cast<uint8_t>(t * 255.0f);
        canvas_.fillRect(static_cast<int>(p.x), static_cast<int>(p.y), p.size, p.size, p.color.withAlpha(a));
    }
}

void GameApp::render() {
    if (canvas_.width() != winW_ || canvas_.height() != winH_) {
        canvas_.resize(winW_, winH_);
    }
    updateBackgroundCache();

    // Always draw background.png cleanly as the backdrop
    if (bgScaled_.valid()) {
        canvas_.blitOpaque(bgScaled_, 0, 0);
    } else {
        canvas_.clear(gfx::Color::fromHex(0x1E2633));
    }

    beginButtons();

    switch (screen_) {
        case Screen::MainMenu:     renderMainMenu(); break;
        case Screen::NewGameSetup: renderNewGameSetup(); break;
        case Screen::ItemPicker:   renderItemPicker(); break;
        case Screen::Playing:      renderPlaying(); break;
        case Screen::LoadGame:     renderLoadGame(); break;
        case Screen::HowToPlay:    renderBookView(howToPlayPages_, bookPageIdx_, "Back"); break;
        case Screen::About:        renderBookView(aboutPages_, bookPageIdx_, "Back"); break;
        case Screen::Settings:     renderSettings(); break;
        case Screen::ExitConfirm:  renderExitConfirm(); break;
    }

    renderParticles();
    renderToast();
}

void GameApp::renderMainMenu() {
    // Subtle dark gradient backdrop for title & buttons while keeping Minecraft scenery vivid
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 72});

    int cx = winW_ / 2;
    int titleY = std::max(44, winH_ / 9);

    // Blocky Minecraft-style 3D title using Mojangles ascii.png
    const std::string title = "CARO CRAFT";
    int titleScale = (winW_ >= 1200) ? 7 : 6;
    font_.drawTextCentered(canvas_, title, cx + 6, titleY + 6, titleScale, gfx::Color::fromHex(0x1A1A1A), false);
    font_.drawTextCentered(canvas_, title, cx + 3, titleY + 3, titleScale, gfx::Color::fromHex(0x555555), false);
    font_.drawTextCentered(canvas_, title, cx, titleY, titleScale, gfx::Color::fromHex(0xF6F6F6), false);

    // Animated Minecraft yellow splash subtitle
    float pulse = 0.5f + 0.5f * std::sin(animTime_ * 4.2f);
    gfx::Color splashCol{255, static_cast<uint8_t>(215 + 40 * pulse), 60, 255};
    font_.drawTextCentered(canvas_, "12x12 & 20x20 INVENTORY CARO - 792 ITEMS!",
                           cx, titleY + font_.lineHeight(titleScale) + 14, 2, splashCol, true);

    // Menu buttons using button.png and button_highlighted.png
    int btnW = 360;
    int btnH = 44;
    int gap = 12;
    int startY = titleY + font_.lineHeight(titleScale) + 64;

    addButton(BTN_MAIN_NEW,      {cx - btnW / 2, startY + 0 * (btnH + gap), btnW, btnH}, "New Game");
    addButton(BTN_MAIN_LOAD,     {cx - btnW / 2, startY + 1 * (btnH + gap), btnW, btnH}, "Load Game");
    addButton(BTN_MAIN_GUIDE,    {cx - btnW / 2, startY + 2 * (btnH + gap), btnW, btnH}, "How to Play");
    addButton(BTN_MAIN_SETTINGS, {cx - btnW / 2, startY + 3 * (btnH + gap), btnW, btnH}, "Settings");
    addButton(BTN_MAIN_ABOUT,    {cx - btnW / 2, startY + 4 * (btnH + gap), btnW, btnH}, "About");
    addButton(BTN_MAIN_EXIT,     {cx - btnW / 2, startY + 5 * (btnH + gap), btnW, btnH}, "Exit");

    drawAllButtons();

    // Flanking P1 & P2 marker showcase cards (generous width, big scale=2 wrapped item names, clickable!)
    int bob1 = static_cast<int>(std::sin(animTime_ * 2.6f) * 5.0f);
    int bob2 = static_cast<int>(std::sin(animTime_ * 2.6f + 3.14f) * 5.0f);
    int sideSpace = cx - btnW / 2;
    int cardW = std::clamp(sideSpace - 56, 236, 316);
    int cardH = 228;
    int menuBlockH = 6 * btnH + 5 * gap;
    int cardY = startY + (menuBlockH - cardH) / 2;
    int leftCardX = (sideSpace - cardW) / 2;
    int rightCardX = cx + btnW / 2 + (winW_ - (cx + btnW / 2) - cardW) / 2;

    mainP1CardRect_ = {};
    mainP2CardRect_ = {};

    auto drawMenuPlayerCard = [&](int x, int y, const std::string& label, gfx::Color accent,
                                  int itemIdx, int bob, gfx::Rect& outRect) {
        outRect = {x, y, cardW, cardH};
        bool hovered = outRect.contains(mouseX_, mouseY_);
        canvas_.drawMinecraftPanel(x, y, cardW, cardH, true);
        if (hovered) {
            canvas_.drawRectOutline(x + 2, y + 2, cardW - 4, cardH - 4, 2, gfx::Color::fromHex(0xFFFF88));
        }

        font_.drawTextCentered(canvas_, label, x + cardW / 2, y + 14, 2, accent);

        int spriteSz = 72;
        canvas_.blitNearestFull(catalog_.getImage(itemIdx),
                                x + (cardW - spriteSz) / 2, y + 46 + bob, spriteSz, spriteSz);

        // Large, easy-to-read scale=2 wrapped item name (handles both short & 38-char long names cleanly!)
        int maxTextW = cardW - 24;
        const std::string& rawName = catalog_.entry(itemIdx).displayName;
        auto lines = font_.wrapText(rawName, maxTextW, 2);
        if (lines.size() > 3) {
            lines.resize(3);
            lines[2] = truncateFit(font_, lines[2], maxTextW, 2);
        }
        int linePitch = 21;
        int totalH = static_cast<int>(lines.size()) * linePitch - 5;
        int textZoneTop = y + 130;
        int textZoneH = 70;
        int ty = textZoneTop + std::max(0, (textZoneH - totalH) / 2);
        for (const auto& line : lines) {
            std::string safeLine = truncateFit(font_, line, maxTextW, 2);
            font_.drawTextCentered(canvas_, safeLine, x + cardW / 2, ty, 2, gfx::Color::fromHex(0xFFFFFF), true);
            ty += linePitch;
        }

        font_.drawTextCentered(canvas_, "Click to change", x + cardW / 2, y + cardH - 18, 1,
                               hovered ? gfx::Color::fromHex(0xFFFF88) : gfx::Color::fromHex(0x99AACC), true);
    };

    if (leftCardX >= 14 && (rightCardX + cardW) <= winW_ - 14) {
        drawMenuPlayerCard(leftCardX,  cardY, "PLAYER 1", gfx::Color::fromHex(0x55FFFF), p1ItemIdx_, bob1, mainP1CardRect_);
        drawMenuPlayerCard(rightCardX, cardY, "PLAYER 2", gfx::Color::fromHex(0xFFAA00), p2ItemIdx_, bob2, mainP2CardRect_);
    }

    // Footer bar
    canvas_.fillRect(0, winH_ - 34, winW_, 34, gfx::Color{0, 0, 0, 140});
    font_.drawText(canvas_, "Caro Craft v1.2 (C++17)", 16, winH_ - 24, 2, gfx::Color::fromHex(0xCCCCCC));
    font_.drawTextRight(canvas_, "F11: Fullscreen | Click P1/P2 Cards to Pick Items",
                        winW_ - 16, winH_ - 24, 2, gfx::Color::fromHex(0xCCCCCC));
}

void GameApp::renderNewGameSetup() {
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 115});

    int pw = 820;
    int ph = 626;
    int px = (winW_ - pw) / 2;
    int py = (winH_ - ph) / 2;

    canvas_.drawMinecraftPanel(px, py, pw, ph, true);
    font_.drawTextCentered(canvas_, "NEW MATCH SETUP", px + pw / 2, py + 18, 3, gfx::Color::fromHex(0xFFFF55));

    // Row 1: Game Mode (PvP / PvE)
    int y1 = py + 58;
    font_.drawText(canvas_, "GAME MODE:", px + 36, y1 + 10, 2, gfx::Color::fromHex(0xDDDDDD));
    addButton(BTN_SETUP_PVP, {px + 185, y1, 275, 36}, "Player vs Player", true, mode_ == caro::GameMode::PvP);
    addButton(BTN_SETUP_PVE, {px + 476, y1, 308, 36}, "Player vs AI Bot", true, mode_ == caro::GameMode::PvE);

    // Row 2: Board Size (Normal 12x12 / Large 20x20)
    int y2 = y1 + 44;
    font_.drawText(canvas_, "BOARD SIZE:", px + 36, y2 + 10, 2, gfx::Color::fromHex(0xDDDDDD));
    addButton(BTN_SETUP_SIZE12, {px + 185, y2, 275, 36}, "Normal (12x12)", true, selectedBoardSize_ == caro::DEFAULT_BOARD_SIZE);
    addButton(BTN_SETUP_SIZE20, {px + 476, y2, 308, 36}, "Large (20x20)",  true, selectedBoardSize_ == caro::LARGE_BOARD_SIZE);

    // Row 3: Match Timer & AI Difficulty
    int y3 = y2 + 44;
    if (mode_ == caro::GameMode::PvE) {
        font_.drawText(canvas_, "AI LEVEL:", px + 36, y3 + 10, 2, gfx::Color::fromHex(0xDDDDDD));
        addButton(BTN_SETUP_EASY,   {px + 185, y3, 120, 36}, "Easy",   true, difficulty_ == caro::AIDifficulty::Easy);
        addButton(BTN_SETUP_NORMAL, {px + 313, y3, 130, 36}, "Normal", true, difficulty_ == caro::AIDifficulty::Normal);
        addButton(BTN_SETUP_HARD,   {px + 451, y3, 120, 36}, "Hard",   true, difficulty_ == caro::AIDifficulty::Hard);

        addButton(BTN_SETUP_CLASSIC, {px + 586, y3, 95, 36}, "Classic", true, !rushMode_);
        addButton(BTN_SETUP_RUSH,    {px + 689, y3, 95, 36}, "Rush",    true, rushMode_);
    } else {
        font_.drawText(canvas_, "TIMER:", px + 36, y3 + 10, 2, gfx::Color::fromHex(0xDDDDDD));
        addButton(BTN_SETUP_CLASSIC, {px + 185, y3, 275, 36}, "Classic (No Limit)", true, !rushMode_);
        addButton(BTN_SETUP_RUSH,    {px + 476, y3, 308, 36}, "Rush (30s / Turn)",  true, rushMode_);
    }

    // Row 4: Player 1 & Player 2 Marker Cards
    int cardY = y3 + 48;
    int cardW = 362;
    int cardH = 316;
    int leftX = px + 36;
    int rightX = px + pw - 36 - cardW;

    auto drawPlayerCard = [&](int cx0, const std::string& header, gfx::Color headCol,
                              std::string& name, int fieldId, bool editable,
                              int itemIdx, int chooseBtnId, int randBtnId,
                              gfx::Rect& outNameRect, gfx::Rect& outSlotRect) {
        canvas_.drawMinecraftPanel(cx0, cardY, cardW, cardH, false);
        canvas_.fillRect(cx0 + 6, cardY + 6, cardW - 12, 28, gfx::Color{36, 36, 44, 240});
        font_.drawTextCentered(canvas_, header, cx0 + cardW / 2, cardY + 12, 2, headCol);

        // Name box
        outNameRect = {cx0 + 18, cardY + 42, cardW - 36, 32};
        bool active = (setupActiveField_ == fieldId && editable);
        canvas_.fillRect(outNameRect.x, outNameRect.y, outNameRect.w, outNameRect.h, gfx::Color{24, 24, 28, 255});
        canvas_.drawRectOutline(outNameRect.x, outNameRect.y, outNameRect.w, outNameRect.h, 2,
                                active ? gfx::Color::fromHex(0xFFFF55) : gfx::Color::fromHex(0x666666));
        std::string shown = name;
        if (active && static_cast<int>(animTime_ * 2.5f) % 2 == 0) shown.push_back('_');
        font_.drawText(canvas_, shown, outNameRect.x + 10, outNameRect.y + 8, 2,
                       editable ? gfx::Color::fromHex(0xFFFFFF) : gfx::Color::fromHex(0xAAAAAA));
        if (editable) {
            font_.drawTextRight(canvas_, "Click to edit", outNameRect.x + outNameRect.w - 8, outNameRect.y + 12,
                                1, gfx::Color::fromHex(0x888888), false);
        }

        // Recessed Minecraft item preview slot
        int slotSz = 80;
        int sx = cx0 + (cardW - slotSz) / 2;
        int sy = cardY + 84;
        outSlotRect = {sx, sy, slotSz, slotSz};
        canvas_.fillRect(sx, sy, slotSz, slotSz, gfx::Color{139, 139, 139, 255});
        canvas_.fillRect(sx, sy, slotSz, 3, gfx::Color{55, 55, 55, 255});
        canvas_.fillRect(sx, sy, 3, slotSz, gfx::Color{55, 55, 55, 255});
        canvas_.fillRect(sx, sy + slotSz - 3, slotSz, 3, gfx::Color{255, 255, 255, 255});
        canvas_.fillRect(sx + slotSz - 3, sy, 3, slotSz, gfx::Color{255, 255, 255, 255});

        const auto& img = catalog_.getImage(itemIdx);
        canvas_.blitNearestFull(img, sx + 8, sy + 8, 64, 64);

        // Wrapped scale=2 item display name (up to 2 crisp lines so long names never clip)
        int maxTextW = cardW - 24;
        auto lines = font_.wrapText(catalog_.entry(itemIdx).displayName, maxTextW, 2);
        if (lines.size() > 2) {
            lines.resize(2);
            lines[1] = truncateFit(font_, lines[1], maxTextW, 2);
        }
        int linePitch = 21;
        int totalH = static_cast<int>(lines.size()) * linePitch - 5;
        int textAreaTop = sy + slotSz + 8;
        int textAreaH = (cardY + cardH - 52) - textAreaTop;
        int ty = textAreaTop + std::max(0, (textAreaH - totalH) / 2);
        for (const auto& line : lines) {
            font_.drawTextCentered(canvas_, truncateFit(font_, line, maxTextW, 2),
                                   cx0 + cardW / 2, ty, 2, gfx::Color::fromHex(0x222222), false);
            ty += linePitch;
        }

        // Choose Item + Random buttons
        addButton(chooseBtnId, {cx0 + 18, cardY + cardH - 48, 224, 36}, "Choose Item");
        addButton(randBtnId,   {cx0 + 250, cardY + cardH - 48, 94, 36}, "Random");
    };

    drawPlayerCard(leftX, "PLAYER 1 (FIRST)", gfx::Color::fromHex(0x55FFFF),
                   p1Name_, 1, true, p1ItemIdx_, BTN_SETUP_P1_ITEM, BTN_SETUP_P1_RAND,
                   setupP1NameRect_, setupP1SlotRect_);

    std::string p2Label = (mode_ == caro::GameMode::PvE) ? "AI OPPONENT" : "PLAYER 2";
    std::string displayP2 = (mode_ == caro::GameMode::PvE) ? "AI Bot" : p2Name_;
    drawPlayerCard(rightX, p2Label, gfx::Color::fromHex(0xFFAA00),
                   displayP2, 2, mode_ == caro::GameMode::PvP, p2ItemIdx_, BTN_SETUP_P2_ITEM, BTN_SETUP_P2_RAND,
                   setupP2NameRect_, setupP2SlotRect_);

    // Bottom action bar
    int botY = py + ph - 54;
    addButton(BTN_SETUP_BACK,  {px + 36, botY, 170, 40}, "Back");
    addButton(BTN_SETUP_SWAP,  {px + 224, botY, 210, 40}, "Swap Items");
    addButton(BTN_SETUP_START, {px + pw - 36 - 300, botY, 300, 40}, "Start Match!", true, true);

    drawAllButtons();
}

void GameApp::renderItemPicker() {
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 130});

    int pw = std::min(winW_ - 60, 960);
    int ph = std::min(winH_ - 44, 680);
    int px = (winW_ - pw) / 2;
    int py = (winH_ - ph) / 2;

    canvas_.drawMinecraftPanel(px, py, pw, ph, false); // Authentic light-gray Minecraft Creative Inventory look!

    // Header bar
    canvas_.fillRect(px + 8, py + 8, pw - 16, 46, gfx::Color{38, 38, 46, 245});
    std::string who = (pickerTargetPlayer_ == 1 || pickerTargetPlayer_ == 3) ? "PLAYER 1" : "PLAYER 2";
    font_.drawText(canvas_, "SELECT MARKER ITEM FOR " + who, px + 22, py + 22, 2, gfx::Color::fromHex(0xFFFF55));

    int curIdx = (pickerTargetPlayer_ == 1) ? p1ItemIdx_
               : (pickerTargetPlayer_ == 2) ? p2ItemIdx_
               : (pickerTargetPlayer_ == 3) ? catalog_.findByFilename(settings_.defaultP1Item, 0)
                                            : catalog_.findByFilename(settings_.defaultP2Item, 1);
    int oppIdx = (pickerTargetPlayer_ == 1) ? p2ItemIdx_
               : (pickerTargetPlayer_ == 2) ? p1ItemIdx_
               : (pickerTargetPlayer_ == 3) ? catalog_.findByFilename(settings_.defaultP2Item, 1)
                                            : catalog_.findByFilename(settings_.defaultP1Item, 0);

    // Current selected preview on top-right of header
    if (curIdx >= 0) {
        const auto& curImg = catalog_.getImage(curIdx);
        canvas_.blitNearestFull(curImg, px + pw - 58, py + 15, 32, 32);
        std::string curName = truncateFit(font_, "Current: " + catalog_.entry(curIdx).displayName, 290, 2);
        font_.drawTextRight(canvas_, curName, px + pw - 68, py + 23, 2, gfx::Color::fromHex(0x55FF55));
    }

    // Search bar + Clear + Random
    int rowY = py + 64;
    gfx::Rect searchRect{px + 18, rowY, pw - 270, 36};
    canvas_.fillRect(searchRect.x, searchRect.y, searchRect.w, searchRect.h, gfx::Color{24, 24, 30, 255});
    canvas_.drawRectOutline(searchRect.x, searchRect.y, searchRect.w, searchRect.h, 2, gfx::Color::fromHex(0xFFFF55));
    if (pickerSearch_.empty()) {
        font_.drawText(canvas_, "Type to search all 792 items (e.g. sword, apple, egg)...",
                       searchRect.x + 12, searchRect.y + 10, 2, gfx::Color::fromHex(0x888888), false);
    } else {
        std::string txt = pickerSearch_;
        if (static_cast<int>(animTime_ * 2.5f) % 2 == 0) txt.push_back('_');
        font_.drawText(canvas_, txt, searchRect.x + 12, searchRect.y + 10, 2, gfx::Color::fromHex(0xFFFFFF), false);
    }

    addButton(BTN_PICK_CLEAR_SEARCH, {searchRect.x + searchRect.w + 10, rowY, 100, 36}, "Clear");
    addButton(BTN_PICK_RANDOM,       {searchRect.x + searchRect.w + 118, rowY, 124, 36}, "Random");

    // Category filter buttons
    int catY = rowY + 46;
    int catCount = 6;
    int catGap = 8;
    int catW = (pw - 36 - (catCount - 1) * catGap) / catCount;
    for (int i = 0; i < catCount; ++i) {
        auto cat = static_cast<ItemCategory>(i);
        addButton(BTN_PICK_CAT_BASE + i,
                  {px + 18 + i * (catW + catGap), catY, catW, 34},
                  ItemCatalog::categoryName(cat), true, pickerCategory_ == cat);
    }

    // Item Grid: 12 columns x 5 rows = 60 items per page
    const int cols = 12;
    const int rows = 5;
    const int perPage = cols * rows;
    int gridY = catY + 46;
    int availW = pw - 44;
    int availH = ph - (gridY - py) - 68;
    int cellStep = std::min(availW / cols, availH / rows);
    cellStep = std::clamp(cellStep, 52, 74);
    int gridW = cols * cellStep;
    int gridX = px + (pw - gridW) / 2;

    int totalItems = static_cast<int>(pickerFiltered_.size());
    int totalPages = std::max(1, (totalItems + perPage - 1) / perPage);
    pickerPage_ = std::clamp(pickerPage_, 0, totalPages - 1);

    pickerSlotHits_.clear();
    pickerHoverItem_ = -1;

    int startIdx = pickerPage_ * perPage;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            int slotIndex = r * cols + c;
            int sx = gridX + c * cellStep;
            int sy = gridY + r * cellStep;
            int sz = cellStep - 4;

            // Classic recessed Minecraft slot
            canvas_.fillRect(sx, sy, sz, sz, gfx::Color{139, 139, 139, 255});
            canvas_.fillRect(sx, sy, sz, 2, gfx::Color{55, 55, 55, 255});
            canvas_.fillRect(sx, sy, 2, sz, gfx::Color{55, 55, 55, 255});
            canvas_.fillRect(sx, sy + sz - 2, sz, 2, gfx::Color{255, 255, 255, 255});
            canvas_.fillRect(sx + sz - 2, sy, 2, sz, gfx::Color{255, 255, 255, 255});

            int listPos = startIdx + slotIndex;
            if (listPos >= totalItems) continue;

            int itemIdx = pickerFiltered_[listPos];
            gfx::Rect hit{sx, sy, sz, sz};
            pickerSlotHits_.push_back({hit, itemIdx});

            bool isSelected = (itemIdx == curIdx);
            bool isOpp = (itemIdx == oppIdx);
            bool isHover = hit.contains(mouseX_, mouseY_);
            if (isHover) pickerHoverItem_ = itemIdx;

            if (isSelected) {
                canvas_.fillRect(sx + 2, sy + 2, sz - 4, sz - 4, gfx::Color{60, 220, 100, 95});
                canvas_.drawRectOutline(sx, sy, sz, sz, 3, gfx::Color::fromHex(0x55FF55));
            } else if (isOpp) {
                canvas_.fillRect(sx + 2, sy + 2, sz - 4, sz - 4, gfx::Color{220, 60, 60, 95});
            }

            // Draw item sprite crisp at integer multiple of 16
            int spriteSz = (sz >= 56) ? 48 : 32;
            const auto& img = catalog_.getImage(itemIdx);
            canvas_.blitNearestFull(img, sx + (sz - spriteSz) / 2, sy + (sz - spriteSz) / 2,
                                    spriteSz, spriteSz, isOpp ? 140 : 255);

            if (isOpp) {
                font_.drawText(canvas_, "USED", sx + 4, sy + sz - 12, 1, gfx::Color::fromHex(0xFF6666), true);
            }
            if (isHover) {
                canvas_.fillRect(sx + 2, sy + 2, sz - 4, sz - 4, gfx::Color{255, 255, 255, 90});
            }
        }
    }

    if (totalItems == 0) {
        font_.drawTextCentered(canvas_, "No items match your search.",
                               px + pw / 2, gridY + (rows * cellStep) / 2 - 8, 2,
                               gfx::Color::fromHex(0x333333), false);
    }

    // Footer pagination bar
    int botY = py + ph - 52;
    addButton(BTN_PICK_BACK, {px + 18, botY, 150, 38}, "Back");
    addButton(BTN_PICK_PREV, {px + pw / 2 - 220, botY, 130, 38}, "< Prev", pickerPage_ > 0);
    addButton(BTN_PICK_NEXT, {px + pw / 2 + 90,  botY, 130, 38}, "Next >", pickerPage_ + 1 < totalPages);

    std::ostringstream pageInfo;
    pageInfo << "Page " << (pickerPage_ + 1) << "/" << totalPages << " (" << totalItems << ")";
    font_.drawTextCentered(canvas_, pageInfo.str(), px + pw / 2, botY + 11, 2, gfx::Color::fromHex(0x2B2B2B), false);

    drawAllButtons();

    // Render Minecraft purple hover tooltip on top of everything
    if (pickerHoverItem_ >= 0) {
        const auto& e = catalog_.entry(pickerHoverItem_);
        std::string sub = (pickerHoverItem_ == oppIdx)
            ? "Already used by opponent"
            : (pickerHoverItem_ == curIdx ? "Currently selected" : "Click to choose this marker");
        renderTooltip(e.displayName, sub, mouseX_, mouseY_);
    }
}

void GameApp::renderPlaying() {
    // Light atmospheric scrim so HUD panels and inventory board stand out crisply over background.png
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 56});

    BoardGeometry g = computeBoardGeometry();
    const bool isLarge = (board_.size() == caro::LARGE_BOARD_SIZE);
    const gfx::Image& boardTex = isLarge ? invBoard20_ : invBoard12_;

    // Subtle drop shadow behind inventory board
    canvas_.fillRect(g.x + 8, g.y + 8, g.w, g.h, gfx::Color{0, 0, 0, 120});
    canvas_.blitNearestFull(boardTex, g.x, g.y, g.w, g.h);

    // === 1. Top Region of inventory12.png / inventory20.png (shared exact coordinates!) ===
    // 1a. Black portrait box (26, 8) -> (74, 77) = 49 x 70 texture px
    gfx::Rect portRect = texRectToScreen(g, 26, 8, 49, 70);
    int activePlayer = board_.currentTurn();
    int activeItemIdx = (activePlayer == 1) ? p1ItemIdx_ : p2ItemIdx_;
    int waitItemIdx = (activePlayer == 1) ? p2ItemIdx_ : p1ItemIdx_;

    int bob = static_cast<int>(std::sin(animTime_ * 3.6f) * 2.5f * g.scale);
    int bigSprite = std::max(24, static_cast<int>(std::round(32.0f * g.scale)));
    canvas_.blitNearestFull(catalog_.getImage(activeItemIdx),
                            portRect.x + (portRect.w - bigSprite) / 2,
                            portRect.y + static_cast<int>(std::round(8.0f * g.scale)) + bob,
                            bigSprite, bigSprite);

    std::string turnTag = (board_.result() == caro::MatchResult::P1Win) ? "P1 WIN"
                        : (board_.result() == caro::MatchResult::P2Win) ? "P2 WIN"
                        : (board_.result() == caro::MatchResult::Draw)  ? "DRAW"
                        : (mode_ == caro::GameMode::PvE && activePlayer == 2) ? "AI..."
                        : (activePlayer == 1 ? "P1 TURN" : "P2 TURN");
    gfx::Color tagCol = (activePlayer == 1) ? gfx::Color::fromHex(0x55FFFF) : gfx::Color::fromHex(0xFFAA00);
    int tagScale = (g.scale >= 2.5f) ? 2 : 1;
    font_.drawTextCentered(canvas_, turnTag, portRect.x + portRect.w / 2,
                           portRect.y + portRect.h - font_.lineHeight(tagScale) - 4,
                           tagScale, tagCol, true);

    // 1b. Offhand slot (77, 62): waiting player's item
    gfx::Rect offRect = texRectToScreen(g, 77, 62, INV_SLOT_SIZE, INV_SLOT_SIZE);
    canvas_.blitNearestFull(catalog_.getImage(waitItemIdx), offRect.x, offRect.y, offRect.w, offRect.h, 210);

    // 1c. 4 Armor Quick-Action Slots (8,8), (8,26), (8,44), (8,62)
    const int quickIcons[4] = {iconBook_, iconClock_, iconSave_, iconPause_};
    const char* quickTitles[4] = {"How to Play Book", "Undo Move", "Save Game", "Pause Menu"};
    const char* quickSubs[4]   = {"Shortcut: H", "Shortcut: U", "Shortcut: L", "Shortcut: ESC"};
    hoveredQuickSlot_ = -1;
    for (int i = 0; i < 4; ++i) {
        gfx::Rect qr = quickSlotRect(g, i);
        if (quickIcons[i] >= 0) {
            canvas_.blitNearestFull(catalog_.getImage(quickIcons[i]), qr.x, qr.y, qr.w, qr.h);
        }
        if (playOverlay_ == PlayOverlay::None && qr.contains(mouseX_, mouseY_)) {
            hoveredQuickSlot_ = i;
            canvas_.fillRect(qr.x, qr.y, qr.w, qr.h, gfx::Color{255, 255, 255, 95});
        }
    }

    // 1d. 2x2 Crafting Grid + Output Slot: Show Matchup -> Leader / Trophy!
    gfx::Rect matchLblPos = texRectToScreen(g, 98, 6, 40, 10);
    font_.drawText(canvas_, "MATCHUP", matchLblPos.x, matchLblPos.y,
                   (g.scale >= 2.5f) ? 2 : 1, gfx::Color::fromHex(0x404040), false);
    gfx::Rect c1Rect = texRectToScreen(g, 98, 18, INV_SLOT_SIZE, INV_SLOT_SIZE);
    gfx::Rect c2Rect = texRectToScreen(g, 116, 36, INV_SLOT_SIZE, INV_SLOT_SIZE);
    canvas_.blitNearestFull(catalog_.getImage(p1ItemIdx_), c1Rect.x, c1Rect.y, c1Rect.w, c1Rect.h);
    canvas_.blitNearestFull(catalog_.getImage(p2ItemIdx_), c2Rect.x, c2Rect.y, c2Rect.w, c2Rect.h);

    // Output slot (154, 28): Shows winner once match finishes; only shows live leader if Live Analysis is ON.
    int outIcon = -1;
    if (board_.result() == caro::MatchResult::P1Win) outIcon = p1ItemIdx_;
    else if (board_.result() == caro::MatchResult::P2Win) outIcon = p2ItemIdx_;
    else if (board_.result() == caro::MatchResult::Draw) outIcon = iconTrophy_;
    else if (settings_.showAdvantageBar && board_.result() == caro::MatchResult::Ongoing && board_.moveCount() > 0) {
        if (advantageScore_ < -0.15f) outIcon = p1ItemIdx_;
        else if (advantageScore_ > 0.15f) outIcon = p2ItemIdx_;
    }
    gfx::Rect outRect = texRectToScreen(g, 154, 28, INV_SLOT_SIZE, INV_SLOT_SIZE);
    if (outIcon >= 0) {
        canvas_.blitNearestFull(catalog_.getImage(outIcon), outRect.x, outRect.y, outRect.w, outRect.h);
    } else {
        int qScale = (outRect.w >= 36) ? 3 : (outRect.w >= 20 ? 2 : 1);
        font_.drawTextCentered(canvas_, "?", outRect.x + outRect.w / 2,
                               outRect.y + (outRect.h - font_.lineHeight(qScale)) / 2 + 1,
                               qScale, gfx::Color::fromHex(0xE6E6E6), true);
    }

    // Extra clean badge in the wide top-right gray bar of inventory20.png
    if (isLarge) {
        gfx::Rect badgeArea = texRectToScreen(g, 196, 18, 166, 52);
        font_.drawTextCentered(canvas_, "LARGE ARENA", badgeArea.x + badgeArea.w / 2,
                               badgeArea.y + 6, (g.scale >= 1.5f) ? 2 : 1,
                               gfx::Color::fromHex(0x3F3F3F), false);
        font_.drawTextCentered(canvas_, "20 x 20  (400 SLOTS)", badgeArea.x + badgeArea.w / 2,
                               badgeArea.y + ((g.scale >= 1.5f) ? 28 : 20), 1,
                               gfx::Color::fromHex(0x555555), false);
    }

    // === 2. Dynamic 12x12 or 20x20 Caro Grid ===
    auto isWinCell = [&](int r, int c) {
        for (const auto& p : board_.winningLine()) {
            if (p.first == r && p.second == c) return true;
        }
        return false;
    };

    const auto& hist = board_.history();
    int lastR = hist.empty() ? -1 : hist.back().row;
    int lastC = hist.empty() ? -1 : hist.back().col;
    int boardSz = board_.size();

    float winPulse = 0.5f + 0.5f * std::sin(animTime_ * 8.0f);

    for (int r = 0; r < boardSz; ++r) {
        for (int c = 0; c < boardSz; ++c) {
            gfx::Rect sr = slotRectOnScreen(g, r, c);
            int cellVal = board_.get(r, c);

            if (isWinCell(r, c)) {
                uint8_t ga = static_cast<uint8_t>(110 + 90 * winPulse);
                canvas_.fillRect(sr.x, sr.y, sr.w, sr.h, gfx::Color{255, 215, 40, ga});
                canvas_.drawRectOutline(sr.x - 1, sr.y - 1, sr.w + 2, sr.h + 2, 2,
                                        gfx::Color::fromHex(0xFFFF55));
            } else if (r == lastR && c == lastC) {
                canvas_.fillRect(sr.x, sr.y, sr.w, sr.h, gfx::Color{80, 220, 255, 68});
                canvas_.drawRectOutline(sr.x, sr.y, sr.w, sr.h, 2, gfx::Color::fromHex(0x55FFFF));
            }

            if (cellVal == 1) {
                canvas_.blitNearestFull(catalog_.getImage(p1ItemIdx_), sr.x, sr.y, sr.w, sr.h);
            } else if (cellVal == 2) {
                canvas_.blitNearestFull(catalog_.getImage(p2ItemIdx_), sr.x, sr.y, sr.w, sr.h);
            } else if (playOverlay_ == PlayOverlay::None &&
                       board_.result() == caro::MatchResult::Ongoing &&
                       !(mode_ == caro::GameMode::PvE && board_.currentTurn() == 2) &&
                       r == cursorRow_ && c == cursorCol_) {
                canvas_.fillRect(sr.x, sr.y, sr.w, sr.h, gfx::Color{255, 255, 255, 90});
                canvas_.blitNearestFull(catalog_.getImage(activeItemIdx), sr.x, sr.y, sr.w, sr.h, 115);
                canvas_.drawRectOutline(sr.x, sr.y, sr.w, sr.h, 2, gfx::Color::fromHex(0xFFFFFF));
            }
        }
    }

    if (playOverlay_ == PlayOverlay::None && board_.result() == caro::MatchResult::Ongoing &&
        board_.inBounds(cursorRow_, cursorCol_) && board_.get(cursorRow_, cursorCol_) != 0) {
        gfx::Rect csr = slotRectOnScreen(g, cursorRow_, cursorCol_);
        canvas_.drawRectOutline(csr.x, csr.y, csr.w, csr.h, 2, gfx::Color::fromHex(0xFF6666));
    }

    if (board_.winningLine().size() >= 5) {
        auto first = board_.winningLine().front();
        auto last = board_.winningLine().back();
        gfx::Rect r0 = slotRectOnScreen(g, first.first, first.second);
        gfx::Rect r1 = slotRectOnScreen(g, last.first, last.second);
        canvas_.drawLine(r0.x + r0.w / 2, r0.y + r0.h / 2,
                         r1.x + r1.w / 2, r1.y + r1.h / 2,
                         isLarge ? 3 : 4,
                         gfx::Color{255, 235, 70, static_cast<uint8_t>(160 + 80 * winPulse)});
    }

    // Optional crisp board coordinates (A..L / A..T along bottom, 1..12 / 1..20 along left)
    if (settings_.showCoordinates) {
        int cScale = (!isLarge && g.scale >= 2.5f) ? 2 : 1;
        for (int c = 0; c < boardSz; ++c) {
            gfx::Rect sr = slotRectOnScreen(g, boardSz - 1, c);
            std::string lbl(1, static_cast<char>('A' + c));
            font_.drawTextCentered(canvas_, lbl, sr.x + sr.w / 2, g.y + g.h + 5, cScale, gfx::Color::fromHex(0xFFFFAA));
        }
        for (int r = 0; r < boardSz; ++r) {
            gfx::Rect sr = slotRectOnScreen(g, r, 0);
            std::string lbl = std::to_string(r + 1);
            font_.drawTextRight(canvas_, lbl, g.x - 6, sr.y + (sr.h - font_.lineHeight(cScale)) / 2,
                                cScale, gfx::Color::fromHex(0xFFFFAA));
        }
    }

    // === 3. Left Side HUD Panel (Players, Scores, Clock, Analysis / Series Score) ===
    int sideMargin = 14;
    int coordGap = settings_.showCoordinates ? 24 : 4;
    int leftW = std::min(340, g.x - sideMargin * 2 - coordGap);
    int panelH = std::min(winH_ - 20, std::max(g.h, 584));
    int panelTop = (winH_ - panelH) / 2;

    if (leftW >= 200) {
        int lx = sideMargin;
        canvas_.drawMinecraftPanel(lx, panelTop, leftW, panelH, true);

        font_.drawTextCentered(canvas_, "MATCH STATUS", lx + leftW / 2, panelTop + 14, 2, gfx::Color::fromHex(0xFFFF55));

        auto drawPlayerHud = [&](int y0, int playerNum, const std::string& name, int itemIdx,
                                 int wins, int losses, bool isTurn, gfx::Color accent) {
            int cardH = 128;
            canvas_.fillRect(lx + 12, y0, leftW - 24, cardH,
                             isTurn ? gfx::Color{45, 58, 72, 235} : gfx::Color{24, 24, 32, 220});
            canvas_.drawRectOutline(lx + 12, y0, leftW - 24, cardH, 2,
                                    isTurn ? accent : gfx::Color{70, 70, 82, 255});

            canvas_.fillRect(lx + 20, y0 + 14, 50, 50, gfx::Color{110, 110, 118, 255});
            canvas_.drawRectOutline(lx + 20, y0 + 14, 50, 50, 2, gfx::Color{35, 35, 42, 255});
            canvas_.blitNearestFull(catalog_.getImage(itemIdx), lx + 23, y0 + 17, 44, 44);

            int textX = lx + 78;
            int textW = leftW - 96;
            std::string dispName = truncateFit(font_, name, textW, 2);
            font_.drawText(canvas_, dispName, textX, y0 + 14, 2, accent);

            std::string badge = isTurn
                ? ((mode_ == caro::GameMode::PvE && playerNum == 2) ? "THINKING..." : "ACTIVE TURN")
                : "WAITING";
            font_.drawText(canvas_, badge, textX, y0 + 34, 1,
                           isTurn ? gfx::Color::fromHex(0x55FF55) : gfx::Color::fromHex(0x999999));

            // Wrap long item names cleanly up to 2 lines at scale=1 inside the HUD card
            auto itemLines = font_.wrapText(catalog_.entry(itemIdx).displayName, textW, 1);
            if (itemLines.size() > 2) {
                itemLines.resize(2);
                itemLines[1] = truncateFit(font_, itemLines[1], textW, 1);
            }
            for (size_t li = 0; li < itemLines.size(); ++li) {
                font_.drawText(canvas_, truncateFit(font_, itemLines[li], textW, 1),
                               textX, y0 + 48 + static_cast<int>(li) * 11, 1, gfx::Color::fromHex(0xDDDDDD));
            }

            int moves = board_.moveCountFor(playerNum);
            font_.drawText(canvas_, "Moves: " + std::to_string(moves), lx + 20, y0 + 80, 2, gfx::Color::fromHex(0xEAEAEA));
            std::string rec = "W:" + std::to_string(wins) + "  L:" + std::to_string(losses) + "  D:" + std::to_string(draws_);
            font_.drawText(canvas_, rec, lx + 20, y0 + 104, 1, gfx::Color::fromHex(0xCCCCCC));
        };

        bool p1Turn = (board_.result() == caro::MatchResult::Ongoing && board_.currentTurn() == 1);
        bool p2Turn = (board_.result() == caro::MatchResult::Ongoing && board_.currentTurn() == 2);
        std::string p2Shown = (mode_ == caro::GameMode::PvE)
            ? (difficulty_ == caro::AIDifficulty::Easy ? "AI (Easy)"
               : difficulty_ == caro::AIDifficulty::Hard ? "AI (Hard)" : "AI (Normal)")
            : p2Name_;

        drawPlayerHud(panelTop + 42,  1, p1Name_, p1ItemIdx_, p1Wins_, p2Wins_, p1Turn, gfx::Color::fromHex(0x55FFFF));
        drawPlayerHud(panelTop + 180, 2, p2Shown, p2ItemIdx_, p2Wins_, p1Wins_, p2Turn, gfx::Color::fromHex(0xFFAA00));

        // Match Clock & Rules Box
        int infoY = panelTop + 320;
        canvas_.fillRect(lx + 12, infoY, leftW - 24, 128, gfx::Color{24, 24, 32, 220});
        canvas_.drawRectOutline(lx + 12, infoY, leftW - 24, 128, 2, gfx::Color{70, 70, 82, 255});

        font_.drawText(canvas_, "TIME: " + formatClock(static_cast<int>(matchElapsed_)),
                       lx + 22, infoY + 14, 2, gfx::Color::fromHex(0xFFFFFF));

        std::string modeTxt = std::string(mode_ == caro::GameMode::PvE ? "PvE" : "PvP") +
                              " (" + std::to_string(boardSz) + "x" + std::to_string(boardSz) + ")";
        font_.drawText(canvas_, truncateFit(font_, "Mode: " + modeTxt, leftW - 44, 2),
                       lx + 22, infoY + 40, 2, gfx::Color::fromHex(0xCCCCCC));

        std::string ruleTxt = settings_.strictBlockedEnds ? "Rule: Strict Caro" : "Rule: Standard 5";
        font_.drawText(canvas_, ruleTxt, lx + 22, infoY + 64, 1, gfx::Color::fromHex(0xAAAAAA));

        if (rushMode_) {
            int secs = static_cast<int>(std::ceil(turnTimeLeft_));
            gfx::Color tc = (secs <= 8) ? gfx::Color::fromHex(0xFF5555) : gfx::Color::fromHex(0x55FF55);
            font_.drawText(canvas_, "TURN LEFT: " + std::to_string(secs) + "s", lx + 22, infoY + 84, 2, tc);
            int barW = leftW - 44;
            int fillW = static_cast<int>(barW * std::clamp(turnTimeLeft_ / 30.0f, 0.0f, 1.0f));
            canvas_.fillRect(lx + 22, infoY + 106, barW, 10, gfx::Color{40, 40, 48, 255});
            canvas_.fillRect(lx + 22, infoY + 106, fillW, 10, tc);
        } else {
            std::string movesTxt = "Moves: " + std::to_string(board_.moveCount()) + "/" + std::to_string(board_.maxMoves());
            int mScale = (font_.measureWidth(movesTxt, 2) <= leftW - 44) ? 2 : 1;
            font_.drawText(canvas_, movesTxt, lx + 22, infoY + 88, mScale, gfx::Color::fromHex(0xDDDDDD));
        }

        // Live Analysis (Momentum Bar) - completely hidden when Live Analysis is OFF to preserve suspense!
        int advY = infoY + 140;
        int advH = std::min(96, panelTop + panelH - advY - 12);
        if (advH >= 74) {
            if (settings_.showAdvantageBar) {
                canvas_.fillRect(lx + 12, advY, leftW - 24, advH, gfx::Color{24, 24, 32, 220});
                canvas_.drawRectOutline(lx + 12, advY, leftW - 24, advH, 2, gfx::Color{70, 70, 82, 255});
                font_.drawTextCentered(canvas_, "LIVE ANALYSIS", lx + leftW / 2, advY + 10, 2, gfx::Color::fromHex(0xFFFFAA));

                int barX = lx + 22;
                int barY = advY + 36;
                int barW = leftW - 44;
                int barH = 18;
                float p1Ratio = std::clamp(0.5f - advantageScore_ * 0.48f, 0.04f, 0.96f);
                int split = static_cast<int>(barW * p1Ratio);
                canvas_.fillRect(barX, barY, split, barH, gfx::Color::fromHex(0x33CCCC));
                canvas_.fillRect(barX + split, barY, barW - split, barH, gfx::Color::fromHex(0xE09922));
                canvas_.fillRect(barX + barW / 2 - 1, barY - 3, 2, barH + 6, gfx::Color::fromHex(0xFFFFFF));
                canvas_.drawRectOutline(barX, barY, barW, barH, 2, gfx::Color::fromHex(0x111111));

                std::string advStatus = (advantageScore_ < -0.18f) ? "P1 Advantage"
                                      : (advantageScore_ > 0.18f)  ? "P2 Advantage"
                                                                   : "Balanced";
                font_.drawTextCentered(canvas_, advStatus, lx + leftW / 2, advY + advH - 24, 2, gfx::Color::fromHex(0xDDDDDD));
            } else {
                canvas_.fillRect(lx + 12, advY, leftW - 24, advH, gfx::Color{24, 24, 32, 220});
                canvas_.drawRectOutline(lx + 12, advY, leftW - 24, advH, 2, gfx::Color{70, 70, 82, 255});
                font_.drawTextCentered(canvas_, "SERIES SCORE", lx + leftW / 2, advY + 10, 2, gfx::Color::fromHex(0xFFFFAA));
                std::string scoreLine = std::to_string(p1Wins_) + "  -  " + std::to_string(p2Wins_);
                font_.drawTextCentered(canvas_, scoreLine, lx + leftW / 2, advY + 36, 2, gfx::Color::fromHex(0xFFFFFF));
                font_.drawTextCentered(canvas_, truncateFit(font_, "Draws: " + std::to_string(draws_) + " | Analysis Hidden", leftW - 36, 1),
                                       lx + leftW / 2, advY + advH - 18, 1, gfx::Color::fromHex(0x999999));
            }
        }
    }

    // === 4. Right Side HUD Panel (Move Log + Quick Buttons) ===
    int rx = g.x + g.w + sideMargin;
    int rightW = std::min(340, winW_ - rx - sideMargin);
    if (rightW >= 200) {
        canvas_.drawMinecraftPanel(rx, panelTop, rightW, panelH, true);
        font_.drawTextCentered(canvas_, "MOVE LOG", rx + rightW / 2, panelTop + 14, 2, gfx::Color::fromHex(0xFFFF55));

        int btnH = 38;
        int btnGap = 9;
        int buttonsBlockH = 5 * btnH + 4 * btnGap;
        int logY = panelTop + 42;
        int logH = std::max(140, panelH - 42 - buttonsBlockH - 50);
        canvas_.fillRect(rx + 12, logY, rightW - 24, logH, gfx::Color{18, 18, 24, 230});
        canvas_.drawRectOutline(rx + 12, logY, rightW - 24, logH, 2, gfx::Color{70, 70, 82, 255});

        if (hist.empty()) {
            font_.drawTextCentered(canvas_, "No moves yet.", rx + rightW / 2, logY + logH / 2 - 16,
                                   2, gfx::Color::fromHex(0x888888));
            font_.drawTextCentered(canvas_, "Click any slot!", rx + rightW / 2, logY + logH / 2 + 8,
                                   1, gfx::Color::fromHex(0x777777));
        } else {
            int maxRows = std::max(4, (logH - 16) / 27);
            int start = std::max(0, static_cast<int>(hist.size()) - maxRows);
            for (int i = start; i < static_cast<int>(hist.size()); ++i) {
                const auto& m = hist[i];
                int rowY = logY + 8 + (i - start) * 27;
                int icon = (m.player == 1) ? p1ItemIdx_ : p2ItemIdx_;
                canvas_.blitNearestFull(catalog_.getImage(icon), rx + 20, rowY, 20, 20);
                std::string whoName = (m.player == 1) ? p1Name_
                                    : (mode_ == caro::GameMode::PvE ? "AI" : p2Name_);
                std::string coord = caro::Board::coordString(m.row, m.col);
                int coordW = font_.measureWidth(coord, 2);
                int availNameW = std::max(40, rightW - 72 - coordW - 16);
                std::string entryTxt = truncateFit(font_, "#" + std::to_string(i + 1) + " " + whoName, availNameW, 2);
                gfx::Color col = (m.player == 1) ? gfx::Color::fromHex(0x88FFFF) : gfx::Color::fromHex(0xFFCC66);
                font_.drawText(canvas_, entryTxt, rx + 46, rowY + 3, 2, col);
                font_.drawTextRight(canvas_, coord, rx + rightW - 20, rowY + 3, 2, gfx::Color::fromHex(0xFFFFFF));
            }
        }

        int btnX = rx + 16;
        int btnW = rightW - 32;
        int btnY = logY + logH + 14;
        bool hudInteractive = (playOverlay_ == PlayOverlay::None);

        if (inspectingEndBoard_ && board_.result() != caro::MatchResult::Ongoing) {
            addButton(BTN_PLAY_SHOW_RESULT, {btnX, btnY, btnW, btnH}, "Show Result", true, true);
        } else {
            addButton(BTN_PLAY_UNDO, {btnX, btnY, btnW, btnH}, "Undo (U)",
                      hudInteractive && settings_.undoAllowed && board_.moveCount() > 0);
        }
        addButton(BTN_PLAY_SAVE,  {btnX, btnY + 1 * (btnH + btnGap), btnW, btnH}, "Save Game (L)", hudInteractive);
        addButton(BTN_PLAY_LOAD,  {btnX, btnY + 2 * (btnH + btnGap), btnW, btnH}, "Load Game (T)", hudInteractive);
        addButton(BTN_PLAY_GUIDE, {btnX, btnY + 3 * (btnH + btnGap), btnW, btnH}, "Guide Book (H)", hudInteractive);
        addButton(BTN_PLAY_PAUSE, {btnX, btnY + 4 * (btnH + btnGap), btnW, btnH}, "Pause (ESC)", hudInteractive);

        font_.drawTextCentered(canvas_, truncateFit(font_, "WASD/Arrows + Enter or Click", rightW - 20, 1),
                               rx + rightW / 2, panelTop + panelH - 18, 1, gfx::Color::fromHex(0xAAAAAA));
    }

    // Draw HUD buttons before any modal overlay
    if (playOverlay_ == PlayOverlay::None) {
        drawAllButtons();
        if (hoveredQuickSlot_ >= 0) {
            renderTooltip(quickTitles[hoveredQuickSlot_], quickSubs[hoveredQuickSlot_], mouseX_, mouseY_);
        }
        return;
    }

    // Draw HUD buttons underneath modal, then reset active buttons strictly for modal!
    drawAllButtons();
    beginButtons();
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 150});

    int cx = winW_ / 2;
    int cy = winH_ / 2;

    if (playOverlay_ == PlayOverlay::PauseMenu) {
        int mw = 380, mh = 430;
        int mx = cx - mw / 2, my = cy - mh / 2;
        canvas_.drawMinecraftPanel(mx, my, mw, mh, true);
        font_.drawTextCentered(canvas_, "GAME PAUSED", cx, my + 22, 3, gfx::Color::fromHex(0xFFFF55));

        int bw = 300, bh = 40, gap = 10, sy = my + 74;
        addButton(BTN_PAUSE_RESUME,   {cx - bw / 2, sy + 0 * (bh + gap), bw, bh}, "Resume Match");
        addButton(BTN_PAUSE_SAVE,     {cx - bw / 2, sy + 1 * (bh + gap), bw, bh}, "Save Game");
        addButton(BTN_PAUSE_LOAD,     {cx - bw / 2, sy + 2 * (bh + gap), bw, bh}, "Load Game");
        addButton(BTN_PAUSE_GUIDE,    {cx - bw / 2, sy + 3 * (bh + gap), bw, bh}, "How to Play");
        addButton(BTN_PAUSE_SETTINGS, {cx - bw / 2, sy + 4 * (bh + gap), bw, bh}, "Settings");
        addButton(BTN_PAUSE_RESTART,  {cx - bw / 2, sy + 5 * (bh + gap), bw, bh}, "Restart Match");
        addButton(BTN_PAUSE_MAINMENU, {cx - bw / 2, sy + 6 * (bh + gap), bw, bh}, "Main Menu");
        drawAllButtons();
    } else if (playOverlay_ == PlayOverlay::SaveDialog) {
        int mw = 480, mh = 250;
        int mx = cx - mw / 2, my = cy - mh / 2;
        canvas_.drawMinecraftPanel(mx, my, mw, mh, true);
        font_.drawTextCentered(canvas_, "SAVE MATCH", cx, my + 22, 3, gfx::Color::fromHex(0xFFFF55));
        font_.drawText(canvas_, "Enter save file name:", mx + 34, my + 74, 2, gfx::Color::fromHex(0xE0E0E0));

        gfx::Rect box{mx + 34, my + 104, mw - 68, 40};
        canvas_.fillRect(box.x, box.y, box.w, box.h, gfx::Color{20, 20, 26, 255});
        canvas_.drawRectOutline(box.x, box.y, box.w, box.h, 2, gfx::Color::fromHex(0xFFFF55));
        std::string shown = saveInput_;
        if (static_cast<int>(animTime_ * 2.5f) % 2 == 0) shown.push_back('_');
        font_.drawText(canvas_, shown, box.x + 12, box.y + 12, 2, gfx::Color::fromHex(0xFFFFFF));

        addButton(BTN_SAVE_CANCEL,  {mx + 34, my + 178, 190, 42}, "Cancel");
        addButton(BTN_SAVE_CONFIRM, {mx + mw - 34 - 190, my + 178, 190, 42}, "Save", !SaveManager::sanitizeSaveName(saveInput_).empty(), true);
        drawAllButtons();
    } else if (playOverlay_ == PlayOverlay::OverwriteConfirm) {
        int mw = 480, mh = 220;
        int mx = cx - mw / 2, my = cy - mh / 2;
        canvas_.drawMinecraftPanel(mx, my, mw, mh, true);
        font_.drawTextCentered(canvas_, "OVERWRITE SAVE?", cx, my + 24, 3, gfx::Color::fromHex(0xFFAA00));
        font_.drawTextCentered(canvas_, "Save \"" + pendingOverwriteName_ + "\" already exists.",
                               cx, my + 82, 2, gfx::Color::fromHex(0xEEEEEE));
        font_.drawTextCentered(canvas_, "Replace it with the current match?",
                               cx, my + 108, 2, gfx::Color::fromHex(0xCCCCCC));
        addButton(BTN_OVERWRITE_NO,  {mx + 44, my + 150, 175, 42}, "No");
        addButton(BTN_OVERWRITE_YES, {mx + mw - 44 - 175, my + 150, 175, 42}, "Yes, Overwrite");
        drawAllButtons();
    } else if (playOverlay_ == PlayOverlay::EndMatchPopup) {
        int mw = 520, mh = 390;
        int mx = cx - mw / 2, my = cy - mh / 2;
        canvas_.drawMinecraftPanel(mx, my, mw, mh, true);

        bool p1Won = (board_.result() == caro::MatchResult::P1Win);
        bool isDraw = (board_.result() == caro::MatchResult::Draw);

        std::string headline;
        gfx::Color headCol;
        int winItem = iconTrophy_;
        if (isDraw) {
            headline = "IT'S A DRAW!";
            headCol = gfx::Color::fromHex(0x55FFFF);
        } else if (p1Won) {
            headline = p1Name_ + " WINS!";
            headCol = gfx::Color::fromHex(0x55FF55);
            winItem = p1ItemIdx_;
        } else {
            headline = (mode_ == caro::GameMode::PvE ? "AI BOT" : p2Name_) + " WINS!";
            headCol = gfx::Color::fromHex(0xFFAA00);
            winItem = p2ItemIdx_;
        }

        headline = truncateFit(font_, headline, mw - 40, 3);
        font_.drawTextCentered(canvas_, headline, cx, my + 24, 3, headCol);
        font_.drawTextCentered(canvas_, endMatchReason_, cx, my + 60, 2, gfx::Color::fromHex(0xFFFFAA));

        // Bouncing winning marker sprite
        int wb = static_cast<int>(std::abs(std::sin(animTime_ * 4.5f)) * 10.0f);
        canvas_.blitNearestFull(catalog_.getImage(winItem), cx - 40, my + 96 - wb, 80, 80);

        // Series summary
        std::string stats = "Moves: " + std::to_string(board_.moveCount()) +
                            "   |   Time: " + formatClock(static_cast<int>(matchElapsed_));
        font_.drawTextCentered(canvas_, stats, cx, my + 190, 2, gfx::Color::fromHex(0xDDDDDD));

        std::string scoreStr = "Series  " + p1Name_ + " " + std::to_string(p1Wins_) +
                               " - " + std::to_string(p2Wins_) + " " +
                               (mode_ == caro::GameMode::PvE ? "AI" : p2Name_);
        scoreStr = truncateFit(font_, scoreStr, mw - 36, 2);
        font_.drawTextCentered(canvas_, scoreStr, cx, my + 218, 2, gfx::Color::fromHex(0xFFFF55));

        int bw = 210, bh = 40;
        addButton(BTN_END_AGAIN,        {cx - bw - 10, my + 266, bw, bh}, "Play Again (Y)", true, true);
        addButton(BTN_END_INSPECT,      {cx + 10,      my + 266, bw, bh}, "Inspect Board");
        addButton(BTN_END_CHANGE_ITEMS, {cx - bw - 10, my + 318, bw, bh}, "Change Setup");
        addButton(BTN_END_MAINMENU,     {cx + 10,      my + 318, bw, bh}, "Main Menu");
        drawAllButtons();
    }
}

void GameApp::renderBookView(const std::vector<BookPage>& pages, int pageIndex, const std::string& backLabel) {
    // Render background.png behind the open book with a gentle atmospheric dark scrim
    // so the instructions appear written directly inside a Minecraft book over background.png!
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 100});

    int bookScale = (winH_ >= 900) ? 4 : 3;
    int bookW = BOOK_SRC_W * bookScale;
    int bookH = BOOK_SRC_H * bookScale;
    int bx = (winW_ - bookW) / 2;
    int by = (winH_ - bookH) / 2 - 26;

    // Soft book drop shadow
    canvas_.fillRect(bx + 10, by + 10, bookW, bookH, gfx::Color{0, 0, 0, 110});

    // Render cropped book.png cleanly on top of background.png
    canvas_.blitNearest(bookImg_, BOOK_SRC_X, BOOK_SRC_Y, BOOK_SRC_W, BOOK_SRC_H,
                        bx, by, bookW, bookH);

    int totalPages = std::max(1, static_cast<int>(pages.size()));
    int idx = std::clamp(pageIndex, 0, totalPages - 1);

    // Verified safe cream parchment margins (clears red binding stitches on left and page curl on right)
    int textLeft = bx + 18 * bookScale;
    int textRight = bx + 128 * bookScale;
    int textMaxW = textRight - textLeft;
    int textTop = by + 15 * bookScale;
    int textBottom = by + 162 * bookScale;

    int bodyScale = 2;
    int lineStep = font_.lineHeight(bodyScale) + (bookScale >= 4 ? 6 : 4);

    // Page counter in top-right (authentic Minecraft written book style, no drop shadow on parchment!)
    std::string pageLabel = "Page " + std::to_string(idx + 1) + " of " + std::to_string(totalPages);
    font_.drawTextRight(canvas_, pageLabel, textRight, textTop, 2, gfx::Color::fromHex(0x6E553A), false);

    if (!pages.empty()) {
        const auto& page = pages[idx];
        int curY = textTop + 26;

        // Optional small Minecraft item icon illuminating the book chapter header
        int titleX = textLeft;
        if (!page.iconItemFile.empty()) {
            int iconIdx = catalog_.findByFilename(page.iconItemFile, -1);
            if (iconIdx >= 0) {
                int isz = 24;
                canvas_.blitNearestFull(catalog_.getImage(iconIdx), textLeft, curY - 4, isz, isz);
                titleX += isz + 10;
            }
        }

        // Chapter title in deep crimson book ink (flat ink, zero drop shadow)
        font_.drawText(canvas_, page.title, titleX, curY, 2, gfx::Color::fromHex(0x7B1E1E), false);
        curY += 24;

        // Ink divider rule
        canvas_.fillRect(textLeft, curY, textMaxW, 2, gfx::Color::fromHex(0xB89F7D));
        curY += 12;

        // Render wrapped paragraphs inside parchment bounds
        for (const auto& para : page.paragraphs) {
            bool isHeading = (!para.empty() && para[0] == '>');
            gfx::Color inkCol = isHeading
                ? gfx::Color::fromHex(0x1B4D3E)
                : gfx::Color::fromHex(0x2B1B0E);

            auto lines = font_.wrapText(para, textMaxW, bodyScale);
            for (const auto& line : lines) {
                if (curY + font_.lineHeight(bodyScale) > textBottom) break;
                font_.drawText(canvas_, line, textLeft, curY, bodyScale, inkCol, false);
                curY += lineStep;
            }
            curY += 5;
        }
    }

    // Navigation buttons below the book using button.png / button_highlighted.png
    int navY = by + bookH + 18;
    int cx = winW_ / 2;
    addButton(BTN_BOOK_PREV, {cx - 245, navY, 150, 40}, "< Prev", idx > 0);
    addButton(BTN_BOOK_BACK, {cx - 80,  navY, 160, 40}, backLabel);
    addButton(BTN_BOOK_NEXT, {cx + 95,  navY, 150, 40}, "Next >", idx + 1 < totalPages);

    drawAllButtons();

    font_.drawTextCentered(canvas_, "Use Left/Right arrows or buttons to turn pages  |  ESC to close",
                           cx, navY + 50, 1, gfx::Color::fromHex(0xDDDDDD));
}

void GameApp::renderLoadGame() {
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 125});

    int pw = std::min(winW_ - 80, 860);
    int ph = std::min(winH_ - 60, 620);
    int px = (winW_ - pw) / 2;
    int py = (winH_ - ph) / 2;

    canvas_.drawMinecraftPanel(px, py, pw, ph, true);
    font_.drawTextCentered(canvas_, "LOAD SAVED MATCH", px + pw / 2, py + 20, 3, gfx::Color::fromHex(0xFFFF55));

    // Search + Sort bar
    int topY = py + 64;
    gfx::Rect searchRect{px + 24, topY, pw - 340, 36};
    canvas_.fillRect(searchRect.x, searchRect.y, searchRect.w, searchRect.h, gfx::Color{20, 20, 28, 255});
    canvas_.drawRectOutline(searchRect.x, searchRect.y, searchRect.w, searchRect.h, 2,
                            renamingSave_ ? gfx::Color::fromHex(0x666666) : gfx::Color::fromHex(0xFFFF55));
    if (loadSearch_.empty()) {
        font_.drawText(canvas_, "Type to filter saves...", searchRect.x + 12, searchRect.y + 10,
                       2, gfx::Color::fromHex(0x777777), false);
    } else {
        font_.drawText(canvas_, loadSearch_, searchRect.x + 12, searchRect.y + 10,
                       2, gfx::Color::fromHex(0xFFFFFF), false);
    }

    addButton(BTN_LOAD_CLEAR, {searchRect.x + searchRect.w + 10, topY, 96, 36}, "Clear");
    addButton(BTN_LOAD_SORT,  {searchRect.x + searchRect.w + 114, topY, 182, 36},
              loadNewestFirst_ ? "Sort: Newest" : "Sort: Oldest");

    // Filtered saves list
    std::vector<int> filtered;
    std::string q = toLowerCopy(loadSearch_);
    for (int i = 0; i < static_cast<int>(saves_.size()); ++i) {
        if (q.empty() || toLowerCopy(saves_[i].saveName).find(q) != std::string::npos ||
            toLowerCopy(saves_[i].p1Name).find(q) != std::string::npos ||
            toLowerCopy(saves_[i].p2Name).find(q) != std::string::npos) {
            filtered.push_back(i);
        }
    }

    const int perPage = 6;
    int totalPages = std::max(1, (static_cast<int>(filtered.size()) + perPage - 1) / perPage);
    loadPage_ = std::clamp(loadPage_, 0, totalPages - 1);

    int listY = topY + 50;
    int rowH = 58;
    int rowGap = 6;
    saveRowHits_.clear();

    if (filtered.empty()) {
        int emptyH = perPage * (rowH + rowGap);
        canvas_.fillRect(px + 24, listY, pw - 48, emptyH, gfx::Color{20, 20, 28, 190});
        font_.drawTextCentered(canvas_, "No saved games found.", px + pw / 2, listY + emptyH / 2 - 20,
                               2, gfx::Color::fromHex(0xAAAAAA));
        font_.drawTextCentered(canvas_, "Press 'L' during any match to save your progress!",
                               px + pw / 2, listY + emptyH / 2 + 12, 2, gfx::Color::fromHex(0x888888));
    } else {
        int start = loadPage_ * perPage;
        for (int k = 0; k < perPage && start + k < static_cast<int>(filtered.size()); ++k) {
            int realIdx = filtered[start + k];
            const auto& s = saves_[realIdx];
            gfx::Rect rr{px + 24, listY + k * (rowH + rowGap), pw - 48, rowH};
            saveRowHits_.push_back({rr, realIdx});

            bool sel = (realIdx == selectedSaveIdx_);
            bool hov = rr.contains(mouseX_, mouseY_);
            canvas_.fillRect(rr.x, rr.y, rr.w, rr.h,
                             sel ? gfx::Color{50, 74, 96, 240}
                                 : (hov ? gfx::Color{38, 42, 54, 230} : gfx::Color{24, 26, 34, 225}));
            canvas_.drawRectOutline(rr.x, rr.y, rr.w, rr.h, 2,
                                    sel ? gfx::Color::fromHex(0xFFFF55) : gfx::Color{70, 72, 86, 255});

            // Mini P1 & P2 item sprites
            int i1 = catalog_.findByFilename(s.p1ItemFile, 0);
            int i2 = catalog_.findByFilename(s.p2ItemFile, 1);
            canvas_.blitNearestFull(catalog_.getImage(i1), rr.x + 12, rr.y + 13, 32, 32);
            canvas_.blitNearestFull(catalog_.getImage(i2), rr.x + 50, rr.y + 13, 32, 32);

            font_.drawText(canvas_, s.saveName, rr.x + 96, rr.y + 10, 2, gfx::Color::fromHex(0xFFFFFF));
            std::string sub = s.p1Name + " vs " + s.p2Name + "  |  " +
                              (s.mode == caro::GameMode::PvE ? "PvE" : "PvP") +
                              "  |  " + std::to_string(s.boardSize) + "x" + std::to_string(s.boardSize) +
                              "  |  " + std::to_string(s.moveCount) + " moves";
            sub = truncateFit(font_, sub, rr.w - 310, 1);
            font_.drawText(canvas_, sub, rr.x + 96, rr.y + 34, 1, gfx::Color::fromHex(0xCCCCCC));

            font_.drawTextRight(canvas_, s.timestamp, rr.x + rr.w - 16, rr.y + 20, 2, gfx::Color::fromHex(0xAAAAAA));
        }
    }

    // Inline Rename bar or Action buttons
    int botY = py + ph - 108;
    if (renamingSave_ && selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size())) {
        font_.drawText(canvas_, "New name:", px + 24, botY + 10, 2, gfx::Color::fromHex(0xFFFF55));
        gfx::Rect rbox{px + 148, botY, pw - 410, 38};
        canvas_.fillRect(rbox.x, rbox.y, rbox.w, rbox.h, gfx::Color{18, 18, 24, 255});
        canvas_.drawRectOutline(rbox.x, rbox.y, rbox.w, rbox.h, 2, gfx::Color::fromHex(0x55FF55));
        std::string txt = renameInput_;
        if (static_cast<int>(animTime_ * 2.5f) % 2 == 0) txt.push_back('_');
        font_.drawText(canvas_, txt, rbox.x + 10, rbox.y + 10, 2, gfx::Color::fromHex(0xFFFFFF));
        addButton(BTN_LOAD_RENAME_OK,     {rbox.x + rbox.w + 10, botY, 110, 38}, "Confirm", true, true);
        addButton(BTN_LOAD_RENAME_CANCEL, {rbox.x + rbox.w + 128, botY, 110, 38}, "Cancel");
    } else {
        bool hasSel = (selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size()));
        addButton(BTN_LOAD_PLAY,   {px + 24,  botY, 210, 40}, "Load Match", hasSel, hasSel);
        addButton(BTN_LOAD_RENAME, {px + 248, botY, 170, 40}, "Rename", hasSel);
        addButton(BTN_LOAD_DELETE, {px + 432, botY, 170, 40}, "Delete", hasSel);
        addButton(BTN_LOAD_PREV,   {px + pw - 24 - 186, botY, 88, 40}, "<", loadPage_ > 0);
        addButton(BTN_LOAD_NEXT,   {px + pw - 24 - 88,  botY, 88, 40}, ">", loadPage_ + 1 < totalPages);
    }

    addButton(BTN_LOAD_BACK, {px + pw / 2 - 110, py + ph - 54, 220, 40}, "Back");
    drawAllButtons();
}

void GameApp::renderSettings() {
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 120});

    int pw = 680;
    int ph = 548;
    int px = (winW_ - pw) / 2;
    int py = (winH_ - ph) / 2;

    canvas_.drawMinecraftPanel(px, py, pw, ph, true);
    font_.drawTextCentered(canvas_, "SETTINGS", px + pw / 2, py + 20, 3, gfx::Color::fromHex(0xFFFF55));

    int bw = 560;
    int bh = 38;
    int bx = px + (pw - bw) / 2;
    int sy = py + 66;
    int gap = 10;

    addButton(BTN_SET_UISCALE, {bx, sy + 0 * (bh + gap), bw, bh}, formatUiScaleLabel());
    addButton(BTN_SET_ADV, {bx, sy + 1 * (bh + gap), bw, bh},
              std::string("Live Analysis: ") + (settings_.showAdvantageBar ? "ON (Shown)" : "OFF (Hidden)"));
    addButton(BTN_SET_SOUND, {bx, sy + 2 * (bh + gap), bw, bh},
              std::string("Sound Effects: ") + (settings_.soundEnabled ? "ON" : "OFF"));
    addButton(BTN_SET_UNDO, {bx, sy + 3 * (bh + gap), bw, bh},
              std::string("Allow Undo: ") + (settings_.undoAllowed ? "ON" : "OFF"));
    addButton(BTN_SET_RULE, {bx, sy + 4 * (bh + gap), bw, bh},
              std::string("Caro Rule: ") + (settings_.strictBlockedEnds ? "Strict (No Double-Block)" : "Standard 5-in-a-Row"));
    addButton(BTN_SET_COORDS, {bx, sy + 5 * (bh + gap), bw, bh},
              std::string("Board Coordinates: ") + (settings_.showCoordinates ? "ON" : "OFF"));

    int halfW = (bw - 14) / 2;
    int itemY = sy + 6 * (bh + gap) + 4;
    addButton(BTN_SET_P1_ITEM, {bx, itemY, halfW, bh}, "Default P1 Item");
    addButton(BTN_SET_P2_ITEM, {bx + halfW + 14, itemY, halfW, bh}, "Default P2 Item");

    // Draw mini default item previews inside the button edges
    int i1 = catalog_.findByFilename(settings_.defaultP1Item, 0);
    int i2 = catalog_.findByFilename(settings_.defaultP2Item, 1);

    font_.drawTextCentered(canvas_, "Hide Live Analysis to keep matches unpredictable without advantage hints.",
                           px + pw / 2, itemY + bh + 12, 1, gfx::Color::fromHex(0xBBBBBB));

    addButton(BTN_SET_BACK, {px + (pw - 220) / 2, py + ph - 58, 220, 40}, "Done");
    drawAllButtons();

    canvas_.blitNearestFull(catalog_.getImage(i1), bx + 10, itemY + 5, 28, 28);
    canvas_.blitNearestFull(catalog_.getImage(i2), bx + halfW + 24, itemY + 5, 28, 28);
}

void GameApp::renderExitConfirm() {
    canvas_.fillRect(0, 0, winW_, winH_, gfx::Color{0, 0, 0, 145});

    int mw = 460, mh = 210;
    int mx = (winW_ - mw) / 2;
    int my = (winH_ - mh) / 2;
    canvas_.drawMinecraftPanel(mx, my, mw, mh, true);

    font_.drawTextCentered(canvas_, "EXIT CARO CRAFT?", winW_ / 2, my + 28, 3, gfx::Color::fromHex(0xFFFF55));
    font_.drawTextCentered(canvas_, "Any unsaved match progress will be lost.",
                           winW_ / 2, my + 84, 2, gfx::Color::fromHex(0xDDDDDD));

    addButton(BTN_EXIT_NO,  {mx + 42, my + 136, 170, 42}, "Stay");
    addButton(BTN_EXIT_YES, {mx + mw - 42 - 170, my + 136, 170, 42}, "Exit Game");
    drawAllButtons();
}

void GameApp::onMouseMove(int mx, int my) {
    mouseX_ = mx;
    mouseY_ = my;
    usingKeyboardFocus_ = false;

    if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::None &&
        board_.result() == caro::MatchResult::Ongoing) {
        int r, c;
        if (screenToBoardCell(mx, my, r, c)) {
            cursorRow_ = r;
            cursorCol_ = c;
        }
    }
}

void GameApp::onMouseDown(int mx, int my) {
    mouseX_ = mx;
    mouseY_ = my;

    // 1. Check active buttons first
    for (const auto& b : buttons_) {
        if (b.enabled && b.rect.contains(mx, my)) {
            sound_.playClick();
            handleButtonClick(b.id);
            return;
        }
    }

    // 2. Screen-specific hit areas
    if (screen_ == Screen::MainMenu) {
        if (mainP1CardRect_.w > 0 && mainP1CardRect_.contains(mx, my)) {
            sound_.playClick();
            openItemPicker(1, Screen::MainMenu);
            return;
        }
        if (mainP2CardRect_.w > 0 && mainP2CardRect_.contains(mx, my)) {
            sound_.playClick();
            openItemPicker(2, Screen::MainMenu);
            return;
        }
    } else if (screen_ == Screen::NewGameSetup) {
        if (setupP1NameRect_.contains(mx, my)) {
            setupActiveField_ = 1;
            sound_.playClick();
        } else if (mode_ == caro::GameMode::PvP && setupP2NameRect_.contains(mx, my)) {
            setupActiveField_ = 2;
            sound_.playClick();
        } else if (setupP1SlotRect_.contains(mx, my)) {
            sound_.playClick();
            openItemPicker(1, Screen::NewGameSetup);
        } else if (setupP2SlotRect_.contains(mx, my)) {
            sound_.playClick();
            openItemPicker(2, Screen::NewGameSetup);
        } else {
            setupActiveField_ = 0;
        }
    } else if (screen_ == Screen::ItemPicker) {
        int oppIdx = (pickerTargetPlayer_ == 1) ? p2ItemIdx_
                   : (pickerTargetPlayer_ == 2) ? p1ItemIdx_
                   : (pickerTargetPlayer_ == 3) ? catalog_.findByFilename(settings_.defaultP2Item, 1)
                                                : catalog_.findByFilename(settings_.defaultP1Item, 0);
        for (const auto& [rect, itemIdx] : pickerSlotHits_) {
            if (rect.contains(mx, my)) {
                if (itemIdx == oppIdx) {
                    sound_.playInvalid();
                    showToast("That item is already used by the other player!", 1.8f);
                    return;
                }
                if (pickerTargetPlayer_ == 1) {
                    p1ItemIdx_ = itemIdx;
                    settings_.defaultP1Item = catalog_.entry(itemIdx).filename;
                } else if (pickerTargetPlayer_ == 2) {
                    p2ItemIdx_ = itemIdx;
                    settings_.defaultP2Item = catalog_.entry(itemIdx).filename;
                } else if (pickerTargetPlayer_ == 3) {
                    settings_.defaultP1Item = catalog_.entry(itemIdx).filename;
                    p1ItemIdx_ = itemIdx;
                } else if (pickerTargetPlayer_ == 4) {
                    settings_.defaultP2Item = catalog_.entry(itemIdx).filename;
                    p2ItemIdx_ = itemIdx;
                }
                saveManager_.saveSettings(settings_);
                sound_.playPlaceP1();
                showToast("Selected: " + catalog_.entry(itemIdx).displayName, 1.5f);
                goToScreen(pickerReturnScreen_);
                return;
            }
        }
    } else if (screen_ == Screen::LoadGame && !renamingSave_) {
        for (const auto& [rect, realIdx] : saveRowHits_) {
            if (rect.contains(mx, my)) {
                selectedSaveIdx_ = realIdx;
                sound_.playClick();
                return;
            }
        }
    } else if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::None) {
        // Check 4 armor quick slots on inventory12.png / inventory20.png
        BoardGeometry g = computeBoardGeometry();
        for (int i = 0; i < 4; ++i) {
            if (quickSlotRect(g, i).contains(mx, my)) {
                sound_.playClick();
                if (i == 0) {
                    returnFromBook_ = Screen::Playing;
                    bookPageIdx_ = 0;
                    goToScreen(Screen::HowToPlay);
                } else if (i == 1) {
                    handleUndo();
                } else if (i == 2) {
                    saveInput_ = p1Name_ + "_vs_" + (mode_ == caro::GameMode::PvE ? "AI" : p2Name_);
                    saveInput_ = SaveManager::sanitizeSaveName(saveInput_);
                    playOverlay_ = PlayOverlay::SaveDialog;
                } else if (i == 3) {
                    playOverlay_ = PlayOverlay::PauseMenu;
                }
                return;
            }
        }

        // Board cell placement click
        if (board_.result() == caro::MatchResult::Ongoing &&
            !(mode_ == caro::GameMode::PvE && board_.currentTurn() == 2)) {
            int r, c;
            if (screenToBoardCell(mx, my, r, c)) {
                applyPlaceMove(r, c);
            }
        }
    }
}

void GameApp::onMouseWheel(int delta) {
    if (screen_ == Screen::ItemPicker) {
        if (delta < 0) {
            int totalPages = std::max(1, (static_cast<int>(pickerFiltered_.size()) + 59) / 60);
            if (pickerPage_ + 1 < totalPages) {
                ++pickerPage_;
                sound_.playClick();
            }
        } else if (delta > 0 && pickerPage_ > 0) {
            --pickerPage_;
            sound_.playClick();
        }
    } else if (screen_ == Screen::HowToPlay || screen_ == Screen::About) {
        const auto& pages = (screen_ == Screen::HowToPlay) ? howToPlayPages_ : aboutPages_;
        if (delta < 0 && bookPageIdx_ + 1 < static_cast<int>(pages.size())) {
            ++bookPageIdx_;
            sound_.playPageTurn();
        } else if (delta > 0 && bookPageIdx_ > 0) {
            --bookPageIdx_;
            sound_.playPageTurn();
        }
    }
}

void GameApp::onKeyDown(WPARAM vk) {
    if (vk == VK_F11) {
        toggleFullscreen();
        return;
    }

    // Handle active text-input modals first
    if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::SaveDialog) {
        if (vk == VK_ESCAPE) {
            playOverlay_ = PlayOverlay::None;
            sound_.playClick();
        } else if (vk == VK_RETURN) {
            handleButtonClick(BTN_SAVE_CONFIRM);
        } else if (vk == VK_BACK && !saveInput_.empty()) {
            saveInput_.pop_back();
        }
        return;
    }

    if (screen_ == Screen::LoadGame && renamingSave_) {
        if (vk == VK_ESCAPE) {
            renamingSave_ = false;
            sound_.playClick();
        } else if (vk == VK_RETURN) {
            handleButtonClick(BTN_LOAD_RENAME_OK);
        } else if (vk == VK_BACK && !renameInput_.empty()) {
            renameInput_.pop_back();
        }
        return;
    }

    if (screen_ == Screen::ItemPicker) {
        if (vk == VK_ESCAPE) {
            sound_.playClick();
            goToScreen(pickerReturnScreen_);
        } else if (vk == VK_BACK && !pickerSearch_.empty()) {
            pickerSearch_.pop_back();
            pickerPage_ = 0;
            refreshItemPickerFilter();
        } else if (vk == VK_LEFT && pickerPage_ > 0) {
            --pickerPage_;
            sound_.playClick();
        } else if (vk == VK_RIGHT) {
            int totalPages = std::max(1, (static_cast<int>(pickerFiltered_.size()) + 59) / 60);
            if (pickerPage_ + 1 < totalPages) {
                ++pickerPage_;
                sound_.playClick();
            }
        }
        return;
    }

    if (screen_ == Screen::NewGameSetup && setupActiveField_ != 0) {
        if (vk == VK_ESCAPE || vk == VK_RETURN) {
            setupActiveField_ = 0;
        } else if (vk == VK_TAB) {
            setupActiveField_ = (mode_ == caro::GameMode::PvP && setupActiveField_ == 1) ? 2 : 1;
        } else if (vk == VK_BACK) {
            std::string& target = (setupActiveField_ == 1) ? p1Name_ : p2Name_;
            if (!target.empty()) target.pop_back();
        }
        return;
    }

    if (screen_ == Screen::LoadGame && !renamingSave_) {
        if (vk == VK_BACK && !loadSearch_.empty()) {
            loadSearch_.pop_back();
            loadPage_ = 0;
            return;
        }
        if (vk == VK_ESCAPE) {
            sound_.playClick();
            goToScreen(returnFromLoad_);
            return;
        }
    }

    if (screen_ == Screen::HowToPlay || screen_ == Screen::About) {
        const auto& pages = (screen_ == Screen::HowToPlay) ? howToPlayPages_ : aboutPages_;
        if (vk == VK_ESCAPE) {
            sound_.playClick();
            goToScreen(returnFromBook_);
        } else if ((vk == VK_LEFT || vk == 'A') && bookPageIdx_ > 0) {
            --bookPageIdx_;
            sound_.playPageTurn();
        } else if ((vk == VK_RIGHT || vk == 'D') && bookPageIdx_ + 1 < static_cast<int>(pages.size())) {
            ++bookPageIdx_;
            sound_.playPageTurn();
        }
        return;
    }

    if (screen_ == Screen::Playing) {
        if (playOverlay_ == PlayOverlay::PauseMenu) {
            if (vk == VK_ESCAPE) {
                playOverlay_ = PlayOverlay::None;
                sound_.playClick();
                return;
            }
            // Fall through to generic menu Up/Down/Enter navigation for Pause buttons
        } else if (playOverlay_ == PlayOverlay::OverwriteConfirm) {
            if (vk == VK_ESCAPE) {
                playOverlay_ = PlayOverlay::SaveDialog;
                sound_.playClick();
                return;
            }
        } else if (playOverlay_ == PlayOverlay::EndMatchPopup) {
            if (vk == 'Y') {
                sound_.playClick();
                startNewMatch(false);
                return;
            } else if (vk == VK_ESCAPE) {
                playOverlay_ = PlayOverlay::None;
                inspectingEndBoard_ = true;
                return;
            }
        }

        if (playOverlay_ != PlayOverlay::None) {
            if (!buttons_.empty()) {
                if (vk == VK_UP || vk == 'W') {
                    usingKeyboardFocus_ = true;
                    focusedBtnIdx_ = (focusedBtnIdx_ - 1 + static_cast<int>(buttons_.size())) % static_cast<int>(buttons_.size());
                    sound_.playClick();
                } else if (vk == VK_DOWN || vk == 'S') {
                    usingKeyboardFocus_ = true;
                    focusedBtnIdx_ = (focusedBtnIdx_ + 1) % static_cast<int>(buttons_.size());
                    sound_.playClick();
                } else if (vk == VK_RETURN && usingKeyboardFocus_ &&
                           focusedBtnIdx_ >= 0 && focusedBtnIdx_ < static_cast<int>(buttons_.size())) {
                    if (buttons_[focusedBtnIdx_].enabled) {
                        sound_.playClick();
                        handleButtonClick(buttons_[focusedBtnIdx_].id);
                    }
                }
            }
            return;
        }

        // Live board keyboard controls (matching DoAnCaro.pdf: WASD/Arrows, Enter/Space, L, T, U, H, ESC!)
        if (vk == VK_ESCAPE) {
            sound_.playClick();
            playOverlay_ = PlayOverlay::PauseMenu;
            return;
        }
        if (vk == 'H') {
            sound_.playClick();
            returnFromBook_ = Screen::Playing;
            bookPageIdx_ = 0;
            goToScreen(Screen::HowToPlay);
            return;
        }
        if (vk == 'U') {
            handleUndo();
            return;
        }
        if (vk == 'L') {
            sound_.playClick();
            saveInput_ = SaveManager::sanitizeSaveName(
                p1Name_ + "_vs_" + (mode_ == caro::GameMode::PvE ? "AI" : p2Name_));
            playOverlay_ = PlayOverlay::SaveDialog;
            return;
        }
        if (vk == 'T') {
            sound_.playClick();
            refreshSavesList();
            returnFromLoad_ = Screen::Playing;
            goToScreen(Screen::LoadGame);
            return;
        }
        if (vk == 'Y' && board_.result() != caro::MatchResult::Ongoing) {
            sound_.playClick();
            startNewMatch(false);
            return;
        }

        if (board_.result() == caro::MatchResult::Ongoing &&
            !(mode_ == caro::GameMode::PvE && board_.currentTurn() == 2)) {
            int sz = board_.size();
            if (vk == 'W' || vk == VK_UP) {
                if (cursorRow_ > 0) --cursorRow_;
            } else if (vk == 'S' || vk == VK_DOWN) {
                if (cursorRow_ + 1 < sz) ++cursorRow_;
            } else if (vk == 'A' || vk == VK_LEFT) {
                if (cursorCol_ > 0) --cursorCol_;
            } else if (vk == 'D' || vk == VK_RIGHT) {
                if (cursorCol_ + 1 < sz) ++cursorCol_;
            } else if (vk == VK_RETURN || vk == VK_SPACE) {
                applyPlaceMove(cursorRow_, cursorCol_);
            }
        }
        return;
    }

    // Generic menu keyboard navigation (Up/Down/W/S + Enter + ESC)
    if (vk == VK_ESCAPE) {
        sound_.playClick();
        if (screen_ == Screen::MainMenu) {
            returnFromExit_ = Screen::MainMenu;
            goToScreen(Screen::ExitConfirm);
        } else if (screen_ == Screen::Settings) {
            goToScreen(returnFromSettings_);
        } else if (screen_ == Screen::ExitConfirm) {
            goToScreen(returnFromExit_);
        } else {
            goToScreen(Screen::MainMenu);
        }
        return;
    }

    if (!buttons_.empty()) {
        if (vk == VK_UP || vk == 'W') {
            usingKeyboardFocus_ = true;
            focusedBtnIdx_ = (focusedBtnIdx_ - 1 + static_cast<int>(buttons_.size())) % static_cast<int>(buttons_.size());
            sound_.playClick();
        } else if (vk == VK_DOWN || vk == 'S') {
            usingKeyboardFocus_ = true;
            focusedBtnIdx_ = (focusedBtnIdx_ + 1) % static_cast<int>(buttons_.size());
            sound_.playClick();
        } else if (vk == VK_RETURN && usingKeyboardFocus_ &&
                   focusedBtnIdx_ >= 0 && focusedBtnIdx_ < static_cast<int>(buttons_.size())) {
            if (buttons_[focusedBtnIdx_].enabled) {
                sound_.playClick();
                handleButtonClick(buttons_[focusedBtnIdx_].id);
            }
        }
    }
}

void GameApp::onChar(wchar_t ch) {
    if (ch < 32 || ch > 126) return;
    char c = static_cast<char>(ch);

    if (screen_ == Screen::ItemPicker) {
        if (pickerSearch_.size() < 24) {
            pickerSearch_.push_back(c);
            pickerPage_ = 0;
            refreshItemPickerFilter();
        }
        return;
    }

    if (screen_ == Screen::NewGameSetup && setupActiveField_ != 0) {
        std::string& target = (setupActiveField_ == 1) ? p1Name_ : p2Name_;
        if ((std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-') &&
            target.size() < 14) {
            target.push_back(c);
        }
        return;
    }

    if (screen_ == Screen::Playing && playOverlay_ == PlayOverlay::SaveDialog) {
        if ((std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-') &&
            saveInput_.size() < 24) {
            saveInput_.push_back(c);
        }
        return;
    }

    if (screen_ == Screen::LoadGame) {
        if (renamingSave_) {
            if ((std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-') &&
                renameInput_.size() < 24) {
                renameInput_.push_back(c);
            }
        } else if (loadSearch_.size() < 20) {
            loadSearch_.push_back(c);
            loadPage_ = 0;
        }
        return;
    }
}

void GameApp::executeSaveGame(const std::string& saveName) {
    std::string clean = SaveManager::sanitizeSaveName(saveName);
    if (clean.empty()) {
        showToast("Please enter a valid save name.", 1.8f);
        return;
    }

    SaveData data;
    data.saveName = clean;
    data.timestamp = SaveManager::currentTimestampString();
    data.boardSize = board_.size();
    data.mode = mode_;
    data.difficulty = difficulty_;
    data.rushMode = rushMode_;
    data.strictBlockedEnds = settings_.strictBlockedEnds;
    data.elapsedSeconds = static_cast<int>(matchElapsed_);
    data.turnTimeLeft = static_cast<int>(std::ceil(turnTimeLeft_));
    data.p1Name = p1Name_;
    data.p2Name = (mode_ == caro::GameMode::PvE ? "AI Bot" : p2Name_);
    data.p1ItemFile = catalog_.entry(p1ItemIdx_).filename;
    data.p2ItemFile = catalog_.entry(p2ItemIdx_).filename;
    data.p1Wins = p1Wins_;
    data.p2Wins = p2Wins_;
    data.draws = draws_;
    data.currentTurn = board_.currentTurn();
    data.moves = board_.history();

    if (saveManager_.saveGame(data)) {
        playOverlay_ = PlayOverlay::None;
        refreshSavesList();
        showToast("Saved match \"" + clean + "\"!", 2.2f);
    } else {
        showToast("Failed to save file!", 2.2f);
    }
}

void GameApp::loadSelectedSave(const std::string& saveName) {
    SaveData data;
    if (!saveManager_.loadGame(saveName, data)) {
        showToast("Could not load save file!", 2.0f);
        return;
    }

    stopAIThread();
    selectedBoardSize_ = (data.boardSize == caro::LARGE_BOARD_SIZE) ? caro::LARGE_BOARD_SIZE : caro::DEFAULT_BOARD_SIZE;
    mode_ = data.mode;
    difficulty_ = data.difficulty;
    rushMode_ = data.rushMode;
    settings_.strictBlockedEnds = data.strictBlockedEnds;
    matchElapsed_ = static_cast<float>(data.elapsedSeconds);
    turnTimeLeft_ = static_cast<float>(data.turnTimeLeft);
    p1Name_ = data.p1Name;
    p2Name_ = data.p2Name;
    p1ItemIdx_ = catalog_.findByFilename(data.p1ItemFile, 0);
    p2ItemIdx_ = catalog_.findByFilename(data.p2ItemFile, 1);
    if (p1ItemIdx_ == p2ItemIdx_ && catalog_.count() > 1) {
        p2ItemIdx_ = (p1ItemIdx_ + 1) % catalog_.count();
    }
    catalog_.getImage(p1ItemIdx_);
    catalog_.getImage(p2ItemIdx_);

    p1Wins_ = data.p1Wins;
    p2Wins_ = data.p2Wins;
    draws_ = data.draws;

    caro::BoardGrid grid{};
    for (const auto& m : data.moves) {
        if (m.row >= 0 && m.row < selectedBoardSize_ && m.col >= 0 && m.col < selectedBoardSize_) {
            grid[m.row][m.col] = m.player;
        }
    }
    board_.loadState(selectedBoardSize_, grid, data.currentTurn, data.moves, settings_.strictBlockedEnds);
    advantageScore_ = caro::CaroAI::evaluateAdvantage(board_, settings_.strictBlockedEnds);

    if (!data.moves.empty()) {
        cursorRow_ = data.moves.back().row;
        cursorCol_ = data.moves.back().col;
    } else {
        cursorRow_ = (selectedBoardSize_ - 1) / 2;
        cursorCol_ = (selectedBoardSize_ - 1) / 2;
    }

    playOverlay_ = PlayOverlay::None;
    inspectingEndBoard_ = (board_.result() != caro::MatchResult::Ongoing);
    matchScoreRecorded_ = (board_.result() != caro::MatchResult::Ongoing);
    endMatchReason_ = "Loaded Match";
    particles_.clear();
    goToScreen(Screen::Playing);
    showToast("Loaded \"" + data.saveName + "\"!", 2.0f);
    triggerAIMoveIfNeeded();
}

void GameApp::handleButtonClick(int id) {
    static std::mt19937 rng(std::random_device{}());

    auto pickRandomFor = [&](int& targetIdx, int avoidIdx) {
        if (catalog_.count() <= 1) return;
        std::uniform_int_distribution<int> dist(0, catalog_.count() - 1);
        for (int tries = 0; tries < 40; ++tries) {
            int cand = dist(rng);
            if (cand != avoidIdx) {
                targetIdx = cand;
                catalog_.getImage(targetIdx);
                return;
            }
        }
    };

    // Main Menu
    if (id == BTN_MAIN_NEW) {
        goToScreen(Screen::NewGameSetup);
    } else if (id == BTN_MAIN_LOAD) {
        refreshSavesList();
        loadSearch_.clear();
        loadPage_ = 0;
        returnFromLoad_ = Screen::MainMenu;
        goToScreen(Screen::LoadGame);
    } else if (id == BTN_MAIN_GUIDE) {
        returnFromBook_ = Screen::MainMenu;
        bookPageIdx_ = 0;
        sound_.playPageTurn();
        goToScreen(Screen::HowToPlay);
    } else if (id == BTN_MAIN_SETTINGS) {
        returnFromSettings_ = Screen::MainMenu;
        goToScreen(Screen::Settings);
    } else if (id == BTN_MAIN_ABOUT) {
        returnFromBook_ = Screen::MainMenu;
        bookPageIdx_ = 0;
        sound_.playPageTurn();
        goToScreen(Screen::About);
    } else if (id == BTN_MAIN_EXIT) {
        returnFromExit_ = Screen::MainMenu;
        goToScreen(Screen::ExitConfirm);
    }
    // New Game Setup
    else if (id == BTN_SETUP_PVP) {
        mode_ = caro::GameMode::PvP;
    } else if (id == BTN_SETUP_PVE) {
        mode_ = caro::GameMode::PvE;
        if (setupActiveField_ == 2) setupActiveField_ = 0;
    } else if (id == BTN_SETUP_SIZE12) {
        selectedBoardSize_ = caro::DEFAULT_BOARD_SIZE;
    } else if (id == BTN_SETUP_SIZE20) {
        selectedBoardSize_ = caro::LARGE_BOARD_SIZE;
    } else if (id == BTN_SETUP_EASY) {
        difficulty_ = caro::AIDifficulty::Easy;
    } else if (id == BTN_SETUP_NORMAL) {
        difficulty_ = caro::AIDifficulty::Normal;
    } else if (id == BTN_SETUP_HARD) {
        difficulty_ = caro::AIDifficulty::Hard;
    } else if (id == BTN_SETUP_CLASSIC) {
        rushMode_ = false;
    } else if (id == BTN_SETUP_RUSH) {
        rushMode_ = true;
    } else if (id == BTN_SETUP_P1_ITEM) {
        openItemPicker(1, Screen::NewGameSetup);
    } else if (id == BTN_SETUP_P2_ITEM) {
        openItemPicker(2, Screen::NewGameSetup);
    } else if (id == BTN_SETUP_P1_RAND) {
        pickRandomFor(p1ItemIdx_, p2ItemIdx_);
        settings_.defaultP1Item = catalog_.entry(p1ItemIdx_).filename;
        saveManager_.saveSettings(settings_);
        showToast("P1 Item: " + catalog_.entry(p1ItemIdx_).displayName, 1.4f);
    } else if (id == BTN_SETUP_P2_RAND) {
        pickRandomFor(p2ItemIdx_, p1ItemIdx_);
        settings_.defaultP2Item = catalog_.entry(p2ItemIdx_).filename;
        saveManager_.saveSettings(settings_);
        showToast("P2 Item: " + catalog_.entry(p2ItemIdx_).displayName, 1.4f);
    } else if (id == BTN_SETUP_SWAP) {
        std::swap(p1ItemIdx_, p2ItemIdx_);
        settings_.defaultP1Item = catalog_.entry(p1ItemIdx_).filename;
        settings_.defaultP2Item = catalog_.entry(p2ItemIdx_).filename;
        saveManager_.saveSettings(settings_);
        showToast("Swapped player items!", 1.3f);
    } else if (id == BTN_SETUP_START) {
        settings_.defaultP1Name = p1Name_.empty() ? "Player 1" : p1Name_;
        if (mode_ == caro::GameMode::PvP && !p2Name_.empty()) {
            settings_.defaultP2Name = p2Name_;
        }
        saveManager_.saveSettings(settings_);
        startNewMatch(true);
    } else if (id == BTN_SETUP_BACK) {
        goToScreen(Screen::MainMenu);
    }
    // Item Picker
    else if (id >= BTN_PICK_CAT_BASE && id < BTN_PICK_CAT_BASE + 6) {
        pickerCategory_ = static_cast<ItemCategory>(id - BTN_PICK_CAT_BASE);
        pickerPage_ = 0;
        refreshItemPickerFilter();
    } else if (id == BTN_PICK_CLEAR_SEARCH) {
        pickerSearch_.clear();
        pickerPage_ = 0;
        refreshItemPickerFilter();
    } else if (id == BTN_PICK_RANDOM) {
        int oppIdx = (pickerTargetPlayer_ == 1 || pickerTargetPlayer_ == 3) ? p2ItemIdx_ : p1ItemIdx_;
        if (!pickerFiltered_.empty()) {
            std::uniform_int_distribution<size_t> d(0, pickerFiltered_.size() - 1);
            int chosen = pickerFiltered_[d(rng)];
            for (int tries = 0; tries < 25 && chosen == oppIdx; ++tries) {
                chosen = pickerFiltered_[d(rng)];
            }
            if (chosen != oppIdx) {
                if (pickerTargetPlayer_ == 1 || pickerTargetPlayer_ == 3) {
                    p1ItemIdx_ = chosen;
                    settings_.defaultP1Item = catalog_.entry(chosen).filename;
                } else {
                    p2ItemIdx_ = chosen;
                    settings_.defaultP2Item = catalog_.entry(chosen).filename;
                }
                saveManager_.saveSettings(settings_);
                showToast("Randomly picked: " + catalog_.entry(chosen).displayName, 1.5f);
                goToScreen(pickerReturnScreen_);
            }
        }
    } else if (id == BTN_PICK_PREV && pickerPage_ > 0) {
        --pickerPage_;
    } else if (id == BTN_PICK_NEXT) {
        int totalPages = std::max(1, (static_cast<int>(pickerFiltered_.size()) + 59) / 60);
        if (pickerPage_ + 1 < totalPages) ++pickerPage_;
    } else if (id == BTN_PICK_BACK) {
        goToScreen(pickerReturnScreen_);
    }
    // Playing HUD
    else if (id == BTN_PLAY_UNDO) {
        handleUndo();
    } else if (id == BTN_PLAY_SAVE || id == BTN_PAUSE_SAVE) {
        saveInput_ = SaveManager::sanitizeSaveName(
            p1Name_ + "_vs_" + (mode_ == caro::GameMode::PvE ? "AI" : p2Name_));
        playOverlay_ = PlayOverlay::SaveDialog;
    } else if (id == BTN_PLAY_LOAD || id == BTN_PAUSE_LOAD) {
        refreshSavesList();
        loadSearch_.clear();
        loadPage_ = 0;
        returnFromLoad_ = Screen::Playing;
        playOverlay_ = PlayOverlay::None;
        goToScreen(Screen::LoadGame);
    } else if (id == BTN_PLAY_GUIDE || id == BTN_PAUSE_GUIDE) {
        returnFromBook_ = Screen::Playing;
        bookPageIdx_ = 0;
        playOverlay_ = PlayOverlay::None;
        sound_.playPageTurn();
        goToScreen(Screen::HowToPlay);
    } else if (id == BTN_PLAY_PAUSE) {
        playOverlay_ = PlayOverlay::PauseMenu;
    } else if (id == BTN_PLAY_SHOW_RESULT) {
        inspectingEndBoard_ = false;
        playOverlay_ = PlayOverlay::EndMatchPopup;
    }
    // Pause overlay
    else if (id == BTN_PAUSE_RESUME) {
        playOverlay_ = PlayOverlay::None;
    } else if (id == BTN_PAUSE_SETTINGS) {
        returnFromSettings_ = Screen::Playing;
        playOverlay_ = PlayOverlay::None;
        goToScreen(Screen::Settings);
    } else if (id == BTN_PAUSE_RESTART) {
        startNewMatch(false);
    } else if (id == BTN_PAUSE_MAINMENU || id == BTN_END_MAINMENU) {
        stopAIThread();
        playOverlay_ = PlayOverlay::None;
        goToScreen(Screen::MainMenu);
    }
    // Save dialog & overwrite
    else if (id == BTN_SAVE_CANCEL) {
        playOverlay_ = PlayOverlay::None;
    } else if (id == BTN_SAVE_CONFIRM) {
        std::string clean = SaveManager::sanitizeSaveName(saveInput_);
        if (clean.empty()) {
            sound_.playInvalid();
            showToast("Please enter a save name!", 1.5f);
        } else if (saveManager_.saveExists(clean)) {
            pendingOverwriteName_ = clean;
            playOverlay_ = PlayOverlay::OverwriteConfirm;
        } else {
            executeSaveGame(clean);
        }
    } else if (id == BTN_OVERWRITE_NO) {
        playOverlay_ = PlayOverlay::SaveDialog;
    } else if (id == BTN_OVERWRITE_YES) {
        executeSaveGame(pendingOverwriteName_);
    }
    // End match popup
    else if (id == BTN_END_AGAIN) {
        startNewMatch(false);
    } else if (id == BTN_END_INSPECT) {
        inspectingEndBoard_ = true;
        playOverlay_ = PlayOverlay::None;
    } else if (id == BTN_END_CHANGE_ITEMS) {
        stopAIThread();
        playOverlay_ = PlayOverlay::None;
        goToScreen(Screen::NewGameSetup);
    }
    // Book (How to Play & About)
    else if (id == BTN_BOOK_PREV && bookPageIdx_ > 0) {
        --bookPageIdx_;
        sound_.playPageTurn();
    } else if (id == BTN_BOOK_NEXT) {
        const auto& pages = (screen_ == Screen::HowToPlay) ? howToPlayPages_ : aboutPages_;
        if (bookPageIdx_ + 1 < static_cast<int>(pages.size())) {
            ++bookPageIdx_;
            sound_.playPageTurn();
        }
    } else if (id == BTN_BOOK_BACK) {
        goToScreen(returnFromBook_);
    }
    // Load Game
    else if (id == BTN_LOAD_SORT) {
        loadNewestFirst_ = !loadNewestFirst_;
        refreshSavesList();
    } else if (id == BTN_LOAD_CLEAR) {
        loadSearch_.clear();
        loadPage_ = 0;
    } else if (id == BTN_LOAD_PLAY && selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size())) {
        loadSelectedSave(saves_[selectedSaveIdx_].saveName);
    } else if (id == BTN_LOAD_RENAME && selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size())) {
        renamingSave_ = true;
        renameInput_ = saves_[selectedSaveIdx_].saveName;
    } else if (id == BTN_LOAD_RENAME_CANCEL) {
        renamingSave_ = false;
    } else if (id == BTN_LOAD_RENAME_OK && selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size())) {
        std::string oldN = saves_[selectedSaveIdx_].saveName;
        std::string newN = SaveManager::sanitizeSaveName(renameInput_);
        if (saveManager_.renameSave(oldN, newN)) {
            renamingSave_ = false;
            refreshSavesList();
            showToast("Renamed to \"" + newN + "\"!", 1.8f);
        } else {
            sound_.playInvalid();
            showToast("Invalid or duplicate save name.", 1.8f);
        }
    } else if (id == BTN_LOAD_DELETE && selectedSaveIdx_ >= 0 && selectedSaveIdx_ < static_cast<int>(saves_.size())) {
        std::string name = saves_[selectedSaveIdx_].saveName;
        if (saveManager_.deleteSave(name)) {
            refreshSavesList();
            showToast("Deleted \"" + name + "\".", 1.8f);
        }
    } else if (id == BTN_LOAD_PREV && loadPage_ > 0) {
        --loadPage_;
    } else if (id == BTN_LOAD_NEXT) {
        ++loadPage_;
    } else if (id == BTN_LOAD_BACK) {
        goToScreen(returnFromLoad_);
    }
    // Settings
    else if (id == BTN_SET_UISCALE) {
        constexpr int cycle[] = {0, 100, 125, 150, 175, 200};
        int nextIdx = 0;
        for (int i = 0; i < 6; ++i) {
            if (cycle[i] == settings_.uiScalePercent) {
                nextIdx = (i + 1) % 6;
                break;
            }
        }
        settings_.uiScalePercent = cycle[nextIdx];
        saveManager_.saveSettings(settings_);
        adjustWindowForScaleIfNeeded();
        recomputeLogicalViewport();
        showToast(formatUiScaleLabel(), 1.6f);
    } else if (id == BTN_SET_SOUND) {
        settings_.soundEnabled = !settings_.soundEnabled;
        sound_.setEnabled(settings_.soundEnabled);
        saveManager_.saveSettings(settings_);
    } else if (id == BTN_SET_UNDO) {
        settings_.undoAllowed = !settings_.undoAllowed;
        saveManager_.saveSettings(settings_);
    } else if (id == BTN_SET_RULE) {
        settings_.strictBlockedEnds = !settings_.strictBlockedEnds;
        saveManager_.saveSettings(settings_);
    } else if (id == BTN_SET_COORDS) {
        settings_.showCoordinates = !settings_.showCoordinates;
        saveManager_.saveSettings(settings_);
    } else if (id == BTN_SET_ADV) {
        settings_.showAdvantageBar = !settings_.showAdvantageBar;
        if (settings_.showAdvantageBar) {
            advantageScore_ = caro::CaroAI::evaluateAdvantage(board_, settings_.strictBlockedEnds);
        }
        saveManager_.saveSettings(settings_);
        showToast(settings_.showAdvantageBar ? "Live Analysis: ON" : "Live Analysis: OFF (Hidden)", 1.6f);
    } else if (id == BTN_SET_P1_ITEM) {
        openItemPicker(3, Screen::Settings);
    } else if (id == BTN_SET_P2_ITEM) {
        openItemPicker(4, Screen::Settings);
    } else if (id == BTN_SET_BACK) {
        goToScreen(returnFromSettings_);
    }
    // Exit Confirm
    else if (id == BTN_EXIT_NO) {
        goToScreen(returnFromExit_);
    } else if (id == BTN_EXIT_YES) {
        running_ = false;
        if (hwnd_) DestroyWindow(hwnd_);
    }
}

bool GameApp::renderVerificationScreenshots(const std::wstring& outDir) {
    std::error_code ec;
    fs::create_directories(fs::path(outDir), ec);

    auto snap = [&](const std::wstring& fname) {
        render();
        return gfx::SaveBufferToPNG(canvas_.data(), canvas_.width(), canvas_.height(),
                                    (fs::path(outDir) / fname).wstring());
    };

    animTime_ = 1.2f;
    mouseX_ = -1;
    mouseY_ = -1;

    // Pick the longest item name in all of Minecraft (38 chars!) vs a very short item ("Apple")
    p1ItemIdx_ = catalog_.findByFilename("wayfinder_armor_trim_smithing_template.png", p1ItemIdx_);
    p2ItemIdx_ = catalog_.findByFilename("apple.png", p2ItemIdx_);

    // 1. Main Menu on 2K (2560x1600, Auto -> 200% = 1280x800 logical) with longest & shortest names
    settings_.uiScalePercent = 0;
    physW_ = 2560;
    physH_ = 1600;
    recomputeLogicalViewport();
    screen_ = Screen::MainMenu;
    mouseX_ = winW_ / 2;
    mouseY_ = 225;
    if (!snap(L"01_main_menu_2k_long_names.png")) return false;

    // 2. Main Menu at tightest logical viewport (1080x690, e.g. 200% on smaller window) with long names
    physW_ = 1080;
    physH_ = 690;
    settings_.uiScalePercent = 100;
    recomputeLogicalViewport();
    mouseX_ = -1;
    mouseY_ = -1;
    if (!snap(L"02_main_menu_tight_1080x690.png")) return false;

    // 3. New Game Setup showing Normal (12x12) vs Large (20x20) + long item name wrapping
    settings_.uiScalePercent = 0;
    physW_ = 2560;
    physH_ = 1600;
    recomputeLogicalViewport();
    screen_ = Screen::NewGameSetup;
    mode_ = caro::GameMode::PvE;
    selectedBoardSize_ = caro::LARGE_BOARD_SIZE;
    if (!snap(L"03_setup_20x20_long_names.png")) return false;

    // 4. Large 20x20 gameplay on 2K (Auto 200% -> 1280x800 logical) with corner markers A1 & T20
    p1ItemIdx_ = catalog_.findByFilename("diamond_sword.png", 0);
    p2ItemIdx_ = catalog_.findByFilename("golden_apple.png", 1);
    mode_ = caro::GameMode::PvP;
    selectedBoardSize_ = caro::LARGE_BOARD_SIZE;
    settings_.showAdvantageBar = false;
    startNewMatch(true);
    sound_.setEnabled(false);
    board_.placeMove(0, 0, false);    // A1
    board_.placeMove(19, 19, false);  // T20 (bottom-right hotbar corner!)
    board_.placeMove(9, 9, false);
    board_.placeMove(9, 10, false);
    board_.placeMove(10, 9, false);
    board_.placeMove(10, 10, false);
    board_.placeMove(11, 9, false);
    board_.placeMove(8, 10, false);
    cursorRow_ = 12;
    cursorCol_ = 9;
    matchElapsed_ = 128.0f;
    if (!snap(L"04_gameplay_20x20_2k_auto.png")) return false;

    // 5. Large 20x20 gameplay at tightest logical viewport (1080x690) to verify zero overlap
    physW_ = 1080;
    physH_ = 690;
    settings_.uiScalePercent = 100;
    recomputeLogicalViewport();
    if (!snap(L"05_gameplay_20x20_tight_1080x690.png")) return false;

    // 6. Normal 12x12 gameplay on 2K (Auto 200% -> 1280x800 logical) verifying inventory12.png
    physW_ = 2560;
    physH_ = 1600;
    settings_.uiScalePercent = 0;
    recomputeLogicalViewport();
    selectedBoardSize_ = caro::DEFAULT_BOARD_SIZE;
    startNewMatch(true);
    board_.placeMove(5, 5, false);
    board_.placeMove(5, 6, false);
    board_.placeMove(11, 11, false); // L12 corner
    cursorRow_ = 6;
    cursorCol_ = 5;
    if (!snap(L"06_gameplay_12x12_2k_auto.png")) return false;

    return true;
}

} // namespace game

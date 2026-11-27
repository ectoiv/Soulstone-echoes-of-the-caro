#pragma once

#include "core/BitmapFont.h"
#include "core/Renderer.h"
#include "core/Sound.h"
#include "game/CaroLogic.h"
#include "game/ItemCatalog.h"
#include "game/SaveManager.h"

#include <windows.h>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace game {

enum class Screen {
    MainMenu,
    NewGameSetup,
    ItemPicker,
    Playing,
    LoadGame,
    HowToPlay,
    Settings,
    About,
    ExitConfirm
};

enum class PlayOverlay {
    None,
    PauseMenu,
    SaveDialog,
    OverwriteConfirm,
    EndMatchPopup
};

struct Particle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float life = 0.0f;
    float maxLife = 1.0f;
    int size = 6;
    gfx::Color color;
};

struct ButtonWidget {
    int id = 0;
    gfx::Rect rect;
    std::string label;
    bool enabled = true;
    bool activeToggle = false;
};

struct BookPage {
    std::string title;
    std::string iconItemFile;
    std::vector<std::string> paragraphs;
};

class GameApp {
public:
    GameApp();
    ~GameApp();

    bool initialize(const std::wstring& assetDir);
    int run(HINSTANCE hInstance, int nCmdShow);

    // Renders key screens offscreen and exports PNGs for automated visual QA.
    bool renderVerificationScreenshots(const std::wstring& outDir);

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // Core lifecycle
    bool loadAssets();
    void updateBackgroundCache();
    void recomputeLogicalViewport();
    void adjustWindowForScaleIfNeeded();
    void physicalToLogical(int px, int py, int& lx, int& ly) const;
    float computeEffectiveScale(int physicalW, int physicalH) const;
    std::string formatUiScaleLabel() const;
    void toggleFullscreen();
    void update(float dt);
    void render();

    // Screen & navigation helpers
    void goToScreen(Screen next);
    void openItemPicker(int targetPlayer, Screen returnTo);
    void startNewMatch(bool resetSeriesScore);
    void triggerAIMoveIfNeeded();
    void stopAIThread();
    void applyPlaceMove(int row, int col);
    void handleUndo();
    void spawnVictoryParticles(bool isDraw);
    void showToast(const std::string& msg, float duration = 2.4f);

    // Layout helpers
    struct BoardGeometry {
        int x = 0;
        int y = 0;
        int w = 0;
        int h = 0;
        int texW = 230;
        int texH = 310;
        float scale = 2.0f;
    };
    BoardGeometry computeBoardGeometry() const;
    gfx::Rect texRectToScreen(const BoardGeometry& g, int tx, int ty, int tw, int th) const;
    gfx::Rect slotRectOnScreen(const BoardGeometry& g, int row, int col) const;
    bool screenToBoardCell(int mx, int my, int& outRow, int& outCol) const;
    gfx::Rect quickSlotRect(const BoardGeometry& g, int idx) const;

    // Input handlers
    void onMouseMove(int mx, int my);
    void onMouseDown(int mx, int my);
    void onMouseWheel(int delta);
    void onKeyDown(WPARAM vk);
    void onChar(wchar_t ch);

    // Button management per frame
    void beginButtons();
    void addButton(int id, const gfx::Rect& r, const std::string& label,
                   bool enabled = true, bool activeToggle = false);
    void drawAllButtons();
    void handleButtonClick(int id);

    // Per-screen rendering
    void renderMainMenu();
    void renderNewGameSetup();
    void renderItemPicker();
    void renderPlaying();
    void renderLoadGame();
    void renderBookView(const std::vector<BookPage>& pages, int pageIndex, const std::string& backLabel);
    void renderSettings();
    void renderExitConfirm();
    void renderToast();
    void renderParticles();
    void renderTooltip(const std::string& title, const std::string& subtitle, int mx, int my);

    // Per-screen button / click routing
    void buildHowToPlayPages();
    void buildAboutPages();
    void refreshItemPickerFilter();
    void refreshSavesList();
    void executeSaveGame(const std::string& saveName);
    void loadSelectedSave(const std::string& saveName);

    // Assets & subsystems
    std::wstring assetDir_;
    gfx::GdiPlusSession gdiSession_;
    gfx::Canvas canvas_;
    gfx::BitmapFont font_;
    audio::SoundEngine sound_;
    ItemCatalog catalog_;
    SaveManager saveManager_{L"."};

    gfx::Image bgRaw_;
    gfx::Image bgScaled_;
    gfx::Image btnNormal_;
    gfx::Image btnHighlight_;
    gfx::Image invBoard12_;
    gfx::Image invBoard20_;
    gfx::Image bookImg_;

    // Cached HUD utility item indices
    int iconBook_ = -1;
    int iconClock_ = -1;
    int iconSave_ = -1;
    int iconPause_ = -1;
    int iconTrophy_ = -1;

    // Win32 window state
    HWND hwnd_ = nullptr;
    bool isFullscreen_ = false;
    WINDOWPLACEMENT prevPlacement_{};
    DWORD prevStyle_ = 0;
    int physW_ = 1280;
    int physH_ = 780;
    int winW_ = 1280;
    int winH_ = 780;
    float effScale_ = 1.0f;
    int mouseX_ = -1;
    int mouseY_ = -1;
    bool running_ = true;

    // Animation & timing
    std::chrono::steady_clock::time_point lastFrameTime_;
    float animTime_ = 0.0f;
    float toastTimer_ = 0.0f;
    std::string toastMsg_;
    std::vector<Particle> particles_;

    // Game state & settings
    GameSettings settings_;
    Screen screen_ = Screen::MainMenu;
    Screen prevScreen_ = Screen::MainMenu;
    Screen returnFromBook_ = Screen::MainMenu;
    Screen returnFromSettings_ = Screen::MainMenu;
    Screen returnFromLoad_ = Screen::MainMenu;
    Screen returnFromExit_ = Screen::MainMenu;
    PlayOverlay playOverlay_ = PlayOverlay::None;

    // Match configuration & live session
    caro::GameMode mode_ = caro::GameMode::PvP;
    caro::AIDifficulty difficulty_ = caro::AIDifficulty::Normal;
    int selectedBoardSize_ = caro::DEFAULT_BOARD_SIZE; // 12 or 20
    bool rushMode_ = false;
    std::string p1Name_ = "Steve";
    std::string p2Name_ = "Alex";
    int p1ItemIdx_ = 0;
    int p2ItemIdx_ = 1;
    int p1Wins_ = 0;
    int p2Wins_ = 0;
    int draws_ = 0;

    caro::Board board_;
    int cursorRow_ = 5;
    int cursorCol_ = 5;
    float matchElapsed_ = 0.0f;
    float turnTimeLeft_ = 30.0f;
    float advantageScore_ = 0.0f;
    float endMatchDelay_ = 0.0f;
    bool inspectingEndBoard_ = false;
    bool matchScoreRecorded_ = false;
    std::string endMatchReason_;

    // Background AI worker
    std::thread aiThread_;
    std::atomic<bool> aiThinking_{false};
    std::atomic<bool> aiReady_{false};
    std::atomic<bool> aiCancel_{false};
    int aiResultRow_ = -1;
    int aiResultCol_ = -1;
    float aiVisualDelay_ = 0.0f;

    // Setup text editing state (0 = none, 1 = P1 name, 2 = P2 name)
    int setupActiveField_ = 0;
    gfx::Rect mainP1CardRect_{};
    gfx::Rect mainP2CardRect_{};
    gfx::Rect setupP1NameRect_{};
    gfx::Rect setupP2NameRect_{};
    gfx::Rect setupP1SlotRect_{};
    gfx::Rect setupP2SlotRect_{};

    // Item Picker state
    int pickerTargetPlayer_ = 1; // 1 = P1, 2 = P2, 3 = Default P1, 4 = Default P2
    Screen pickerReturnScreen_ = Screen::NewGameSetup;
    ItemCategory pickerCategory_ = ItemCategory::All;
    std::string pickerSearch_;
    std::vector<int> pickerFiltered_;
    int pickerPage_ = 0;
    int pickerHoverItem_ = -1;
    std::vector<std::pair<gfx::Rect, int>> pickerSlotHits_;

    // Book pages
    std::vector<BookPage> howToPlayPages_;
    std::vector<BookPage> aboutPages_;
    int bookPageIdx_ = 0;

    // Save / Load UI state
    std::vector<SaveSummary> saves_;
    std::string loadSearch_;
    bool loadNewestFirst_ = true;
    int loadPage_ = 0;
    int selectedSaveIdx_ = -1;
    bool renamingSave_ = false;
    std::string renameInput_;
    std::string saveInput_;
    std::string pendingOverwriteName_;
    std::vector<std::pair<gfx::Rect, int>> saveRowHits_;

    // Active buttons & keyboard focus
    std::vector<ButtonWidget> buttons_;
    int focusedBtnIdx_ = 0;
    bool usingKeyboardFocus_ = false;
    int hoveredQuickSlot_ = -1;
};

} // namespace game

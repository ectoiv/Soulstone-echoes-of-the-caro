#pragma once

#include "CaroLogic.h"
#include <cstdint>
#include <string>
#include <vector>

namespace game {

using caro::AIDifficulty;
using caro::DEFAULT_BOARD_SIZE;
using caro::GameMode;
using caro::LARGE_BOARD_SIZE;
using caro::MAX_BOARD_SIZE;
using caro::Move;

struct GameSettings {
    bool soundEnabled = true;
    bool undoAllowed = true;
    bool strictBlockedEnds = false;
    bool showCoordinates = true;
    bool showAdvantageBar = false; // Live Analysis (Momentum Bar & live leader icon); hidden by default to keep surprises
    int uiScalePercent = 0;        // 0 = Auto, or 100, 125, 150, 175, 200
    std::string defaultP1Name = "Steve";
    std::string defaultP2Name = "Alex";
    std::string defaultP1Item = "diamond_sword.png";
    std::string defaultP2Item = "golden_apple.png";
};

struct SaveData {
    std::string saveName;
    std::string timestamp;
    int boardSize = DEFAULT_BOARD_SIZE;
    GameMode mode = GameMode::PvP;
    AIDifficulty difficulty = AIDifficulty::Normal;
    bool rushMode = false;
    bool strictBlockedEnds = false;
    int elapsedSeconds = 0;
    int turnTimeLeft = 30;
    std::string p1Name = "Steve";
    std::string p2Name = "Alex";
    std::string p1ItemFile = "diamond_sword.png";
    std::string p2ItemFile = "golden_apple.png";
    int p1Wins = 0;
    int p2Wins = 0;
    int draws = 0;
    int currentTurn = 1;
    std::vector<Move> moves;
};

struct SaveSummary {
    std::string saveName;
    std::string timestamp;
    int boardSize = DEFAULT_BOARD_SIZE;
    GameMode mode = GameMode::PvP;
    AIDifficulty difficulty = AIDifficulty::Normal;
    std::string p1Name;
    std::string p2Name;
    std::string p1ItemFile;
    std::string p2ItemFile;
    int moveCount = 0;
    int64_t sortEpoch = 0;
};

class SaveManager {
public:
    explicit SaveManager(std::wstring baseDir);

    bool saveExists(const std::string& saveName) const;
    bool saveGame(const SaveData& data) const;
    bool loadGame(const std::string& saveName, SaveData& outData) const;
    bool deleteSave(const std::string& saveName) const;
    bool renameSave(const std::string& oldName, const std::string& newName) const;
    std::vector<SaveSummary> listSaves(bool newestFirst = true) const;

    void loadSettings(GameSettings& settings) const;
    void saveSettings(const GameSettings& settings) const;

    static std::string sanitizeSaveName(const std::string& raw);
    static std::string currentTimestampString();

private:
    std::wstring savesDir() const;
    std::wstring saveFilePath(const std::string& saveName) const;
    std::wstring settingsFilePath() const;

    std::wstring baseDir_;
};

} // namespace game

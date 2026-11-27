#include "SaveManager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace game {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::wstring utf8ToWide(const std::string& s) {
    std::wstring out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<wchar_t>(c));
    return out;
}

} // namespace

SaveManager::SaveManager(std::wstring baseDir) : baseDir_(std::move(baseDir)) {}

std::wstring SaveManager::savesDir() const {
    fs::path p(baseDir_);
    return (p / L"data" / L"saves").wstring();
}

std::wstring SaveManager::saveFilePath(const std::string& saveName) const {
    fs::path p(savesDir());
    return (p / (utf8ToWide(sanitizeSaveName(saveName)) + L".caro")).wstring();
}

std::wstring SaveManager::settingsFilePath() const {
    fs::path p(baseDir_);
    return (p / L"data" / L"settings.cfg").wstring();
}

std::string SaveManager::sanitizeSaveName(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char ch : raw) {
        if (std::isalnum(ch) || ch == '_' || ch == '-' || ch == ' ') {
            out.push_back(static_cast<char>(ch));
        }
    }
    out = trim(out);
    if (out.size() > 24) out.resize(24);
    return out;
}

std::string SaveManager::currentTimestampString() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M");
    return oss.str();
}

bool SaveManager::saveExists(const std::string& saveName) const {
    std::string clean = sanitizeSaveName(saveName);
    if (clean.empty()) return false;
    std::error_code ec;
    return fs::exists(fs::path(saveFilePath(clean)), ec);
}

bool SaveManager::saveGame(const SaveData& data) const {
    std::string clean = sanitizeSaveName(data.saveName);
    if (clean.empty()) return false;

    std::error_code ec;
    fs::create_directories(fs::path(savesDir()), ec);

    std::ofstream out(fs::path(saveFilePath(clean)), std::ios::trunc);
    if (!out.is_open()) return false;

    out << "VERSION=2\n";
    out << "NAME=" << clean << "\n";
    out << "TIMESTAMP=" << (data.timestamp.empty() ? currentTimestampString() : data.timestamp) << "\n";
    out << "BOARD_SIZE=" << (data.boardSize == LARGE_BOARD_SIZE ? LARGE_BOARD_SIZE : DEFAULT_BOARD_SIZE) << "\n";
    out << "MODE=" << static_cast<int>(data.mode) << "\n";
    out << "DIFFICULTY=" << static_cast<int>(data.difficulty) << "\n";
    out << "RUSH=" << (data.rushMode ? 1 : 0) << "\n";
    out << "STRICT=" << (data.strictBlockedEnds ? 1 : 0) << "\n";
    out << "ELAPSED=" << data.elapsedSeconds << "\n";
    out << "TURN_TIME=" << data.turnTimeLeft << "\n";
    out << "P1_NAME=" << data.p1Name << "\n";
    out << "P2_NAME=" << data.p2Name << "\n";
    out << "P1_ITEM=" << data.p1ItemFile << "\n";
    out << "P2_ITEM=" << data.p2ItemFile << "\n";
    out << "P1_WINS=" << data.p1Wins << "\n";
    out << "P2_WINS=" << data.p2Wins << "\n";
    out << "DRAWS=" << data.draws << "\n";
    out << "TURN=" << data.currentTurn << "\n";
    out << "MOVES_COUNT=" << data.moves.size() << "\n";
    for (const auto& m : data.moves) {
        out << "M=" << m.row << " " << m.col << " " << m.player << "\n";
    }
    return out.good();
}

bool SaveManager::loadGame(const std::string& saveName, SaveData& outData) const {
    std::string clean = sanitizeSaveName(saveName);
    if (clean.empty()) return false;

    std::ifstream in(fs::path(saveFilePath(clean)));
    if (!in.is_open()) return false;

    SaveData d;
    d.saveName = clean;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty()) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        try {
            if (key == "NAME") d.saveName = val;
            else if (key == "TIMESTAMP") d.timestamp = val;
            else if (key == "BOARD_SIZE") d.boardSize = (std::stoi(val) == LARGE_BOARD_SIZE) ? LARGE_BOARD_SIZE : DEFAULT_BOARD_SIZE;
            else if (key == "MODE") d.mode = (std::stoi(val) == 1) ? GameMode::PvE : GameMode::PvP;
            else if (key == "DIFFICULTY") {
                int v = std::stoi(val);
                d.difficulty = (v == 0) ? AIDifficulty::Easy : (v == 2 ? AIDifficulty::Hard : AIDifficulty::Normal);
            }
            else if (key == "RUSH") d.rushMode = (std::stoi(val) != 0);
            else if (key == "STRICT") d.strictBlockedEnds = (std::stoi(val) != 0);
            else if (key == "ELAPSED") d.elapsedSeconds = std::max(0, std::stoi(val));
            else if (key == "TURN_TIME") d.turnTimeLeft = std::clamp(std::stoi(val), 1, 300);
            else if (key == "P1_NAME") d.p1Name = val.empty() ? "Player 1" : val;
            else if (key == "P2_NAME") d.p2Name = val.empty() ? "Player 2" : val;
            else if (key == "P1_ITEM") d.p1ItemFile = val;
            else if (key == "P2_ITEM") d.p2ItemFile = val;
            else if (key == "P1_WINS") d.p1Wins = std::max(0, std::stoi(val));
            else if (key == "P2_WINS") d.p2Wins = std::max(0, std::stoi(val));
            else if (key == "DRAWS") d.draws = std::max(0, std::stoi(val));
            else if (key == "TURN") d.currentTurn = (std::stoi(val) == 2 ? 2 : 1);
            else if (key == "M") {
                std::istringstream iss(val);
                Move m{};
                if (iss >> m.row >> m.col >> m.player) {
                    if (m.row >= 0 && m.row < d.boardSize && m.col >= 0 && m.col < d.boardSize &&
                        (m.player == 1 || m.player == 2)) {
                        d.moves.push_back(m);
                    }
                }
            }
        } catch (...) {
            // Skip malformed field safely
        }
    }

    outData = std::move(d);
    return true;
}

bool SaveManager::deleteSave(const std::string& saveName) const {
    std::string clean = sanitizeSaveName(saveName);
    if (clean.empty()) return false;
    std::error_code ec;
    return fs::remove(fs::path(saveFilePath(clean)), ec);
}

bool SaveManager::renameSave(const std::string& oldName, const std::string& newName) const {
    std::string cleanOld = sanitizeSaveName(oldName);
    std::string cleanNew = sanitizeSaveName(newName);
    if (cleanOld.empty() || cleanNew.empty() || cleanOld == cleanNew) return false;
    if (saveExists(cleanNew)) return false;

    SaveData data;
    if (!loadGame(cleanOld, data)) return false;
    data.saveName = cleanNew;
    if (!saveGame(data)) return false;
    deleteSave(cleanOld);
    return true;
}

std::vector<SaveSummary> SaveManager::listSaves(bool newestFirst) const {
    std::vector<SaveSummary> list;
    std::error_code ec;
    fs::path dir(savesDir());
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return list;
    }

    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != L".caro") continue;

        std::string stem = entry.path().stem().string();
        SaveData data;
        if (!loadGame(stem, data)) continue;

        SaveSummary sum;
        sum.saveName = stem;
        sum.timestamp = data.timestamp;
        sum.boardSize = data.boardSize;
        sum.mode = data.mode;
        sum.difficulty = data.difficulty;
        sum.p1Name = data.p1Name;
        sum.p2Name = data.p2Name;
        sum.p1ItemFile = data.p1ItemFile;
        sum.p2ItemFile = data.p2ItemFile;
        sum.moveCount = static_cast<int>(data.moves.size());
        auto wt = entry.last_write_time(ec);
        sum.sortEpoch = wt.time_since_epoch().count();
        list.push_back(std::move(sum));
    }

    std::sort(list.begin(), list.end(), [newestFirst](const SaveSummary& a, const SaveSummary& b) {
        if (newestFirst) return a.sortEpoch > b.sortEpoch;
        return a.sortEpoch < b.sortEpoch;
    });
    return list;
}

void SaveManager::loadSettings(GameSettings& settings) const {
    std::ifstream in{fs::path{settingsFilePath()}};
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        try {
            if (key == "SOUND") settings.soundEnabled = (std::stoi(val) != 0);
            else if (key == "UNDO") settings.undoAllowed = (std::stoi(val) != 0);
            else if (key == "STRICT") settings.strictBlockedEnds = (std::stoi(val) != 0);
            else if (key == "COORDS") settings.showCoordinates = (std::stoi(val) != 0);
            else if (key == "ADVANTAGE") settings.showAdvantageBar = (std::stoi(val) != 0);
            else if (key == "UI_SCALE") {
                int s = std::stoi(val);
                if (s == 0 || s == 100 || s == 125 || s == 150 || s == 175 || s == 200) {
                    settings.uiScalePercent = s;
                }
            }
            else if (key == "P1_NAME" && !val.empty()) settings.defaultP1Name = val;
            else if (key == "P2_NAME" && !val.empty()) settings.defaultP2Name = val;
            else if (key == "P1_ITEM" && !val.empty()) settings.defaultP1Item = val;
            else if (key == "P2_ITEM" && !val.empty()) settings.defaultP2Item = val;
        } catch (...) {
        }
    }
}

void SaveManager::saveSettings(const GameSettings& settings) const {
    std::error_code ec;
    fs::path cfgPath(settingsFilePath());
    fs::create_directories(cfgPath.parent_path(), ec);
    std::ofstream out(cfgPath, std::ios::trunc);
    if (!out.is_open()) return;
    out << "SOUND=" << (settings.soundEnabled ? 1 : 0) << "\n";
    out << "UNDO=" << (settings.undoAllowed ? 1 : 0) << "\n";
    out << "STRICT=" << (settings.strictBlockedEnds ? 1 : 0) << "\n";
    out << "COORDS=" << (settings.showCoordinates ? 1 : 0) << "\n";
    out << "ADVANTAGE=" << (settings.showAdvantageBar ? 1 : 0) << "\n";
    out << "UI_SCALE=" << settings.uiScalePercent << "\n";
    out << "P1_NAME=" << settings.defaultP1Name << "\n";
    out << "P2_NAME=" << settings.defaultP2Name << "\n";
    out << "P1_ITEM=" << settings.defaultP1Item << "\n";
    out << "P2_ITEM=" << settings.defaultP2Item << "\n";
}

} // namespace game

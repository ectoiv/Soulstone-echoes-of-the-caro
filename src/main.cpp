#include "ui/GameApp.h"

#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {

std::wstring resolveAssetDirectory() {
    wchar_t exePathBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePathBuf, MAX_PATH);
    fs::path exeDir = fs::path(exePathBuf).parent_path();

    auto hasAssets = [](const fs::path& dir) {
        std::error_code ec;
        return fs::exists(dir / L"assets" / L"ui" / L"inventory12.png", ec) &&
               fs::exists(dir / L"assets" / L"ui" / L"inventory20.png", ec) &&
               fs::exists(dir / L"assets" / L"ui" / L"background.png", ec) &&
               fs::exists(dir / L"assets" / L"fonts" / L"ascii.png", ec);
    };

    if (hasAssets(exeDir)) return exeDir.wstring();
    fs::path cwd = fs::current_path();
    if (hasAssets(cwd)) return cwd.wstring();
    if (hasAssets(exeDir.parent_path())) return exeDir.parent_path().wstring();
    return cwd.wstring();
}

bool runSelfTests(const std::wstring& assetDir) {
    // 1. Standard 5-in-a-row win detection on 12x12 + Undo
    {
        caro::Board b(caro::DEFAULT_BOARD_SIZE);
        for (int i = 0; i < 5; ++i) {
            if (!b.placeMove(2 + i, 2 + i, false)) return false;
            if (i < 4) {
                if (!b.placeMove(0, i, false)) return false;
            }
        }
        if (b.result() != caro::MatchResult::P1Win || b.winningLine().size() != 5) {
            return false;
        }
        if (!b.undoLastMove() || b.result() != caro::MatchResult::Ongoing) {
            return false;
        }
    }

    // 2. Large 20x20 board win detection near far corner (T20) + AI block/win
    {
        caro::Board b(caro::LARGE_BOARD_SIZE);
        if (b.size() != 20 || b.maxMoves() != 400) return false;
        if (caro::Board::coordString(19, 19) != "T20") return false;
        // Place 4 P1 stones at (18,14)..(18,17); AI (P2) must block at (18,13) or (18,18)
        caro::BoardGrid grid{};
        for (int c = 14; c <= 17; ++c) grid[18][c] = 1;
        grid[10][10] = 2;
        grid[10][11] = 2;
        b.loadState(20, grid, 2, {}, false);
        auto [r, c] = caro::CaroAI::chooseMove(b, 2, caro::AIDifficulty::Hard, false);
        if (!(r == 18 && (c == 13 || c == 18))) return false;

        // Place 5 diagonal stones ending at (19,19) -> P1 win
        b.reset(20);
        for (int i = 0; i < 5; ++i) {
            if (!b.placeMove(15 + i, 15 + i, false)) return false;
            if (i < 4 && !b.placeMove(0, i, false)) return false;
        }
        if (b.result() != caro::MatchResult::P1Win || b.winningLine().size() != 5) return false;
    }

    // 3. Strict Caro Rule (both ends blocked by opponent does not win with exactly 5)
    {
        caro::Board b(caro::DEFAULT_BOARD_SIZE);
        caro::BoardGrid grid{};
        grid[5][1] = 2;
        for (int c = 2; c <= 6; ++c) grid[5][c] = 1;
        grid[5][7] = 2;
        b.loadState(12, grid, 2, {}, true);
        if (b.result() != caro::MatchResult::Ongoing) return false;
        b.recomputeResult(false);
        if (b.result() != caro::MatchResult::P1Win) return false;
    }

    // 4. AI immediate win & immediate block sanity checks on 12x12
    {
        caro::Board b(caro::DEFAULT_BOARD_SIZE);
        caro::BoardGrid grid{};
        for (int c = 3; c <= 6; ++c) grid[5][c] = 1;
        grid[4][4] = 2;
        grid[4][5] = 2;
        b.loadState(12, grid, 2, {}, false);
        auto [r, c] = caro::CaroAI::chooseMove(b, 2, caro::AIDifficulty::Hard, false);
        if (!(r == 5 && (c == 2 || c == 7))) return false;

        for (int col = 4; col <= 7; ++col) grid[8][col] = 2;
        b.loadState(12, grid, 2, {}, false);
        auto [wr, wc] = caro::CaroAI::chooseMove(b, 2, caro::AIDifficulty::Normal, false);
        if (!(wr == 8 && (wc == 3 || wc == 8))) return false;
    }

    // 5. ItemCatalog loads all 792 items & SaveManager round-trip for 20x20
    {
        ItemCatalog cat;
        if (!cat.scanDirectory((fs::path(assetDir) / L"assets" / L"items").wstring())) return false;
        if (cat.count() < 700) return false;
        auto swords = cat.filter(ItemCategory::All, "diamond_sword");
        if (swords.empty()) return false;

        game::SaveManager sm(assetDir);
        game::SaveData sd;
        sd.saveName = "__selftest_tmp__";
        sd.boardSize = 20;
        sd.p1Name = "Tester1";
        sd.p2Name = "Tester2";
        sd.p1ItemFile = "diamond_sword.png";
        sd.p2ItemFile = "golden_apple.png";
        sd.moves = {{10, 10, 1}, {10, 11, 2}, {19, 19, 1}};
        sd.currentTurn = 2;
        if (!sm.saveGame(sd)) return false;

        game::SaveData loaded;
        if (!sm.loadGame(sd.saveName, loaded)) return false;
        sm.deleteSave(sd.saveName);
        if (loaded.boardSize != 20 || loaded.p1Name != "Tester1" ||
            loaded.moves.size() != 3 || loaded.moves[2].row != 19 ||
            loaded.p1ItemFile != "diamond_sword.png") {
            return false;
        }
    }

    return true;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    std::wstring assetDir = resolveAssetDirectory();
    std::wstring cmd(lpCmdLine ? lpCmdLine : L"");

    if (cmd.find(L"--self-test") != std::wstring::npos) {
        bool ok = runSelfTests(assetDir);
        return ok ? 0 : 2;
    }

    game::GameApp app;
    if (!app.initialize(assetDir)) {
        MessageBoxW(nullptr,
                    L"Failed to load required game assets.\n"
                    L"Make sure the assets/ folder (assets/ui/inventory12.png, assets/ui/inventory20.png, "
                    L"assets/ui/background.png, assets/fonts/ascii.png, assets/items/) "
                    L"is in the project directory.",
                    L"Caro Craft - Asset Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    const std::wstring ssFlag = L"--screenshots ";
    auto pos = cmd.find(ssFlag);
    if (pos != std::wstring::npos) {
        std::wstring outDir = cmd.substr(pos + ssFlag.size());
        while (!outDir.empty() && (outDir.front() == L' ' || outDir.front() == L'"')) outDir.erase(outDir.begin());
        while (!outDir.empty() && (outDir.back() == L' ' || outDir.back() == L'"')) outDir.pop_back();
        bool ok = app.renderVerificationScreenshots(outDir);
        return ok ? 0 : 3;
    }

    return app.run(hInstance, nCmdShow);
}

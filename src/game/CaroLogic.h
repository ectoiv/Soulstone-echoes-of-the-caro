#pragma once

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace caro {

constexpr int DEFAULT_BOARD_SIZE = 12;
constexpr int LARGE_BOARD_SIZE = 20;
constexpr int MAX_BOARD_SIZE = 20;

enum class Player : int {
    None = 0,
    P1 = 1,
    P2 = 2
};

enum class GameMode : int {
    PvP = 0,
    PvE = 1
};

enum class AIDifficulty : int {
    Easy = 0,
    Normal = 1,
    Hard = 2
};

enum class MatchResult : int {
    Ongoing = 0,
    P1Win = 1,
    P2Win = 2,
    Draw = 3
};

struct Move {
    int row = 0;
    int col = 0;
    int player = 0; // 1 or 2
};

using BoardGrid = std::array<std::array<int, MAX_BOARD_SIZE>, MAX_BOARD_SIZE>;

class Board {
public:
    explicit Board(int boardSize = DEFAULT_BOARD_SIZE);
    void reset(int newBoardSize = -1);

    int size() const { return boardSize_; }
    int maxMoves() const { return boardSize_ * boardSize_; }

    int get(int row, int col) const { return cells_[row][col]; }
    bool inBounds(int row, int col) const {
        return row >= 0 && row < boardSize_ && col >= 0 && col < boardSize_;
    }

    int currentTurn() const { return currentTurn_; }
    void setCurrentTurn(int player) { currentTurn_ = (player == 2) ? 2 : 1; }

    MatchResult result() const { return result_; }
    const std::vector<Move>& history() const { return history_; }
    const std::vector<std::pair<int, int>>& winningLine() const { return winningLine_; }

    int moveCount() const { return static_cast<int>(history_.size()); }
    int moveCountFor(int player) const;

    // Places a marker for currentTurn at (row, col). Returns true if valid.
    bool placeMove(int row, int col, bool strictBlockedEnds);

    // Undoes the last move (if any). Returns true if a move was undone.
    bool undoLastMove();

    // Forfeits the current player's turn (e.g., Rush Mode timer expiration).
    void forfeitCurrentTurn();

    // Rebuilds state directly from saved board size, cells, and move history.
    void loadState(int boardSize,
                   const BoardGrid& grid,
                   int turn,
                   const std::vector<Move>& history,
                   bool strictBlockedEnds);

    // Converts (row, col) to standard coordinate notation like "F6" or "T20".
    static std::string coordString(int row, int col);

    // Evaluates whether placing `player` at (row, col) forms a winning line.
    bool checkWinAt(int row, int col, int player, bool strictBlockedEnds,
                    std::vector<std::pair<int, int>>* outCells = nullptr) const;

    // Scans entire board to recompute MatchResult and winningLine_.
    void recomputeResult(bool strictBlockedEnds);

private:
    int boardSize_ = DEFAULT_BOARD_SIZE;
    BoardGrid cells_{};
    int currentTurn_ = 1;
    MatchResult result_ = MatchResult::Ongoing;
    std::vector<Move> history_;
    std::vector<std::pair<int, int>> winningLine_;
};

class CaroAI {
public:
    // Computes the best move (row, col) for `aiPlayer` (1 or 2) given difficulty and rules.
    static std::pair<int, int> chooseMove(const Board& board,
                                          int aiPlayer,
                                          AIDifficulty difficulty,
                                          bool strictBlockedEnds);

    // Returns normalized board advantage in [-1.0, +1.0]:
    // negative favors Player 1, positive favors Player 2.
    static float evaluateAdvantage(const Board& board, bool strictBlockedEnds);
};

} // namespace caro

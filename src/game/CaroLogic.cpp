#include "CaroLogic.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <random>

namespace caro {

namespace {

constexpr int DIRS[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};

using Grid = BoardGrid;

inline bool inGrid(int r, int c, int sz) {
    return r >= 0 && r < sz && c >= 0 && c < sz;
}

bool checkWinRaw(const Grid& g, int sz, int r, int c, int player, bool strictBlockedEnds) {
    int opp = (player == 1) ? 2 : 1;
    for (int d = 0; d < 4; ++d) {
        int dr = DIRS[d][0];
        int dc = DIRS[d][1];
        int count = 1;

        int r1 = r + dr, c1 = c + dc;
        while (inGrid(r1, c1, sz) && g[r1][c1] == player) {
            ++count;
            r1 += dr;
            c1 += dc;
        }
        bool blockedPos = inGrid(r1, c1, sz) && g[r1][c1] == opp;

        int r2 = r - dr, c2 = c - dc;
        while (inGrid(r2, c2, sz) && g[r2][c2] == player) {
            ++count;
            r2 -= dr;
            c2 -= dc;
        }
        bool blockedNeg = inGrid(r2, c2, sz) && g[r2][c2] == opp;

        if (count >= 5) {
            if (!strictBlockedEnds || count >= 6 || !(blockedPos && blockedNeg)) {
                return true;
            }
        }
    }
    return false;
}

// Evaluates a single 1D line of length `len` for `player` vs opponent.
int scoreLineForPlayer(const int* line, int len, int player, bool strictBlockedEnds) {
    int opp = (player == 1) ? 2 : 1;
    int score = 0;
    int i = 0;
    while (i < len) {
        if (line[i] != player) {
            ++i;
            continue;
        }
        int start = i;
        while (i < len && line[i] == player) ++i;
        int run = i - start;

        bool leftEmpty = (start > 0 && line[start - 1] == 0);
        bool rightEmpty = (i < len && line[i] == 0);
        bool leftOpp = (start > 0 && line[start - 1] == opp);
        bool rightOpp = (i < len && line[i] == opp);
        int openEnds = (leftEmpty ? 1 : 0) + (rightEmpty ? 1 : 0);

        if (run >= 5) {
            if (!strictBlockedEnds || run >= 6 || !(leftOpp && rightOpp)) {
                score += 10000000;
            } else {
                score += 500;
            }
        } else if (run == 4) {
            if (openEnds == 2) score += 500000;
            else if (openEnds == 1) score += 18000;
        } else if (run == 3) {
            if (openEnds == 2) score += 14000;
            else if (openEnds == 1) score += 1200;
        } else if (run == 2) {
            if (openEnds == 2) score += 500;
            else if (openEnds == 1) score += 75;
        } else if (run == 1) {
            if (openEnds == 2) score += 20;
            else if (openEnds == 1) score += 4;
        }

        // Also detect 1-gap broken threats like XX_XX or XX_X
        if (rightEmpty && i + 1 < len && line[i + 1] == player) {
            int j = i + 1;
            while (j < len && line[j] == player) ++j;
            int run2 = j - (i + 1);
            int total = run + run2;
            bool farRightEmpty = (j < len && line[j] == 0);
            if (total >= 4) {
                score += 16000;
            } else if (total == 3 && leftEmpty && farRightEmpty) {
                score += 7500;
            } else if (total == 3 && (leftEmpty || farRightEmpty)) {
                score += 600;
            }
        }
    }
    return score;
}

int evaluateBoardFor(const Grid& g, int sz, int aiPlayer, bool strictBlockedEnds) {
    int human = (aiPlayer == 1) ? 2 : 1;
    int aiScore = 0;
    int huScore = 0;
    int line[MAX_BOARD_SIZE];

    auto processLine = [&](int len) {
        if (len < 5) return;
        aiScore += scoreLineForPlayer(line, len, aiPlayer, strictBlockedEnds);
        huScore += scoreLineForPlayer(line, len, human, strictBlockedEnds);
    };

    // Rows
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) line[c] = g[r][c];
        processLine(sz);
    }
    // Columns
    for (int c = 0; c < sz; ++c) {
        for (int r = 0; r < sz; ++r) line[r] = g[r][c];
        processLine(sz);
    }
    // Main diagonals (\)
    for (int startRow = 0; startRow < sz; ++startRow) {
        int len = 0;
        for (int r = startRow, c = 0; r < sz && c < sz; ++r, ++c) {
            line[len++] = g[r][c];
        }
        processLine(len);
    }
    for (int startCol = 1; startCol < sz; ++startCol) {
        int len = 0;
        for (int r = 0, c = startCol; r < sz && c < sz; ++r, ++c) {
            line[len++] = g[r][c];
        }
        processLine(len);
    }
    // Anti-diagonals (/)
    for (int startRow = 0; startRow < sz; ++startRow) {
        int len = 0;
        for (int r = startRow, c = sz - 1; r < sz && c >= 0; ++r, --c) {
            line[len++] = g[r][c];
        }
        processLine(len);
    }
    for (int startCol = sz - 2; startCol >= 0; --startCol) {
        int len = 0;
        for (int r = 0, c = startCol; r < sz && c >= 0; ++r, --c) {
            line[len++] = g[r][c];
        }
        processLine(len);
    }

    // Center bias (subtle positional tiebreaker)
    int center = (sz - 1) / 2;
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            if (g[r][c] == 0) continue;
            int dist = std::abs(r - center) + std::abs(c - center);
            int bonus = std::max(0, sz - dist);
            if (g[r][c] == aiPlayer) aiScore += bonus;
            else huScore += bonus;
        }
    }

    return aiScore - static_cast<int>(huScore * 1.08);
}

int localMoveScore(const Grid& g, int sz, int r, int c, int player, bool strictBlockedEnds) {
    int opp = (player == 1) ? 2 : 1;
    int score = 0;
    auto evalSide = [&](int p) {
        int total = 0;
        for (int d = 0; d < 4; ++d) {
            int dr = DIRS[d][0];
            int dc = DIRS[d][1];
            int cnt = 1;
            int open = 0;

            int rr = r + dr, cc = c + dc;
            while (inGrid(rr, cc, sz) && g[rr][cc] == p) { ++cnt; rr += dr; cc += dc; }
            if (inGrid(rr, cc, sz) && g[rr][cc] == 0) ++open;

            rr = r - dr; cc = c - dc;
            while (inGrid(rr, cc, sz) && g[rr][cc] == p) { ++cnt; rr -= dr; cc -= dc; }
            if (inGrid(rr, cc, sz) && g[rr][cc] == 0) ++open;

            if (cnt >= 5) total += 1000000;
            else if (cnt == 4) total += (open == 2) ? 120000 : (open == 1 ? 15000 : 0);
            else if (cnt == 3) total += (open == 2) ? 10000 : (open == 1 ? 900 : 0);
            else if (cnt == 2) total += (open == 2) ? 400 : (open == 1 ? 60 : 0);
            else total += open * 12;
        }
        return total;
    };
    (void)strictBlockedEnds;
    int center = (sz - 1) / 2;
    score += evalSide(player) * 11 / 10;
    score += evalSide(opp);
    score += std::max(0, sz + 2 - (std::abs(r - center) + std::abs(c - center)));
    return score;
}

struct Candidate {
    int r, c;
    int priority;
};

std::vector<Candidate> generateCandidates(const Grid& g, int sz, int curPlayer, bool strictBlockedEnds, int maxCount) {
    bool hasNear[MAX_BOARD_SIZE][MAX_BOARD_SIZE]{};
    bool anyStone = false;

    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            if (g[r][c] != 0) {
                anyStone = true;
                for (int dr = -2; dr <= 2; ++dr) {
                    for (int dc = -2; dc <= 2; ++dc) {
                        int nr = r + dr, nc = c + dc;
                        if (inGrid(nr, nc, sz) && g[nr][nc] == 0) {
                            hasNear[nr][nc] = true;
                        }
                    }
                }
            }
        }
    }

    std::vector<Candidate> list;
    if (!anyStone) {
        int mid = (sz - 1) / 2;
        list.push_back({mid, mid, 100});
        return list;
    }

    list.reserve(64);
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            if (hasNear[r][c]) {
                list.push_back({r, c, localMoveScore(g, sz, r, c, curPlayer, strictBlockedEnds)});
            }
        }
    }

    std::sort(list.begin(), list.end(), [](const Candidate& a, const Candidate& b) {
        return a.priority > b.priority;
    });
    if (static_cast<int>(list.size()) > maxCount) {
        list.resize(maxCount);
    }
    return list;
}

struct SearchContext {
    int boardSize;
    int aiPlayer;
    bool strictBlockedEnds;
    std::chrono::steady_clock::time_point deadline;
    bool timedOut = false;
    int nodes = 0;
};

int alphaBeta(Grid& g, int depth, int alpha, int beta, bool maximizing, SearchContext& ctx) {
    if ((++ctx.nodes & 255) == 0) {
        if (std::chrono::steady_clock::now() >= ctx.deadline) {
            ctx.timedOut = true;
            return 0;
        }
    }

    if (depth == 0) {
        return evaluateBoardFor(g, ctx.boardSize, ctx.aiPlayer, ctx.strictBlockedEnds);
    }

    int curPlayer = maximizing ? ctx.aiPlayer : (ctx.aiPlayer == 1 ? 2 : 1);
    auto cands = generateCandidates(g, ctx.boardSize, curPlayer, ctx.strictBlockedEnds, (depth >= 3) ? 10 : 12);
    if (cands.empty()) {
        return 0;
    }

    if (maximizing) {
        int best = std::numeric_limits<int>::min() / 2;
        for (const auto& m : cands) {
            g[m.r][m.c] = curPlayer;
            int val;
            if (checkWinRaw(g, ctx.boardSize, m.r, m.c, curPlayer, ctx.strictBlockedEnds)) {
                val = 9000000 + depth * 10000;
            } else {
                val = alphaBeta(g, depth - 1, alpha, beta, false, ctx);
            }
            g[m.r][m.c] = 0;
            if (ctx.timedOut) return best;
            best = std::max(best, val);
            alpha = std::max(alpha, best);
            if (beta <= alpha) break;
        }
        return best;
    } else {
        int best = std::numeric_limits<int>::max() / 2;
        for (const auto& m : cands) {
            g[m.r][m.c] = curPlayer;
            int val;
            if (checkWinRaw(g, ctx.boardSize, m.r, m.c, curPlayer, ctx.strictBlockedEnds)) {
                val = -9000000 - depth * 10000;
            } else {
                val = alphaBeta(g, depth - 1, alpha, beta, true, ctx);
            }
            g[m.r][m.c] = 0;
            if (ctx.timedOut) return best;
            best = std::min(best, val);
            beta = std::min(beta, best);
            if (beta <= alpha) break;
        }
        return best;
    }
}

} // namespace

Board::Board(int boardSize) {
    reset(boardSize);
}

void Board::reset(int newBoardSize) {
    if (newBoardSize == DEFAULT_BOARD_SIZE || newBoardSize == LARGE_BOARD_SIZE) {
        boardSize_ = newBoardSize;
    }
    for (auto& row : cells_) row.fill(0);
    currentTurn_ = 1;
    result_ = MatchResult::Ongoing;
    history_.clear();
    winningLine_.clear();
}

int Board::moveCountFor(int player) const {
    int count = 0;
    for (const auto& m : history_) {
        if (m.player == player) ++count;
    }
    return count;
}

std::string Board::coordString(int row, int col) {
    char colChar = static_cast<char>('A' + std::clamp(col, 0, MAX_BOARD_SIZE - 1));
    return std::string(1, colChar) + std::to_string(row + 1);
}

bool Board::checkWinAt(int row, int col, int player, bool strictBlockedEnds,
                       std::vector<std::pair<int, int>>* outCells) const {
    if (!inBounds(row, col) || cells_[row][col] != player) return false;
    int opp = (player == 1) ? 2 : 1;

    for (int d = 0; d < 4; ++d) {
        int dr = DIRS[d][0];
        int dc = DIRS[d][1];
        std::vector<std::pair<int, int>> line;
        line.emplace_back(row, col);

        int r1 = row + dr, c1 = col + dc;
        while (inBounds(r1, c1) && cells_[r1][c1] == player) {
            line.emplace_back(r1, c1);
            r1 += dr;
            c1 += dc;
        }
        bool blockedPos = inBounds(r1, c1) && cells_[r1][c1] == opp;

        int r2 = row - dr, c2 = col - dc;
        while (inBounds(r2, c2) && cells_[r2][c2] == player) {
            line.emplace_back(r2, c2);
            r2 -= dr;
            c2 -= dc;
        }
        bool blockedNeg = inBounds(r2, c2) && cells_[r2][c2] == opp;

        if (static_cast<int>(line.size()) >= 5) {
            if (!strictBlockedEnds || static_cast<int>(line.size()) >= 6 || !(blockedPos && blockedNeg)) {
                if (outCells) {
                    std::sort(line.begin(), line.end());
                    *outCells = std::move(line);
                }
                return true;
            }
        }
    }
    return false;
}

bool Board::placeMove(int row, int col, bool strictBlockedEnds) {
    if (result_ != MatchResult::Ongoing) return false;
    if (!inBounds(row, col) || cells_[row][col] != 0) return false;

    int player = currentTurn_;
    cells_[row][col] = player;
    history_.push_back({row, col, player});

    std::vector<std::pair<int, int>> winCells;
    if (checkWinAt(row, col, player, strictBlockedEnds, &winCells)) {
        winningLine_ = std::move(winCells);
        result_ = (player == 1) ? MatchResult::P1Win : MatchResult::P2Win;
    } else if (static_cast<int>(history_.size()) >= maxMoves()) {
        result_ = MatchResult::Draw;
    } else {
        currentTurn_ = (player == 1) ? 2 : 1;
    }
    return true;
}

bool Board::undoLastMove() {
    if (history_.empty()) return false;
    Move last = history_.back();
    history_.pop_back();
    if (inBounds(last.row, last.col)) {
        cells_[last.row][last.col] = 0;
    }
    currentTurn_ = last.player;
    result_ = MatchResult::Ongoing;
    winningLine_.clear();
    return true;
}

void Board::forfeitCurrentTurn() {
    if (result_ != MatchResult::Ongoing) return;
    result_ = (currentTurn_ == 1) ? MatchResult::P2Win : MatchResult::P1Win;
    winningLine_.clear();
}

void Board::recomputeResult(bool strictBlockedEnds) {
    winningLine_.clear();
    result_ = MatchResult::Ongoing;
    int filled = 0;
    for (int r = 0; r < boardSize_; ++r) {
        for (int c = 0; c < boardSize_; ++c) {
            int p = cells_[r][c];
            if (p != 0) {
                ++filled;
                std::vector<std::pair<int, int>> line;
                if (checkWinAt(r, c, p, strictBlockedEnds, &line)) {
                    winningLine_ = std::move(line);
                    result_ = (p == 1) ? MatchResult::P1Win : MatchResult::P2Win;
                    return;
                }
            }
        }
    }
    if (filled >= maxMoves()) {
        result_ = MatchResult::Draw;
    }
}

void Board::loadState(int boardSize,
                      const BoardGrid& grid,
                      int turn,
                      const std::vector<Move>& history,
                      bool strictBlockedEnds) {
    boardSize_ = (boardSize == LARGE_BOARD_SIZE) ? LARGE_BOARD_SIZE : DEFAULT_BOARD_SIZE;
    cells_ = grid;
    currentTurn_ = (turn == 2) ? 2 : 1;
    history_ = history;
    recomputeResult(strictBlockedEnds);
}

std::pair<int, int> CaroAI::chooseMove(const Board& board,
                                       int aiPlayer,
                                       AIDifficulty difficulty,
                                       bool strictBlockedEnds) {
    int sz = board.size();
    Grid g{};
    int stoneCount = 0;
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            g[r][c] = board.get(r, c);
            if (g[r][c] != 0) ++stoneCount;
        }
    }

    if (stoneCount == 0) {
        int mid = (sz - 1) / 2;
        return {mid, mid};
    }

    auto cands = generateCandidates(g, sz, aiPlayer, strictBlockedEnds, 16);
    if (cands.empty()) return {-1, -1};

    int opp = (aiPlayer == 1) ? 2 : 1;

    // 1. Always take an immediate winning move
    for (const auto& m : cands) {
        g[m.r][m.c] = aiPlayer;
        bool win = checkWinRaw(g, sz, m.r, m.c, aiPlayer, strictBlockedEnds);
        g[m.r][m.c] = 0;
        if (win) return {m.r, m.c};
    }

    // 2. Check immediate opponent winning threats (forced block)
    std::pair<int, int> forcedBlock{-1, -1};
    for (const auto& m : cands) {
        g[m.r][m.c] = opp;
        bool oppWin = checkWinRaw(g, sz, m.r, m.c, opp, strictBlockedEnds);
        g[m.r][m.c] = 0;
        if (oppWin) {
            forcedBlock = {m.r, m.c};
            break;
        }
    }

    static std::mt19937 rng(std::random_device{}());

    if (difficulty == AIDifficulty::Easy) {
        if (forcedBlock.first >= 0) {
            std::uniform_int_distribution<int> pct(0, 99);
            if (pct(rng) < 75) return forcedBlock;
        }
        int pool = std::min(static_cast<int>(cands.size()), 4);
        std::uniform_int_distribution<int> pick(0, pool - 1);
        return {cands[pick(rng)].r, cands[pick(rng)].c};
    }

    if (forcedBlock.first >= 0) {
        return forcedBlock;
    }

    int targetDepth = (difficulty == AIDifficulty::Normal) ? 2 : 4;
    if (stoneCount <= 2) targetDepth = std::min(targetDepth, 2);

    int maxRootCands = (difficulty == AIDifficulty::Normal) ? 12 : 14;
    if (static_cast<int>(cands.size()) > maxRootCands) {
        cands.resize(maxRootCands);
    }

    SearchContext ctx;
    ctx.boardSize = sz;
    ctx.aiPlayer = aiPlayer;
    ctx.strictBlockedEnds = strictBlockedEnds;
    ctx.deadline = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(difficulty == AIDifficulty::Hard ? 280 : 120);

    std::pair<int, int> bestMove{cands[0].r, cands[0].c};

    for (int d = 1; d <= targetDepth; ++d) {
        int bestVal = std::numeric_limits<int>::min() / 2;
        std::pair<int, int> iterBest = bestMove;
        int alpha = std::numeric_limits<int>::min() / 2;
        int beta = std::numeric_limits<int>::max() / 2;

        for (const auto& m : cands) {
            g[m.r][m.c] = aiPlayer;
            int val = alphaBeta(g, d - 1, alpha, beta, false, ctx);
            g[m.r][m.c] = 0;
            if (ctx.timedOut) break;
            if (val > bestVal) {
                bestVal = val;
                iterBest = {m.r, m.c};
            }
            alpha = std::max(alpha, bestVal);
        }

        if (!ctx.timedOut) {
            bestMove = iterBest;
            if (bestVal >= 8000000) break;
        } else {
            break;
        }
    }

    return bestMove;
}

float CaroAI::evaluateAdvantage(const Board& board, bool strictBlockedEnds) {
    if (board.result() == MatchResult::P1Win) return -1.0f;
    if (board.result() == MatchResult::P2Win) return 1.0f;
    if (board.result() == MatchResult::Draw) return 0.0f;

    int sz = board.size();
    Grid g{};
    for (int r = 0; r < sz; ++r) {
        for (int c = 0; c < sz; ++c) {
            g[r][c] = board.get(r, c);
        }
    }

    int raw = evaluateBoardFor(g, sz, 2, strictBlockedEnds);
    double scaled = std::tanh(static_cast<double>(raw) / 18000.0);
    return static_cast<float>(std::clamp(scaled, -1.0, 1.0));
}

} // namespace caro

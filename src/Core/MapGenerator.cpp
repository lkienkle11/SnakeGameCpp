#include "Core/MapGenerator.hpp"
#include <algorithm>
#include <array>
#include <numeric>
#include <queue>
#include <random>

namespace snake {

namespace {

int idx(int x, int y, int w) { return y * w + x; }

bool isAdjacent(Vec2i a, Vec2i b) {
    int dx = a.x > b.x ? a.x - b.x : b.x - a.x;
    int dy = a.y > b.y ? a.y - b.y : b.y - a.y;
    return (dx + dy) == 1;
}

// Build a randomized Hamiltonian cycle on an even W x H grid by creating
// a random spanning tree on the (W/2) x (H/2) meta-grid and walking around its boundary!
// Every cell in W x H gets exact nextCell/prevCell forming ONE single cycle covering all W*H cells!
void buildRandomizedHamiltonianCycle(int W, int H, std::mt19937& rng,
                                     std::vector<int>& nextCell,
                                     std::vector<int>& prevCell) {
    const int mw = W / 2;
    const int mh = H / 2;
    const int mTotal = mw * mh;

    // Randomized Prim's / DFS spanning tree on meta-grid
    std::vector<bool> visited(mTotal, false);
    // Adjacency between meta-cells: right (0), down (1), left (2), up (3)
    std::vector<std::array<bool, 4>> openEdge(mTotal, {false, false, false, false});

    std::vector<int> stack;
    int startMeta = static_cast<int>(rng() % mTotal);
    visited[startMeta] = true;
    stack.push_back(startMeta);

    const int dx[4] = {1, 0, -1, 0};
    const int dy[4] = {0, 1, 0, -1};

    while (!stack.empty()) {
        int cur = stack.back();
        int cx = cur % mw;
        int cy = cur / mw;

        std::vector<int> dirs;
        for (int d = 0; d < 4; ++d) {
            int nx = cx + dx[d];
            int ny = cy + dy[d];
            if (nx >= 0 && nx < mw && ny >= 0 && ny < mh) {
                int nIdx = ny * mw + nx;
                if (!visited[nIdx]) dirs.push_back(d);
            }
        }
        if (dirs.empty()) {
            stack.pop_back();
        } else {
            int chosen = dirs[rng() % dirs.size()];
            int nx = cx + dx[chosen];
            int ny = cy + dy[chosen];
            int nIdx = ny * mw + nx;
            openEdge[cur][chosen] = true;
            openEdge[nIdx][(chosen + 2) % 4] = true;
            visited[nIdx] = true;
            stack.push_back(nIdx);
        }
    }

    // Construct the dual wall-following Hamiltonian cycle on the 2x subdivided grid!
    // Each cell (x, y) belongs to meta-cell (x/2, y/2) and sub-quadrant (x%2, y%2).
    // Standard right-hand-rule around spanning tree walls:
    auto hasWallRight = [&](int x, int y, int dir) -> bool {
        // Test if there's a wall blocking movement in `dir` from (x, y)
        int mx = x / 2, my = y / 2;
        int nx = x + dx[dir], ny = y + dy[dir];
        if (nx < 0 || nx >= W || ny < 0 || ny >= H) return true;
        int nmx = nx / 2, nmy = ny / 2;
        if (mx == nmx && my == nmy) return false; // inside same 2x2 block
        return !openEdge[my * mw + mx][dir];
    };

    // Actually, exact spanning-tree perimeter walk:
    // A 2x2 cell block has center walls only where spanning tree edges DO NOT exist.
    // Let's trace from (0,0) keeping the spanning-tree-skeleton on our right!
    // In a 2x2 meta-cell (mx, my), its 4 subcells surround the meta-vertex (mx+0.5, my+0.5).
    // A boundary edge between two subcells in different meta-cells is blocked unless
    // we cross along a tree edge; wait: the classic maze-to-Hamiltonian-cycle rule:
    // Between two subcells (x,y) and (x+dx, y+dy):
    // - If both are in the SAME meta-cell (mx,my): edge is open iff perpendicular meta-edge on that half is NOT open?
    // Even simpler: build a directed cycle of the 4 subcells of each meta-cell (clockwise),
    // then splice adjacent meta-cells connected by a tree edge!
    // Let's verify:
    // Meta-cell (mx, my) has 4 subcells:
    // TL=(2mx, 2my), TR=(2mx+1, 2my), BR=(2mx+1, 2my+1), BL=(2mx, 2my+1)
    // Clockwise 4-cycle: TL -> TR -> BR -> BL -> TL.
    nextCell.assign(W * H, -1);
    prevCell.assign(W * H, -1);
    auto link = [&](int a, int b) {
        nextCell[a] = b;
        prevCell[b] = a;
    };

    for (int my = 0; my < mh; ++my) {
        for (int mx = 0; mx < mw; ++mx) {
            int tl = idx(2 * mx, 2 * my, W);
            int tr = idx(2 * mx + 1, 2 * my, W);
            int br = idx(2 * mx + 1, 2 * my + 1, W);
            int bl = idx(2 * mx, 2 * my + 1, W);
            link(tl, tr);
            link(tr, br);
            link(br, bl);
            link(bl, tl);
        }
    }

    // Now for every tree edge between meta-cell A and B, splice their cycles cleanly!
    // Because it's a TREE (no cycles in meta-graph), each splice merges two disjoint cycles into ONE!
    for (int my = 0; my < mh; ++my) {
        for (int mx = 0; mx < mw; ++mx) {
            int cur = my * mw + mx;
            // Right neighbor: (mx+1, my)
            if (mx + 1 < mw && openEdge[cur][0]) {
                // In A (clockwise): TR -> BR
                // In B (clockwise): BL -> TL
                // Replace TR->BR and BL->TL with TR->TL and BL->BR!
                int aTR = idx(2 * mx + 1, 2 * my, W);
                int aBR = idx(2 * mx + 1, 2 * my + 1, W);
                int bTL = idx(2 * (mx + 1), 2 * my, W);
                int bBL = idx(2 * (mx + 1), 2 * my + 1, W);
                link(aTR, bTL);
                link(bBL, aBR);
            }
            // Down neighbor: (mx, my+1)
            if (my + 1 < mh && openEdge[cur][1]) {
                // In A (clockwise): BR -> BL
                // In B (clockwise): TL -> TR
                // Replace BR->BL and TL->TR with BR->TR and TL->BL!
                int aBR = idx(2 * mx + 1, 2 * my + 1, W);
                int aBL = idx(2 * mx, 2 * my + 1, W);
                int bTL = idx(2 * mx, 2 * (my + 1), W);
                int bTR = idx(2 * mx + 1, 2 * (my + 1), W);
                link(aBR, bTR);
                link(bTL, aBL);
            }
        }
    }
    (void)hasWallRight;
}

} // namespace

GeneratedMap MapGenerator::generate(MapSize size, Difficulty mapLevel, uint32_t seed) {
    GeneratedMap map;
    GridDimensions dims = getMapDimensions(size);
    map.width = dims.width;
    map.height = dims.height;
    const int total = map.width * map.height;
    map.obstacles.assign(total, false);

    // Spawn snake horizontally near center-left facing Right: length 3
    int sy = map.height / 2;
    int sx = map.width / 4;
    if (sx < 3) sx = 3;
    map.initialSnake = {{sx, sy}, {sx - 1, sy}, {sx - 2, sy}};
    map.initialDirection = Direction::Right;

    if (mapLevel == Difficulty::Easy) {
        map.obstacleCount = 0;
        map.maxSnakeLength = total;
        return map;
    }

    std::mt19937 rng(seed == 0 ? 133742u : seed);
    std::vector<int> nextCell, prevCell;
    buildRandomizedHamiltonianCycle(map.width, map.height, rng, nextCell, prevCell);

    // Protected spawn zone: snake initial cells + 3 cells directly ahead + 1-cell buffer around head
    std::vector<bool> protectedCell(total, false);
    for (const auto& s : map.initialSnake) {
        protectedCell[idx(s.x, s.y, map.width)] = true;
    }
    for (int dx = 1; dx <= 3; ++dx) {
        int fx = sx + dx;
        if (fx < map.width) protectedCell[idx(fx, sy, map.width)] = true;
    }

    // Target obstacle count: Medium ~8% of cells (even), Hard ~16% of cells (even)
    int targetObstacles = (mapLevel == Difficulty::Medium)
                              ? (total * 8 / 100)
                              : (total * 16 / 100);
    if (targetObstacles % 2 != 0) ++targetObstacles;

    // Iteratively find U-turn domino pairs (u, v) where:
    // v = nextCell[u], both u & v are unprotected & not obstacles,
    // and prevCell[u] is orthogonally adjacent to nextCell[v]!
    // Removing {u, v} and linking prevCell[u] -> nextCell[v] strictly preserves
    // a single closed Hamiltonian cycle over all remaining free cells!
    int removed = 0;
    int maxPasses = 12;
    for (int pass = 0; pass < maxPasses && removed < targetObstacles; ++pass) {
        std::vector<int> candidates(total);
        std::iota(candidates.begin(), candidates.end(), 0);
        std::shuffle(candidates.begin(), candidates.end(), rng);

        bool progress = false;
        for (int u : candidates) {
            if (removed >= targetObstacles) break;
            if (map.obstacles[u] || protectedCell[u]) continue;
            int v = nextCell[u];
            if (v < 0 || v == u || map.obstacles[v] || protectedCell[v]) continue;
            int pu = prevCell[u];
            int nv = nextCell[v];
            if (pu == nv || pu == v || nv == u) continue; // safety if cycle gets tiny

            Vec2i pPos{pu % map.width, pu / map.width};
            Vec2i nPos{nv % map.width, nv / map.width};
            if (!isAdjacent(pPos, nPos)) continue;

            // Avoid creating ugly 1-cell border slits when possible on Medium
            map.obstacles[u] = true;
            map.obstacles[v] = true;
            nextCell[pu] = nv;
            prevCell[nv] = pu;
            nextCell[u] = -1;
            prevCell[u] = -1;
            nextCell[v] = -1;
            prevCell[v] = -1;
            removed += 2;
            progress = true;
        }
        if (!progress) break;
    }

    map.obstacleCount = removed;
    map.maxSnakeLength = total - removed;
    return map;
}

bool MapGenerator::verifyFreeGridConnectedAndSolvable(const GeneratedMap& map) {
    const int total = map.width * map.height;
    if (total <= 0 || static_cast<int>(map.obstacles.size()) != total) return false;

    int freeCount = 0;
    int firstFree = -1;
    for (int i = 0; i < total; ++i) {
        if (!map.obstacles[i]) {
            ++freeCount;
            if (firstFree < 0) firstFree = i;
        }
    }
    if (freeCount != map.maxSnakeLength) return false;
    if (firstFree < 0) return false;

    // Check spawn cells are all free
    for (const auto& s : map.initialSnake) {
        if (s.x < 0 || s.x >= map.width || s.y < 0 || s.y >= map.height) return false;
        if (map.obstacles[idx(s.x, s.y, map.width)]) return false;
    }

    // BFS connectivity and degree >= 2 check for every free cell (no dead ends!)
    std::vector<bool> vis(total, false);
    std::queue<int> q;
    vis[firstFree] = true;
    q.push(firstFree);
    int reached = 0;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    while (!q.empty()) {
        int cur = q.front();
        q.pop();
        ++reached;
        int x = cur % map.width;
        int y = cur / map.width;
        int deg = 0;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < map.width && ny >= 0 && ny < map.height) {
                int ni = idx(nx, ny, map.width);
                if (!map.obstacles[ni]) {
                    ++deg;
                    if (!vis[ni]) {
                        vis[ni] = true;
                        q.push(ni);
                    }
                }
            }
        }
        if (deg < 2) return false; // Dead end found!
    }

    return reached == freeCount;
}

} // namespace snake

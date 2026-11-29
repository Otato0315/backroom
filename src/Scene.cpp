#include "Scene.h"
#include <cstdlib>
#include <cmath>
#include <queue>
#include <stack>
#include <algorithm>

const float Maze::CELL = 4.0f;
const float Maze::STEP = 1.2f;
const float Maze::CEILH = 3.0f;
const float Maze::EYE = 1.7f;

namespace {
    // 节点空间四方向：+x -x +z -z
    const int DNX[4] = { 1, -1, 0, 0 }, DNZ[4] = { 0, 0, 1, -1 };

    inline int dirCode(int dx, int dz) {
        return dx == 1 ? 0 : (dx == -1 ? 1 : (dz == 1 ? 2 : 3));
    }

    inline unsigned hashi(unsigned a, unsigned b, unsigned c) {
        unsigned h = a * 2654435761u ^ b * 97531u ^ c * 40503u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return h;
    }
}

// 格子内局部坐标(lx,lz in 0..1)处的地面高度；坡道分前后两段
float Maze::cornerY(const Cell& c, float lx, float lz) const {
    if (c.type == 1) return c.level * STEP;
    float t = c.rampDir == 0 ? lx : (c.rampDir == 1 ? 1.0f - lx
            : (c.rampDir == 2 ? lz : 1.0f - lz));
    float base = c.rampHalf ? 0.5f : 0.0f;
    return (base + t * 0.5f) * STEP;
}

float Maze::floorAt(float x, float z) const {
    int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
    if (!inBounds(cx, cz)) return 0.0f;
    const Cell& c = cells[id(cx, cz)];
    if (c.type == 0) return 0.0f;
    if (c.type == 1) return c.level * STEP;
    return cornerY(c, x / CELL - cx, z / CELL - cz);
}

float Maze::ceilAt(float x, float z) const {
    return floorAt(x, z) + CEILH;
}

bool Maze::solid(float x, float z) const {
    int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
    if (!inBounds(cx, cz)) return true;
    return cells[id(cx, cz)].type == 0;
}

bool Maze::tryGenerate(unsigned seed) {
    std::srand(seed);
    cells.assign(GW * GH, Cell());
    lights.clear();
    marks.clear();
    roomCenters.clear();

    const int NW = (GW - 1) / 2;
    auto nodeX = [&](int v) { return v % NW; };
    auto nodeZ = [&](int v) { return v / NW; };
    auto nodeCellIdx = [&](int v) { return id(2 * nodeX(v) + 1, 2 * nodeZ(v) + 1); };
    auto passageIdx = [&](int a, int b) {
        int dx = nodeX(b) - nodeX(a), dz = nodeZ(b) - nodeZ(a);
        return id(2 * nodeX(a) + 1 + dx, 2 * nodeZ(a) + 1 + dz);
    };

    // ---------- 1. DFS 完美迷宫 ----------
    int root = std::rand() % (NW * NW);
    std::vector<char> vis(NW * NW, 0);
    std::vector<int> order;
    {
        std::stack<int> st;
        vis[root] = 1;
        cells[nodeCellIdx(root)].type = 1;
        st.push(root);
        order.push_back(root);
        while (!st.empty()) {
            int cur = st.top();
            int cand[4], nc = 0;
            for (int d = 0; d < 4; d++) {
                int nx = nodeX(cur) + DNX[d], nz = nodeZ(cur) + DNZ[d];
                if (nx < 0 || nz < 0 || nx >= NW || nz >= NW) continue;
                int nb = nz * NW + nx;
                if (vis[nb]) continue;
                cand[nc++] = nb;
            }
            if (nc == 0) { st.pop(); continue; }
            int nb = cand[std::rand() % nc];
            int d = 0;
            for (; d < 4; d++)
                if (nodeX(cur) + DNX[d] == nodeX(nb) && nodeZ(cur) + DNZ[d] == nodeZ(nb)) break;
            cells[id(2 * nodeX(cur) + 1 + DNX[d], 2 * nodeZ(cur) + 1 + DNZ[d])].type = 1;
            cells[nodeCellIdx(nb)].type = 1;
            vis[nb] = 1;
            st.push(nb);
            order.push_back(nb);
        }
    }

    // ---------- 2. 随机打通部分墙形成环路 ----------
    {
        int made = 0, want = NW * 2;
        for (int t = 0; t < NW * NW * 6 && made < want; t++) {
            int v = std::rand() % (NW * NW);
            int d = std::rand() % 4;
            int nbv = (nodeZ(v) + DNZ[d]) * NW + (nodeX(v) + DNX[d]);
            if (nodeX(v) + DNX[d] < 0 || nodeX(v) + DNX[d] >= NW ||
                nodeZ(v) + DNZ[d] < 0 || nodeZ(v) + DNZ[d] >= NW) continue;
            int pc = passageIdx(v, nbv);
            if (cells[pc].type == 0) { cells[pc].type = 1; made++; }
        }
    }

    // ---------- 3. 房间 ----------
    int rooms = 0;
    int nrooms = 2 + std::rand() % 3;
    for (int k = 0; k < nrooms; k++) {
        int nx = 3 + std::rand() % (NW - 6), nz = 3 + std::rand() % (NW - 6);
        int cx = 2 * nx + 1, cz = 2 * nz + 1;
        int hw = 1 + std::rand() % 2, hh = 1 + std::rand() % 2; // 半宽1或2 => 3x3/5x5
        for (int x = cx - hw; x <= cx + hw; x++)
            for (int z = cz - hh; z <= cz + hh; z++)
                if (x >= 1 && z >= 1 && x <= GW - 2 && z <= GH - 2)
                    cells[id(x, z)].type = 1;
        roomCenters.push_back(glm::vec2((float)cx, (float)cz));
        rooms++;
    }

    // ---------- 4. 以 root 为根的生成树（沿可走通道BFS） ----------
    std::vector<int> parent(NW * NW, -1);
    {
        std::queue<int> q; q.push(root); parent[root] = root;
        while (!q.empty()) {
            int cur = q.front(); q.pop();
            for (int d = 0; d < 4; d++) {
                int nx = nodeX(cur) + DNX[d], nz = nodeZ(cur) + DNZ[d];
                if (nx < 0 || nz < 0 || nx >= NW || nz >= NW) continue;
                int nb = nz * NW + nx;
                if (parent[nb] != -1) continue;
                if (cells[passageIdx(cur, nb)].type == 0) continue;
                parent[nb] = cur;
                q.push(nb);
            }
        }
    }
    std::vector<std::vector<int>> children(NW * NW);
    std::vector<int> subSize(NW * NW, 1);
    for (int i = 0; i < NW * NW; i++)
        if (parent[i] >= 0 && i != parent[i]) children[parent[i]].push_back(i);
    // 按BFS序逆推子树大小
    {
        std::vector<int> bfsOrder;
        std::queue<int> q; std::vector<char> seen(NW * NW, 0);
        q.push(root); seen[root] = 1;
        while (!q.empty()) {
            int cur = q.front(); q.pop(); bfsOrder.push_back(cur);
            for (int c : children[cur]) if (!seen[c]) { seen[c] = 1; q.push(c); }
        }
        std::fill(subSize.begin(), subSize.end(), 1);
        for (int i = (int)bfsOrder.size() - 1; i >= 0; i--) {
            int v = bfsOrder[i];
            for (int c : children[v]) subSize[v] += subSize[c];
        }
    }

    // ---------- 5. 坡道：抬高子树，入口两格做双段缓坡 ----------
    int ramps = 0;
    static const int DX4[4] = { 1, -1, 0, 0 }, DZ4[4] = { 0, 0, 1, -1 };
    std::vector<int> candNodes(NW * NW);
    for (int i = 0; i < NW * NW; i++) candNodes[i] = i;
    for (int i = NW * NW - 1; i > 0; i--) { int j = std::rand() % (i + 1); std::swap(candNodes[i], candNodes[j]); }

    for (int ci = 0; ci < (int)candNodes.size() && ramps < 2; ci++) {
        int v = candNodes[ci];
        if (parent[v] < 0 || v == root) continue;
        if (subSize[v] < 5 || subSize[v] > 40) continue;
        int pv = parent[v];
        int ddx = nodeX(v) - nodeX(pv), ddz = nodeZ(v) - nodeZ(pv);
        int pc = passageIdx(pv, v), vc = nodeCellIdx(v);
        if (cells[pc].type != 1 || cells[vc].type != 1) continue;
        if (cells[pc].level != 0 || cells[vc].level != 0) continue;
        // 坡道两格的侧向必须仍是墙，否则坡中间会横着漏出高度差
        bool sideOk = true;
        int pcx = pc % GW, pcz = pc / GW, vcx = vc % GW, vcz = vc / GW;
        for (int s = 0; s < 4 && sideOk; s++) {
            if (DX4[s] == ddx && DZ4[s] == ddz) continue;
            if (DX4[s] == -ddx && DZ4[s] == -ddz) continue;
            if (cells[id(pcx + DX4[s], pcz + DZ4[s])].type != 0) sideOk = false;
            if (cells[id(vcx + DX4[s], vcz + DZ4[s])].type != 0) sideOk = false;
        }
        if (!sideOk) continue;
        // 收集子树区域
        std::vector<int> region;
        std::vector<char> inR(GW * GH, 0);
        std::stack<int> st; st.push(v);
        while (!st.empty()) {
            int u = st.top(); st.pop();
            int uc = nodeCellIdx(u);
            if (!inR[uc]) { inR[uc] = 1; region.push_back(uc); }
            for (int c : children[u]) {
                int pcell = passageIdx(u, c);
                if (!inR[pcell]) { inR[pcell] = 1; region.push_back(pcell); }
                st.push(c);
            }
        }
        // 区域内原有格子必须全部是未抬高的地面
        bool clean = true;
        for (int r : region) {
            const Cell& c = cells[r];
            if (c.type != 1 || c.level != 0) { clean = false; break; }
        }
        if (!clean) continue;
        // 区域外不得有地面格与区域相邻（入口通道除外）
        bool ok = true;
        for (int r : region) {
            int x = r % GW, z = r / GW;
            for (int s = 0; s < 4 && ok; s++) {
                int nx = x + DX4[s], nz = z + DZ4[s];
                if (!inBounds(nx, nz)) continue;
                int ni = id(nx, nz);
                if (inR[ni] || cells[ni].type == 0) continue;
                if (ni != pc) ok = false;
            }
        }
        if (!ok) continue;
        // 应用：入口通道=前半段，子树根格=后半段，其余抬高
        Cell& pcc = cells[pc]; pcc.type = 2; pcc.rampHalf = 0; pcc.rampDir = dirCode(ddx, ddz);
        Cell& vcc = cells[vc]; vcc.type = 2; vcc.rampHalf = 1; vcc.rampDir = dirCode(ddx, ddz);
        for (int r : region) if (r != vc) cells[r].level = 1;
        if (ramps == 0) {
            // 机位放在坡前一格(父节点格)，能把两段缓坡完整拍进画面
            float px = (2 * nodeX(pv) + 1 + 0.5f) * CELL, pz = (2 * nodeZ(pv) + 1 + 0.5f) * CELL;
            rampShot = glm::vec3(px, EYE, pz);
            rampYaw = (float)(std::atan2(ddz, ddx) * 180.0 / 3.14159265);
        }
        ramps++;
    }
    if (ramps < 2) return false;

    // ---------- 6. 全局高度一致性：相邻平地格层级必须相同 ----------
    for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
        const Cell& c = cells[id(x, z)];
        if (c.type != 1) continue;
        for (int s = 0; s < 4; s++) {
            int nx = x + DX4[s], nz = z + DZ4[s];
            if (!inBounds(nx, nz)) continue;
            const Cell& n = cells[id(nx, nz)];
            if (n.type == 1 && n.level != c.level) return false;
        }
    }

    // ---------- 7. 出生点与连通性 ----------
    {
        float sxw = (2 * nodeX(root) + 1 + 0.5f) * CELL, szw = (2 * nodeZ(root) + 1 + 0.5f) * CELL;
        spawn = glm::vec3(sxw, EYE, szw);
        int scx = 2 * nodeX(root) + 1, scz = 2 * nodeZ(root) + 1;
        spawnYaw = 0.0f;
        for (int s = 0; s < 4; s++)
            if (cells[id(scx + DX4[s], scz + DZ4[s])].type != 0) {
                spawnYaw = (float)(std::atan2(DZ4[s], DX4[s]) * 180.0 / 3.14159265);
                break;
            }
    }
    std::vector<char> seenC(GW * GH, 0);
    std::queue<int> q;
    int startId = id(2 * nodeX(root) + 1, 2 * nodeZ(root) + 1);
    q.push(startId); seenC[startId] = 1;
    int reach = 0, floorCells = 0;
    for (int i = 0; i < GW * GH; i++) if (cells[i].type != 0) floorCells++;
    while (!q.empty()) {
        int i = q.front(); q.pop(); reach++;
        int x = i % GW, z = i / GW;
        for (int s = 0; s < 4; s++) {
            int nx = x + DX4[s], nz = z + DZ4[s];
            if (!inBounds(nx, nz)) continue;
            int ni = id(nx, nz);
            if (seenC[ni] || cells[ni].type == 0) continue;
            seenC[ni] = 1; q.push(ni);
        }
    }
    if (reach != floorCells) return false;

    // ---------- 8. 全黑区：挑一条无坡道的死胡同子树，不装灯 ----------
    std::vector<char> dark(GW * GH, 0);
    int darkCells = 0;
    bool hasDark = false;
    for (int ci = 0; ci < (int)candNodes.size() && !hasDark; ci++) {
        int v = candNodes[ci];
        if (parent[v] < 0 || v == root) continue;
        if (subSize[v] < 6 || subSize[v] > 14) continue;
        std::vector<int> region;
        std::vector<char> inR(GW * GH, 0);
        std::stack<int> st; st.push(v);
        while (!st.empty()) {
            int u = st.top(); st.pop();
            int uc = nodeCellIdx(u);
            if (!inR[uc]) { inR[uc] = 1; region.push_back(uc); }
            for (int c : children[u]) {
                int pcell = passageIdx(u, c);
                if (!inR[pcell]) { inR[pcell] = 1; region.push_back(pcell); }
                st.push(c);
            }
        }
        bool noRamp = true;
        for (int r : region) if (cells[r].type == 2) noRamp = false;
        if (!noRamp) continue;
        for (int r : region) dark[r] = 1;
        darkCells = (int)region.size();
        int pv = parent[v];
        int ddx = nodeX(v) - nodeX(pv), ddz = nodeZ(v) - nodeZ(pv);
        float px = (2 * nodeX(pv) + 1 + 0.5f) * CELL, pz = (2 * nodeZ(pv) + 1 + 0.5f) * CELL;
        darkShot = glm::vec3(px, floorAt(px, pz) + EYE, pz);
        darkYaw = (float)(std::atan2(ddz, ddx) * 180.0 / 3.14159265);
        hasDark = true;
    }

    // ---------- 9. 灯板：地面格哈希抽样，全黑区不装灯 ----------
    for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
        Cell& c = cells[id(x, z)];
        if (c.type != 1 || dark[id(x, z)]) continue;
        if (hashi((unsigned)x, (unsigned)z, seed) % 3u == 0u) {
            c.light = 1;
            lights.push_back(glm::vec3((x + 0.5f) * CELL,
                c.level * STEP + CEILH - 0.1f, (z + 0.5f) * CELL));
        }
    }
    for (glm::vec2 rc : roomCenters) {
        Cell& c = cells[id((int)rc.x, (int)rc.y)];
        if (c.type == 1 && !c.light && !dark[id((int)rc.x, (int)rc.y)]) {
            c.light = 1;
            lights.push_back(glm::vec3((rc.x + 0.5f) * CELL,
                c.level * STEP + CEILH - 0.1f, (rc.y + 0.5f) * CELL));
        }
    }

    // ---------- 10. 墙面标记：随机挑6处邻墙格，画抓痕或手印 ----------
    std::vector<int> edgeCand;
    for (int z = 1; z < GH - 1; z++) for (int x = 1; x < GW - 1; x++) {
        if (cells[id(x, z)].type == 0) continue;
        for (int s = 0; s < 4; s++)
            if (cells[id(x + DX4[s], z + DZ4[s])].type == 0) { edgeCand.push_back(id(x, z) * 4 + s); break; }
    }
    for (int i = (int)edgeCand.size() - 1; i > 0; i--) { int j = std::rand() % (i + 1); std::swap(edgeCand[i], edgeCand[j]); }
    for (int k = 0; k < 6 && k < (int)edgeCand.size(); k++) {
        int e = edgeCand[k];
        WallMark wm;
        wm.x = (e / 4) % GW; wm.z = (e / 4) / GW; wm.dir = e % 4;
        wm.type = std::rand() % 2;
        marks.push_back(wm);
    }

    // ---------- 11. 统计 ----------
    int junctions = 0, deadEnds = 0;
    for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
        if (cells[id(x, z)].type == 0) continue;
        int nb = 0;
        for (int s = 0; s < 4; s++)
            if (inBounds(x + DX4[s], z + DZ4[s]) && cells[id(x + DX4[s], z + DZ4[s])].type != 0) nb++;
        if (nb >= 3) junctions++;
        else if (nb == 1) deadEnds++;
    }

    stats = { (int)seed, floorCells, reach, junctions, deadEnds, ramps, rooms,
              (int)lights.size(), darkCells, 0 };
    return true;
}

bool Maze::generate(unsigned seedBase) {
    for (int k = 0; k < 500; k++) {
        if (tryGenerate(seedBase + k * 7919u)) {
            stats.attempts = k + 1;
            return true;
        }
    }
    return false;
}

void Maze::buildMesh(std::vector<float>& V, std::vector<unsigned int>& I) const {
    V.clear(); I.clear();
    const float ts = 0.25f; // 纹理平铺：4米一格正好1.0个UV

    auto vert = [&](float x, float y, float z, float nx, float ny, float nz, float u, float v, float type) -> unsigned int {
        unsigned int i = (unsigned int)(V.size() / 9);
        V.insert(V.end(), { x, y, z, nx, ny, nz, u, v, type });
        return i;
    };
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
                    glm::vec3 n, glm::vec4 uv0, glm::vec4 uv1, glm::vec4 uv2, glm::vec4 uv3, float type) {
        unsigned int i0 = vert(a.x, a.y, a.z, n.x, n.y, n.z, uv0.x, uv0.y, type);
        unsigned int i1 = vert(b.x, b.y, b.z, n.x, n.y, n.z, uv1.x, uv1.y, type);
        unsigned int i2 = vert(c.x, c.y, c.z, n.x, n.y, n.z, uv2.x, uv2.y, type);
        unsigned int i3 = vert(d.x, d.y, d.z, n.x, n.y, n.z, uv3.x, uv3.y, type);
        I.insert(I.end(), { i0, i1, i2, i0, i2, i3 });
    };

    for (int cz = 0; cz < GH; cz++) for (int cx = 0; cx < GW; cx++) {
        const Cell& c = cells[id(cx, cz)];
        if (c.type == 0) continue;

        float x0 = cx * CELL, x1 = x0 + CELL, z0 = cz * CELL, z1 = z0 + CELL;
        float y00 = cornerY(c, 0, 0), y10 = cornerY(c, 1, 0), y01 = cornerY(c, 0, 1), y11 = cornerY(c, 1, 1);
        // 天花板跟随地面角点连续倾斜，坡道两端不再出现顶板高度突变
        float k00 = y00 + CEILH, k10 = y10 + CEILH, k01 = y01 + CEILH, k11 = y11 + CEILH;

        // 地板
        {
            glm::vec3 ex(x1 - x0, y10 - y00, 0), ez(0, y01 - y00, z1 - z0);
            glm::vec3 n = glm::normalize(glm::cross(ex, ez));
            quad(glm::vec3(x0, y00, z0), glm::vec3(x1, y10, z0), glm::vec3(x1, y11, z1), glm::vec3(x0, y01, z1),
                 n,
                 glm::vec4(x0 * ts, z0 * ts, 0, 0), glm::vec4(x1 * ts, z0 * ts, 0, 0),
                 glm::vec4(x1 * ts, z1 * ts, 0, 0), glm::vec4(x0 * ts, z1 * ts, 0, 0), FT_FLOOR);
        }
        // 天花板
        quad(glm::vec3(x0, k00, z0), glm::vec3(x1, k10, z0), glm::vec3(x1, k11, z1), glm::vec3(x0, k01, z1),
             glm::vec3(0, -1, 0),
             glm::vec4(x0 * ts, z0 * ts, 0, 0), glm::vec4(x1 * ts, z0 * ts, 0, 0),
             glm::vec4(x1 * ts, z1 * ts, 0, 0), glm::vec4(x0 * ts, z1 * ts, 0, 0), FT_CEIL);
        // 荧光灯板
        if (c.light) {
            float ly = k00 - 0.03f, cyx = (x0 + x1) * 0.5f, cyz = (z0 + z1) * 0.5f;
            float hw = 1.1f, hh = 0.35f;
            quad(glm::vec3(cyx - hw, ly, cyz - hh), glm::vec3(cyx + hw, ly, cyz - hh),
                 glm::vec3(cyx + hw, ly, cyz + hh), glm::vec3(cyx - hw, ly, cyz + hh),
                 glm::vec3(0, -1, 0),
                 glm::vec4(0, 0, 0, 0), glm::vec4(1, 0, 0, 0), glm::vec4(1, 1, 0, 0), glm::vec4(0, 1, 0, 0), FT_LIGHT);
        }

        // 四面墙：邻格为空就补墙，上下边都跟随角点高度
        static const int WDX[4] = { 0, 0, -1, 1 }, WDZ[4] = { -1, 1, 0, 0 };
        for (int k = 0; k < 4; k++) {
            int nx = cx + WDX[k], nz = cz + WDZ[k];
            if (inBounds(nx, nz) && cells[id(nx, nz)].type != 0) continue;
            glm::vec3 n(-WDX[k], 0, -WDZ[k]); // 法线指向可行走侧，墙面正常受光
            if (k == 0) // -z 边
                quad(glm::vec3(x0, y00, z0), glm::vec3(x1, y10, z0), glm::vec3(x1, k10, z0), glm::vec3(x0, k00, z0),
                     n, glm::vec4(x0 * ts, 0, 0, 0), glm::vec4(x1 * ts, 0, 0, 0),
                     glm::vec4(x1 * ts, k10 * ts, 0, 0), glm::vec4(x0 * ts, k00 * ts, 0, 0), FT_WALL);
            else if (k == 1) // +z 边
                quad(glm::vec3(x0, y01, z1), glm::vec3(x1, y11, z1), glm::vec3(x1, k11, z1), glm::vec3(x0, k01, z1),
                     n, glm::vec4(x0 * ts, 0, 0, 0), glm::vec4(x1 * ts, 0, 0, 0),
                     glm::vec4(x1 * ts, k11 * ts, 0, 0), glm::vec4(x0 * ts, k01 * ts, 0, 0), FT_WALL);
            else if (k == 2) // -x 边
                quad(glm::vec3(x0, y00, z0), glm::vec3(x0, y01, z1), glm::vec3(x0, k01, z1), glm::vec3(x0, k00, z0),
                     n, glm::vec4(z0 * ts, 0, 0, 0), glm::vec4(z1 * ts, 0, 0, 0),
                     glm::vec4(z1 * ts, k01 * ts, 0, 0), glm::vec4(z0 * ts, k00 * ts, 0, 0), FT_WALL);
            else // +x 边
                quad(glm::vec3(x1, y10, z0), glm::vec3(x1, y11, z1), glm::vec3(x1, k11, z1), glm::vec3(x1, k10, z0),
                     n, glm::vec4(z0 * ts, 0, 0, 0), glm::vec4(z1 * ts, 0, 0, 0),
                     glm::vec4(z1 * ts, k11 * ts, 0, 0), glm::vec4(z0 * ts, k10 * ts, 0, 0), FT_WALL);
        }
    }
}

// 小地图网格：可行走格子+贴边墙条，顶点为 (x, z, type)
void Maze::buildMapMesh(std::vector<float>& V, std::vector<unsigned int>& I) const {
    V.clear(); I.clear();
    auto vert = [&](float x, float z, float t) -> unsigned int {
        unsigned int i = (unsigned int)(V.size() / 3);
        V.push_back(x); V.push_back(z); V.push_back(t);
        return i;
    };
    auto quad = [&](float ax, float az, float bx, float bz,
                    float cx, float cz, float dx, float dz, float t) {
        unsigned int a = vert(ax, az, t), b = vert(bx, bz, t), c = vert(cx, cz, t), d = vert(dx, dz, t);
        I.insert(I.end(), { a, b, c, a, c, d });
    };

    const float th = 0.35f;
    for (int cz = 0; cz < GH; cz++) for (int cx = 0; cx < GW; cx++) {
        const Cell& c = cells[id(cx, cz)];
        if (c.type == 0) continue;
        float x0 = cx * CELL, x1 = x0 + CELL, z0 = cz * CELL, z1 = z0 + CELL;
        quad(x0, z0, x1, z0, x1, z1, x0, z1, 0);
        static const int WDX[4] = { 0, 0, -1, 1 }, WDZ[4] = { -1, 1, 0, 0 };
        for (int k = 0; k < 4; k++) {
            int nx = cx + WDX[k], nz = cz + WDZ[k];
            if (inBounds(nx, nz) && cells[id(nx, nz)].type != 0) continue;
            if (k == 0)      quad(x0, z0, x1, z0, x1, z0 + th, x0, z0 + th, 1);
            else if (k == 1) quad(x0, z1 - th, x1, z1 - th, x1, z1, x0, z1, 1);
            else if (k == 2) quad(x0, z0, x0 + th, z0, x0 + th, z1, x0, z1, 1);
            else             quad(x1 - th, z0, x1, z0, x1, z1, x1 - th, z1, 1);
        }
    }
}

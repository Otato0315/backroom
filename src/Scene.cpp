#include "Scene.h"
#include <cstdlib>
#include <cmath>
#include <queue>

const float Maze::CELL = 4.0f;
const float Maze::STEP = 1.2f;
const float Maze::CEILH = 3.0f;
const float Maze::EYE = 1.7f;

namespace {
    inline int pickCarved(const std::vector<Cell>& cells, int gw, int gh) {
        for (int t = 0; t < 400; t++) {
            int i = std::rand() % (gw * gh);
            if (cells[i].type != 0) return i;
        }
        return -1;
    }
}

// 格子内局部坐标(lx,lz in 0..1)处的地面高度
float Maze::cornerY(const Cell& c, float lx, float lz) const {
    if (c.type == 1) return c.level * STEP;
    float t = c.rampDir == 0 ? lx : (c.rampDir == 1 ? 1.0f - lx
            : (c.rampDir == 2 ? lz : 1.0f - lz));
    return t * STEP;
}

float Maze::cellCeilY(const Cell& c) const {
    float m = cornerY(c, 0, 0);
    m = std::fmax(m, cornerY(c, 1, 0));
    m = std::fmax(m, cornerY(c, 0, 1));
    m = std::fmax(m, cornerY(c, 1, 1));
    return m + CEILH;
}

float Maze::floorAt(float x, float z) const {
    int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
    if (!inBounds(cx, cz)) return 0.0f;
    const Cell& c = cells[id(cx, cz)];
    if (c.type == 0) return 0.0f;
    if (c.type == 1) return c.level * STEP;
    return cornerY(c, x / CELL - cx, z / CELL - cz);
}

bool Maze::solid(float x, float z) const {
    int cx = (int)std::floor(x / CELL), cz = (int)std::floor(z / CELL);
    if (!inBounds(cx, cz)) return true;
    return cells[id(cx, cz)].type == 0;
}

bool Maze::tryGenerate(unsigned seed) {
    std::srand(seed);
    cells.assign(GW * GH, Cell());
    runs.clear();
    roomCenters.clear();

    auto carve = [&](int x, int z, int axis) {
        Cell& c = cells[id(x, z)];
        if (c.type == 0) c.type = 1;
        c.owner++;
        c.axes |= (axis == 0 ? 1 : 2);
    };

    // 1. 种子走廊
    {
        int axis = std::rand() % 2;
        int len = 7 + std::rand() % 6;
        RunInfo r{};
        if (axis == 0) { r = { 2 + std::rand() % (GW - len - 3), 2 + std::rand() % (GH - 4), 1, 0, len }; }
        else           { r = { 2 + std::rand() % (GW - 4), 2 + std::rand() % (GH - len - 3), 0, 1, len }; }
        for (int i = 0; i < r.len; i++) carve(r.x + r.dx * i, r.z + r.dz * i, axis);
        runs.push_back(r);
    }

    // 2. 其余走廊：从已挖开的格子出发，随机轴向+方向，保证与前文连通
    int branches = 0;
    int total = 7 + std::rand() % 3; // 至少7条，满足"不少于6条"
    for (int tries = 0; (int)runs.size() < total && tries < 60; tries++) {
        int ci = pickCarved(cells, GW, GH);
        if (ci < 0) break;
        int cx = ci % GW, cz = ci / GW;
        int axis = std::rand() % 2;
        int sign = (std::rand() % 2) ? 1 : -1;
        RunInfo r{ cx, cz, axis == 0 ? sign : 0, axis == 1 ? sign : 0, 0 };
        int want = 5 + std::rand() % 8;
        for (int i = 0; i < want; i++) {
            int nx = cx + r.dx * i, nz = cz + r.dz * i;
            if (nx < 1 || nz < 1 || nx > GW - 2 || nz > GH - 2) break;
            carve(nx, nz, axis);
            r.len = i + 1;
        }
        if (r.len >= 4) {
            runs.push_back(r);
            // 起点格在本走廊开挖前已存在(owner>1)且轴向不同 => 分支
            const Cell& oc = cells[id(cx, cz)];
            if (oc.owner > 1 && oc.axes == 3) branches++;
        }
    }
    if ((int)runs.size() < 6 || branches < 1) return false;

    // 3. 开1~2个房间（开阔区）
    int rooms = 0;
    int nrooms = 1 + std::rand() % 2;
    for (int k = 0; k < nrooms; k++) {
        int ci = pickCarved(cells, GW, GH);
        if (ci < 0) break;
        int cx = ci % GW, cz = ci / GW;
        int rw = 3 + std::rand() % 3, rh = 3 + std::rand() % 3;
        for (int x = cx - rw / 2; x <= cx + rw / 2; x++)
            for (int z = cz - rh / 2; z <= cz + rh / 2; z++)
                if (x >= 1 && z >= 1 && x <= GW - 2 && z <= GH - 2) {
                    carve(x, z, 0);
                    cells[id(x, z)].axes |= 3; // 房间按双向看待，形成开阔转角
                }
        roomCenters.push_back(glm::vec2((float)cx, (float)cz));
        rooms++;
    }

    // 4. 坡道：挑两条走廊的"独占段"，从中间某格开始整段抬高一个层高
    int ramps = 0;
    for (size_t ri = 0; ri < runs.size() && ramps < 2; ri++) {
        const RunInfo& r = runs[ri];
        int best = -1;
        for (int i = 2; i + 2 < r.len; i++) {
            bool ok = true;
            for (int j = i; j < r.len; j++) {
                const Cell& c = cells[id(r.x + r.dx * j, r.z + r.dz * j)];
                if (c.type != 1 || c.owner != 1 || c.level != 0) { ok = false; break; }
            }
            if (ok) { best = i; break; }
        }
        if (best < 0) continue;
        Cell& rc = cells[id(r.x + r.dx * best, r.z + r.dz * best)];
        rc.type = 2;
        rc.rampDir = r.dx == 1 ? 0 : (r.dx == -1 ? 1 : (r.dz == 1 ? 2 : 3));
        for (int j = best + 1; j < r.len; j++)
            cells[id(r.x + r.dx * j, r.z + r.dz * j)].level = 1;
        ramps++;
    }
    if (ramps < 2) return false;

    // 5. 校验：相邻平地格高度层必须一致（坡道除外），否则会出现无坡台阶
    for (int z = 0; z < GH; z++) for (int x = 0; x < GW; x++) {
        const Cell& c = cells[id(x, z)];
        if (c.type != 1) continue;
        static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
        for (int k = 0; k < 4; k++) {
            int nx = x + DX[k], nz = z + DZ[k];
            if (!inBounds(nx, nz)) continue;
            const Cell& n = cells[id(nx, nz)];
            if (n.type == 1 && n.level != c.level) return false;
        }
    }

    // 6. 出生点 + 洪水填充验证全图连通
    const RunInfo& r0 = runs[0];
    spawnYaw = std::atan2((double)r0.dz, (double)r0.dx) * 180.0 / 3.14159265;
    {
        float cxw = (r0.x + 0.5f) * CELL, czw = (r0.z + 0.5f) * CELL;
        spawn = glm::vec3(cxw, cells[id(r0.x, r0.z)].level * STEP + EYE, czw);
    }
    std::vector<char> vis(GW * GH, 0);
    std::queue<int> q;
    int floorCells = 0;
    for (int i = 0; i < GW * GH; i++) if (cells[i].type != 0) floorCells++;
    int start = id(r0.x, r0.z);
    q.push(start); vis[start] = 1;
    int reach = 0;
    static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    while (!q.empty()) {
        int i = q.front(); q.pop();
        reach++;
        int x = i % GW, z = i / GW;
        for (int k = 0; k < 4; k++) {
            int nx = x + DX[k], nz = z + DZ[k];
            if (!inBounds(nx, nz)) continue;
            int ni = id(nx, nz);
            if (vis[ni] || cells[ni].type == 0) continue;
            vis[ni] = 1; q.push(ni);
        }
    }
    if (reach != floorCells) return false;

    // 7. 荧光灯：沿走廊每隔3格装一盏
    lights.clear();
    for (const RunInfo& r : runs) {
        for (int j = 1; j < r.len; j += 3) {
            int x = r.x + r.dx * j, z = r.z + r.dz * j;
            Cell& c = cells[id(x, z)];
            if (c.type == 1 && !c.light) {
                c.light = 1;
                lights.push_back(glm::vec3((x + 0.5f) * CELL, cellCeilY(c) - 0.1f, (z + 0.5f) * CELL));
            }
        }
    }

    // 8. 统计校验：转角数量
    int corners = 0;
    for (const Cell& c : cells) if (c.type != 0 && c.axes == 3) corners++;
    if (corners < 3) return false;

    stats = { (int)seed, (int)runs.size(), corners, branches, ramps, rooms,
              floorCells, reach, (int)lights.size(), 0 };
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
        float top = cellCeilY(c);

        // 地板：法线取斜面几何法线
        {
            glm::vec3 ex(x1 - x0, y10 - y00, 0), ez(0, y01 - y00, z1 - z0);
            glm::vec3 n = glm::normalize(glm::cross(ex, ez));
            quad(glm::vec3(x0, y00, z0), glm::vec3(x1, y10, z0), glm::vec3(x1, y11, z1), glm::vec3(x0, y01, z1),
                 n,
                 glm::vec4(x0 * ts, z0 * ts, 0, 0), glm::vec4(x1 * ts, z0 * ts, 0, 0),
                 glm::vec4(x1 * ts, z1 * ts, 0, 0), glm::vec4(x0 * ts, z1 * ts, 0, 0), FT_FLOOR);
        }
        // 天花板
        quad(glm::vec3(x0, top, z0), glm::vec3(x1, top, z0), glm::vec3(x1, top, z1), glm::vec3(x0, top, z1),
             glm::vec3(0, -1, 0),
             glm::vec4(x0 * ts, z0 * ts, 0, 0), glm::vec4(x1 * ts, z0 * ts, 0, 0),
             glm::vec4(x1 * ts, z1 * ts, 0, 0), glm::vec4(x0 * ts, z1 * ts, 0, 0), FT_CEIL);
        // 荧光灯板：贴在天花板下一点，避免与天花板共面闪烁
        if (c.light) {
            float ly = top - 0.03f, cyx = (x0 + x1) * 0.5f, cyz = (z0 + z1) * 0.5f;
            float hw = 1.1f, hh = 0.35f;
            quad(glm::vec3(cyx - hw, ly, cyz - hh), glm::vec3(cyx + hw, ly, cyz - hh),
                 glm::vec3(cyx + hw, ly, cyz + hh), glm::vec3(cyx - hw, ly, cyz + hh),
                 glm::vec3(0, -1, 0),
                 glm::vec4(0, 0, 0, 0), glm::vec4(1, 0, 0, 0), glm::vec4(1, 1, 0, 0), glm::vec4(0, 1, 0, 0), FT_LIGHT);
        }

        // 四面墙：邻格为空就补墙，底部高度跟随本格地面角高
        static const int DX[4] = { 0, 0, -1, 1 }, DZ[4] = { -1, 1, 0, 0 };
        for (int k = 0; k < 4; k++) {
            int nx = cx + DX[k], nz = cz + DZ[k];
            if (inBounds(nx, nz) && cells[id(nx, nz)].type != 0) continue;
            glm::vec3 n(DX[k], 0, DZ[k]);
            if (k == 0) // -z 边
                quad(glm::vec3(x0, y00, z0), glm::vec3(x1, y10, z0), glm::vec3(x1, top, z0), glm::vec3(x0, top, z0),
                     n, glm::vec4(x0 * ts, 0, 0, 0), glm::vec4(x1 * ts, 0, 0, 0),
                     glm::vec4(x1 * ts, top * ts, 0, 0), glm::vec4(x0 * ts, top * ts, 0, 0), FT_WALL);
            else if (k == 1) // +z 边
                quad(glm::vec3(x0, y01, z1), glm::vec3(x1, y11, z1), glm::vec3(x1, top, z1), glm::vec3(x0, top, z1),
                     n, glm::vec4(x0 * ts, 0, 0, 0), glm::vec4(x1 * ts, 0, 0, 0),
                     glm::vec4(x1 * ts, top * ts, 0, 0), glm::vec4(x0 * ts, top * ts, 0, 0), FT_WALL);
            else if (k == 2) // -x 边
                quad(glm::vec3(x0, y00, z0), glm::vec3(x0, y01, z1), glm::vec3(x0, top, z1), glm::vec3(x0, top, z0),
                     n, glm::vec4(z0 * ts, 0, 0, 0), glm::vec4(z1 * ts, 0, 0, 0),
                     glm::vec4(z1 * ts, top * ts, 0, 0), glm::vec4(z0 * ts, top * ts, 0, 0), FT_WALL);
            else // +x 边
                quad(glm::vec3(x1, y10, z0), glm::vec3(x1, y11, z1), glm::vec3(x1, top, z1), glm::vec3(x1, top, z0),
                     n, glm::vec4(z0 * ts, 0, 0, 0), glm::vec4(z1 * ts, 0, 0, 0),
                     glm::vec4(z1 * ts, top * ts, 0, 0), glm::vec4(z0 * ts, top * ts, 0, 0), FT_WALL);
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

    const float th = 0.35f; // 地图墙厚
    for (int cz = 0; cz < GH; cz++) for (int cx = 0; cx < GW; cx++) {
        const Cell& c = cells[id(cx, cz)];
        if (c.type == 0) continue;
        float x0 = cx * CELL, x1 = x0 + CELL, z0 = cz * CELL, z1 = z0 + CELL;
        quad(x0, z0, x1, z0, x1, z1, x0, z1, 0);
        static const int DX[4] = { 0, 0, -1, 1 }, DZ[4] = { -1, 1, 0, 0 };
        for (int k = 0; k < 4; k++) {
            int nx = cx + DX[k], nz = cz + DZ[k];
            if (inBounds(nx, nz) && cells[id(nx, nz)].type != 0) continue;
            if (k == 0)      quad(x0, z0, x1, z0, x1, z0 + th, x0, z0 + th, 1);
            else if (k == 1) quad(x0, z1 - th, x1, z1 - th, x1, z1, x0, z1, 1);
            else if (k == 2) quad(x0, z0, x0 + th, z0, x0 + th, z1, x0, z1, 1);
            else             quad(x1 - th, z0, x1, z0, x1, z1, x1 - th, z1, 1);
        }
    }
}

#ifndef SCENE_H
#define SCENE_H

#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

// 面类型，片元着色器按这个编号选纹理
enum FaceType { FT_FLOOR = 0, FT_WALL = 1, FT_CEIL = 2, FT_LIGHT = 3 };

struct Cell {
    uint8_t type;    // 0=空地 1=地面 2=坡道
    uint8_t level;   // 平地高度层
    uint8_t rampDir; // 坡道升高方向 0:+x 1:-x 2:+z 3:-z
    uint8_t owner;   // 被几条走廊/房间覆盖（用于找独占段做坡道）
    uint8_t axes;    // 经过该格的走廊轴向位图，两位都有=转角/交汇
    uint8_t light;   // 顶上有荧光灯板
};

// 一条走廊：起点格 + 单位方向 + 长度
struct RunInfo { int x, z, dx, dz, len; };

struct MazeStats {
    int seed;
    int corridors;   // 走廊条数
    int corners;     // 转角/交汇格数
    int branches;    // 从既有走廊分出的支路数
    int ramps;       // 坡道数
    int rooms;       // 房间数
    int floorCells;  // 可行走格子总数
    int reachable;   // 洪水填充可达格子数
    int lights;      // 灯源数
    int attempts;    // 生成重试次数
};

class Maze {
public:
    static const int GW = 32, GH = 32;
    static const float CELL;   // 格子边长
    static const float STEP;   // 层高差
    static const float CEILH;  // 净高
    static const float EYE;    // 视高

    std::vector<Cell> cells;
    std::vector<glm::vec3> lights;     // 灯位置（世界坐标）
    std::vector<RunInfo> runs;         // 走廊列表，截图取景用
    std::vector<glm::vec2> roomCenters;// 房间中心格，截图取景用
    glm::vec3 spawn;
    float spawnYaw;
    MazeStats stats;

    bool generate(unsigned seedBase);
    void buildMesh(std::vector<float>& verts, std::vector<unsigned int>& idx) const;
    void buildMapMesh(std::vector<float>& verts, std::vector<unsigned int>& idx) const;

    float floorAt(float x, float z) const; // 世界坐标(x,z)处的地面高度
    int  id(int x, int y) const { return y * GW + x; }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < GW && y < GH; }
    bool solid(float x, float z) const;    // 该世界坐标是否落在墙/外界
    float cornerY(const Cell& c, float lx, float lz) const;
    float cellCeilY(const Cell& c) const;

private:
    bool tryGenerate(unsigned seed);
};

#endif

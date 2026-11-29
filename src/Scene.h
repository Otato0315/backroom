#ifndef SCENE_H
#define SCENE_H

#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

// 面类型，片元着色器按这个编号选纹理
enum FaceType { FT_FLOOR = 0, FT_WALL = 1, FT_CEIL = 2, FT_LIGHT = 3 };

struct Cell {
    uint8_t type;     // 0=空地 1=地面 2=坡道
    uint8_t level;    // 平地高度层
    uint8_t rampDir;  // 坡道升高方向 0:+x 1:-x 2:+z 3:-z
    uint8_t rampHalf; // 坡道分段 0=前半(0->0.5层) 1=后半(0.5->1层)
    uint8_t light;    // 顶上有荧光灯板
};

// 墙面恐怖标记：某格某朝向的墙上画抓痕或手印
struct WallMark { int x, z, dir, type; }; // dir同rampDir编码 type 0=抓痕 1=手印

struct MazeStats {
    int seed;
    int floorCells;  // 可行走格子总数
    int reachable;   // 洪水填充可达格子数
    int junctions;   // 三岔及以上路口数
    int deadEnds;    // 死胡同格数
    int ramps;       // 坡道段数
    int rooms;       // 房间数
    int lights;      // 灯源数
    int darkCells;   // 全黑区格子数
    int attempts;    // 生成重试次数
};

class Maze {
public:
    static const int GW = 41, GH = 41;
    static const float CELL;   // 格子边长
    static const float STEP;   // 层高差
    static const float CEILH;  // 净高
    static const float EYE;    // 视高

    std::vector<Cell> cells;
    std::vector<glm::vec3> lights;     // 全部灯位置（世界坐标）
    std::vector<WallMark> marks;       // 墙面标记列表
    std::vector<glm::vec2> roomCenters;// 房间中心格
    glm::vec3 spawn;
    float spawnYaw;
    glm::vec3 darkShot;                // 全黑区入口机位
    float darkYaw;
    glm::vec3 rampShot;                // 坡底机位
    float rampYaw;
    MazeStats stats;

    bool generate(unsigned seedBase);
    void buildMesh(std::vector<float>& verts, std::vector<unsigned int>& idx) const;
    void buildMapMesh(std::vector<float>& verts, std::vector<unsigned int>& idx) const;

    float floorAt(float x, float z) const; // 世界坐标(x,z)处的地面高度
    int  id(int x, int y) const { return y * GW + x; }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < GW && y < GH; }
    bool solid(float x, float z) const;    // 该世界坐标是否落在墙/外界
    float cornerY(const Cell& c, float lx, float lz) const;
    float ceilAt(float x, float z) const;  // 世界坐标(x,z)处的天花板高度(斜面连续)

private:
    bool tryGenerate(unsigned seed);
};

#endif

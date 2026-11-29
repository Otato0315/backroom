// Backrooms 后室低恐场景 —— 第一人称 OpenGL 3.3 Core
// 用法:
//   backrooms.exe                 正常运行(每次启动随机布局)
//   backrooms.exe --shots [seed]  截图模式: 在固定种子的布局里选6个机位各存一张BMP
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <Shader.h>
#include <Camera.h>
#include "Scene.h"

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>

int scrWidth = 1280, scrHeight = 720;
Camera camera(glm::vec3(0.0f));
float lastX = 640.0f, lastY = 360.0f;
bool firstMouse = true;

void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    scrWidth = width; scrHeight = height;
    glViewport(0, 0, width, height);
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn)
{
    float xpos = (float)xposIn, ypos = (float)yposIn;
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }
    camera.ProcessMouseMovement(xpos - lastX, lastY - ypos);
    lastX = xpos; lastY = ypos;
}

// ---------- 碰撞：玩家近似为半径0.33的圆，四角探点检测格子 ----------
bool collides(const Maze& m, float x, float z)
{
    const float r = 0.33f;
    return m.solid(x - r, z - r) || m.solid(x + r, z - r)
        || m.solid(x + r, z + r) || m.solid(x - r, z + r);
}

// 只取水平方向移动，y 贴地面高度，坡道自然上下
void moveCamera(const Maze& m, float fwd, float side, float dt)
{
    glm::vec3 front = camera.Front; front.y = 0.0f;
    front = glm::normalize(front);
    glm::vec3 right = glm::normalize(glm::cross(front, glm::vec3(0, 1, 0)));
    float sp = camera.MovementSpeed * dt;
    glm::vec3 move = front * (fwd * sp) + right * (side * sp);

    float nx = camera.Position.x + move.x;
    if (!collides(m, nx, camera.Position.z)) camera.Position.x = nx;
    float nz = camera.Position.z + move.z;
    if (!collides(m, camera.Position.x, nz)) camera.Position.z = nz;
    camera.Position.y = m.floorAt(camera.Position.x, camera.Position.z) + Maze::EYE;
}

void processInput(GLFWwindow* window, const Maze& m, float dt)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
    float fwd = 0, side = 0;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) fwd += 1;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) fwd -= 1;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) side += 1;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) side -= 1;
    if (fwd || side) moveCamera(m, fwd, side, dt);
}

// ---------- 灯光状态：坏灯频闪 + 偶发整体变暗(低恐) ----------
struct LightState {
    std::vector<char> broken;
    std::vector<float> on;
};

void initLightStates(LightState& ls, const Maze& m, unsigned seed)
{
    int count = (int)m.lights.size();
    ls.broken.resize(count);
    ls.on.assign(count, 1.0f);
    for (int i = 0; i < count; i++) {
        unsigned h = seed * 2654435761u + (unsigned)i * 97u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        ls.broken[i] = (h % 100u) < 22u; // 约22%的灯是坏灯
    }
}

void updateLightStates(LightState& ls, float t, float& dim, float tint[3])
{
    int count = (int)ls.on.size();
    for (int i = 0; i < count; i++) {
        if (ls.broken[i]) {
            float s = sinf(t * 11.0f + i * 7.0f) + sinf(t * 23.7f + i * 3.1f);
            ls.on[i] = (s > 1.3f) ? 0.12f : 0.85f + 0.1f * sinf(t * 3.0f + i);
        } else {
            ls.on[i] = 0.90f + 0.10f * sinf(t * 1.3f + i * 0.7f);
        }
    }
    // 每约53秒所有灯一起变暗4秒：是"变暗"不是"闪白"，不触发强恐
    dim = 1.0f;
    float ph = fmodf(t, 53.0f);
    if (ph > 49.0f) dim = 1.0f - 0.75f * sinf((ph - 49.0f) / 4.0f * 3.14159265f);
    // 整体色温极缓慢漂移
    tint[0] = 1.0f + 0.03f * sinf(t * 0.07f);
    tint[1] = 1.0f + 0.02f * sinf(t * 0.05f + 2.0f);
    tint[2] = 1.0f + 0.04f * sinf(t * 0.03f + 4.0f);
}

// ---------- BMP保存（截图模式用，24位，无外部库） ----------
bool saveBmp(const char* path, int w, int h)
{
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    int rowSize = (w * 3 + 3) / 4 * 4;
    int imgSize = rowSize * h;
    unsigned char hdr[54] = { 0 };
    hdr[0] = 'B'; hdr[1] = 'M';
    int fileSize = 54 + imgSize;
    hdr[2] = fileSize; hdr[3] = fileSize >> 8; hdr[4] = fileSize >> 16; hdr[5] = fileSize >> 24;
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = w; hdr[19] = w >> 8; hdr[20] = w >> 16; hdr[21] = w >> 24;
    hdr[22] = h; hdr[23] = h >> 8; hdr[24] = h >> 16; hdr[25] = h >> 24;
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = imgSize;
    f.write((char*)hdr, 54);
    std::vector<unsigned char> row(rowSize, 0);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char* s = &px[((size_t)y * w + x) * 3];
            row[x * 3 + 0] = s[2]; row[x * 3 + 1] = s[1]; row[x * 3 + 2] = s[0]; // RGB->BGR
        }
        f.write((char*)row.data(), rowSize);
    }
    return true;
}

int main(int argc, char** argv)
{
    bool shotMode = (argc > 1 && std::string(argv[1]) == "--shots");
    unsigned seed = shotMode
        ? (argc > 2 ? (unsigned)std::atoi(argv[2]) : 20251128u)
        : (unsigned)std::chrono::steady_clock::now().time_since_epoch().count();

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(scrWidth, scrHeight, "Backrooms", NULL, NULL);
    if (window == NULL) {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }
    glEnable(GL_DEPTH_TEST);

    Maze maze;
    if (!maze.generate(seed)) {
        std::cout << "Failed to generate maze" << std::endl;
        return -1;
    }
    const MazeStats& st = maze.stats;
    std::cout << "[maze] seed=" << (int)seed << " attempts=" << st.attempts << std::endl;
    std::cout << "[maze] floorCells=" << st.floorCells << " reachable=" << st.reachable
        << " junctions=" << st.junctions << " deadEnds=" << st.deadEnds << std::endl;
    std::cout << "[maze] ramps=" << st.ramps << " rooms=" << st.rooms
        << " lights=" << st.lights << " darkCells=" << st.darkCells << std::endl;

    // 主场景网格
    std::vector<float> verts;
    std::vector<unsigned int> indices;
    maze.buildMesh(verts, indices);
    std::cout << "[mesh] verts=" << verts.size() / 9 << " tris=" << indices.size() / 3 << std::endl;

    unsigned int VAO, VBO, EBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(8 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glBindVertexArray(0);

    // 小地图静态网格 + 动态层(底色/玩家标记)
    std::vector<float> mverts;
    std::vector<unsigned int> mindices;
    maze.buildMapMesh(mverts, mindices);
    unsigned int mapVAO, mapVBO, mapEBO, dynVAO, dynVBO;
    glGenVertexArrays(1, &mapVAO);
    glGenBuffers(1, &mapVBO);
    glGenBuffers(1, &mapEBO);
    glBindVertexArray(mapVAO);
    glBindBuffer(GL_ARRAY_BUFFER, mapVBO);
    glBufferData(GL_ARRAY_BUFFER, mverts.size() * sizeof(float), mverts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mapEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, mindices.size() * sizeof(unsigned int), mindices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
    glGenVertexArrays(1, &dynVAO);
    glGenBuffers(1, &dynVBO);

    Shader sceneShader("shaders/scene.vert", "shaders/scene.frag");
    Shader mapShader("shaders/map.vert", "shaders/map.frag");

    // 墙面标记上传一次
    sceneShader.use();
    {
        float mk[8 * 4] = { 0 };
        int nm = (int)maze.marks.size(); if (nm > 8) nm = 8;
        for (int i = 0; i < nm; i++) {
            mk[i * 4 + 0] = (float)maze.marks[i].x;
            mk[i * 4 + 1] = (float)maze.marks[i].z;
            mk[i * 4 + 2] = (float)maze.marks[i].dir;
            mk[i * 4 + 3] = (float)maze.marks[i].type;
        }
        glUniform4fv(glGetUniformLocation(sceneShader.ID, "uMarks"), 8, mk);
        glUniform1i(glGetUniformLocation(sceneShader.ID, "uMarkCount"), nm);
    }

    LightState ls;
    initLightStates(ls, maze, seed);
    GLint posLoc = glGetUniformLocation(sceneShader.ID, "uLightPos");
    GLint onLoc = glGetUniformLocation(sceneShader.ID, "uLightOn");
    GLint countLoc = glGetUniformLocation(sceneShader.ID, "uLightCount");
    GLint dimLoc = glGetUniformLocation(sceneShader.ID, "uDim");
    GLint tintLoc = glGetUniformLocation(sceneShader.ID, "uTint");
    GLint camLoc = glGetUniformLocation(sceneShader.ID, "uCamPos");

    camera = Camera(maze.spawn);
    camera.Yaw = maze.spawnYaw;
    camera.Pitch = 0.0f;
    camera.MovementSpeed = 3.2f;

    const float MAP_RANGE = 30.0f; // 小地图显示半径(米)
    const int MAP_PX = 240;

    // 每帧挑选距相机最近的32盏灯上传
    std::vector<int> lightOrder(maze.lights.size());
    std::vector<float> selPos(32 * 3), selOn(32);
    auto drawAll = [&](float t) {
        float dim; float tint[3];
        updateLightStates(ls, t, dim, tint);

        glClearColor(0.04f, 0.04f, 0.045f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // --- 主视图 ---
        sceneShader.use();
        glm::mat4 view = camera.GetViewMatrix();
        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom),
            (float)scrWidth / (float)scrHeight, 0.1f, 300.0f);
        sceneShader.setMat4("view", view);
        sceneShader.setMat4("projection", projection);

        std::iota(lightOrder.begin(), lightOrder.end(), 0);
        float px = camera.Position.x, pz = camera.Position.z;
        std::sort(lightOrder.begin(), lightOrder.end(), [&](int a, int b) {
            float dax = maze.lights[a].x - px, daz = maze.lights[a].z - pz;
            float dbx = maze.lights[b].x - px, dbz = maze.lights[b].z - pz;
            return dax * dax + daz * daz < dbx * dbx + dbz * dbz;
        });
        int nsel = std::min((int)lightOrder.size(), 32);
        for (int i = 0; i < nsel; i++) {
            int li = lightOrder[i];
            selPos[i * 3 + 0] = maze.lights[li].x;
            selPos[i * 3 + 1] = maze.lights[li].y;
            selPos[i * 3 + 2] = maze.lights[li].z;
            selOn[i] = ls.on[li];
        }
        glUniform3fv(posLoc, 32, selPos.data());
        glUniform1fv(onLoc, 32, selOn.data());
        glUniform1i(countLoc, nsel);
        glUniform1f(dimLoc, dim);
        glUniform3f(tintLoc, tint[0], tint[1], tint[2]);
        glUniform3f(camLoc, camera.Position.x, camera.Position.y, camera.Position.z);
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, (GLsizei)indices.size(), GL_UNSIGNED_INT, 0);

        // --- 右上角小地图 ---
        glViewport(scrWidth - MAP_PX - 12, scrHeight - MAP_PX - 12, MAP_PX, MAP_PX);
        glDisable(GL_DEPTH_TEST);
        mapShader.use();
        glUniform2f(glGetUniformLocation(mapShader.ID, "uCenter"),
            camera.Position.x, camera.Position.z);
        float scale = 1.0f / MAP_RANGE;
        glUniform1f(glGetUniformLocation(mapShader.ID, "uScale"), scale);

        glBindVertexArray(dynVAO);
        glBindBuffer(GL_ARRAY_BUFFER, dynVBO);
        float cx = camera.Position.x, cz = camera.Position.z;
        glm::vec2 f2 = glm::normalize(glm::vec2(camera.Front.x, camera.Front.z));
        glm::vec2 r2(-f2.y, f2.x);
        float dyn[9 * 3] = {
            // 底色(type 3) 两个三角形
            cx - MAP_RANGE, cz - MAP_RANGE, 3,   cx + MAP_RANGE, cz - MAP_RANGE, 3,   cx + MAP_RANGE, cz + MAP_RANGE, 3,
            cx - MAP_RANGE, cz - MAP_RANGE, 3,   cx + MAP_RANGE, cz + MAP_RANGE, 3,   cx - MAP_RANGE, cz + MAP_RANGE, 3,
            // 玩家标记(type 2)
            cx + f2.x * 3.4f, cz + f2.y * 3.4f, 2,
            cx - f2.x * 1.6f + r2.x * 2.0f, cz - f2.y * 1.6f + r2.y * 2.0f, 2,
            cx - f2.x * 1.6f - r2.x * 2.0f, cz - f2.y * 1.6f - r2.y * 2.0f, 2,
        };
        glBufferData(GL_ARRAY_BUFFER, sizeof(dyn), dyn, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glBindVertexArray(mapVAO);
        glDrawElements(GL_TRIANGLES, (GLsizei)mindices.size(), GL_UNSIGNED_INT, 0);

        // 玩家标记最后画，避免被地板盖住
        glBindVertexArray(dynVAO);
        glDrawArrays(GL_TRIANGLES, 6, 3);
        glBindVertexArray(0);

        glEnable(GL_DEPTH_TEST);
        glViewport(0, 0, scrWidth, scrHeight);
    };

    if (shotMode) {
        struct View { glm::vec3 pos; float yaw; float pitch = 0.0f; };
        std::vector<View> views;

        views.push_back({ maze.spawn, maze.spawnYaw }); // 1 出生点路口

        { View v2{ maze.rampShot, maze.rampYaw }; v2.pitch = 8.0f; views.push_back(v2); } // 2 坡底仰视

        // 3 三岔路口
        {
            bool found = false;
            static const int DX4[4] = { 1, -1, 0, 0 }, DZ4[4] = { 0, 0, 1, -1 };
            for (int i = 0; i < Maze::GW * Maze::GH && !found; i++) {
                if (maze.cells[i].type != 1) continue;
                int x = i % Maze::GW, z = i / Maze::GW;
                int nb = 0, fx = 1, fz = 0;
                for (int s = 0; s < 4; s++) {
                    int nx2 = x + DX4[s], nz2 = z + DZ4[s];
                    if (maze.inBounds(nx2, nz2) && maze.cells[maze.id(nx2, nz2)].type != 0) {
                        nb++;
                        if (nb == 1) { fx = DX4[s]; fz = DZ4[s]; }
                    }
                }
                if (nb >= 3) {
                    float vx = (x + 0.5f) * Maze::CELL, vz = (z + 0.5f) * Maze::CELL;
                    views.push_back({ glm::vec3(vx, maze.floorAt(vx, vz) + Maze::EYE, vz),
                                      (float)(std::atan2(fz, fx) * 180.0 / 3.14159265) });
                    found = true;
                }
            }
        }
        // 4 房间
        if (!maze.roomCenters.empty()) {
            glm::vec2 rc = maze.roomCenters[0];
            float vx = (rc.x + 0.5f) * Maze::CELL, vz = (rc.y + 0.5f) * Maze::CELL;
            views.push_back({ glm::vec3(vx, maze.floorAt(vx, vz) + Maze::EYE, vz), maze.spawnYaw });
        }
        // 5 全黑区入口，朝黑暗里看
        if (maze.stats.darkCells > 0)
            views.push_back({ maze.darkShot, maze.darkYaw });
        // 6 标记墙：站到画了抓痕/手印的墙前
        if (!maze.marks.empty()) {
            const WallMark& wm = maze.marks[0];
            static const int DX4[4] = { 1, -1, 0, 0 }, DZ4[4] = { 0, 0, 1, -1 };
            int dx = DX4[wm.dir], dz = DZ4[wm.dir];
            float vx = (wm.x + 0.5f) * Maze::CELL + dx * 1.0f;
            float vz = (wm.z + 0.5f) * Maze::CELL + dz * 1.0f;
            views.push_back({ glm::vec3(vx, maze.floorAt(vx, vz) + Maze::EYE, vz),
                              (float)(std::atan2(dz, dx) * 180.0 / 3.14159265) });
        }

        std::system("if not exist build\\shots mkdir build\\shots");
        for (size_t v = 0; v < views.size(); v++) {
            camera.Position = views[v].pos;
            camera.Yaw = views[v].yaw;
            camera.Pitch = views[v].pitch;
            camera.ProcessMouseMovement(0.0f, 0.0f); // 触发 Front/Right 重算
            firstMouse = true;
            for (int f = 0; f < 90; f++) { // 让频闪跑到不同相位再截
                drawAll((float)glfwGetTime());
                glfwSwapBuffers(window);
                glfwPollEvents();
            }
            char path[64];
            snprintf(path, sizeof(path), "build/shots/shot%d.bmp", (int)v + 1);
            saveBmp(path, scrWidth, scrHeight);
            std::cout << "[shot] saved " << path << std::endl;
        }
        glfwTerminate();
        return 0;
    }

    float lastFrame = 0.0f;
    int frames = 0;
    float fpsTimer = 0.0f;
    while (!glfwWindowShouldClose(window))
    {
        float t = (float)glfwGetTime();
        float dt = t - lastFrame;
        lastFrame = t;
        if (dt > 0.1f) dt = 0.1f;

        processInput(window, maze, dt);
        drawAll(t);

        // 标题栏周期刷新 FPS 与相机坐标
        frames++;
        fpsTimer += dt;
        if (fpsTimer >= 0.5f) {
            int fps = (int)(frames / fpsTimer);
            char title[128];
            snprintf(title, sizeof(title), "Backrooms | FPS %d | Pos (%.2f, %.2f, %.2f)",
                fps, camera.Position.x, camera.Position.y, camera.Position.z);
            glfwSetWindowTitle(window, title);
            frames = 0; fpsTimer = 0.0f;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glDeleteBuffers(1, &EBO);
    glfwTerminate();
    return 0;
}

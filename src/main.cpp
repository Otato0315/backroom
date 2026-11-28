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
    bool broken[32];
    float on[32];
};

void initLightStates(LightState& ls, const Maze& m, unsigned seed)
{
    int count = (int)m.lights.size();
    for (int i = 0; i < 32; i++) {
        unsigned h = seed * 2654435761u + (unsigned)i * 97u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        ls.broken[i] = (h % 100u) < 22u; // 约22%的灯是坏灯
        ls.on[i] = 1.0f;
    }
    (void)count;
}

void updateLightStates(LightState& ls, const Maze& m, float t, float& dim, float tint[3])
{
    int count = (int)m.lights.size();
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
    // 整体色温极缓慢漂移，营造不适但说不出原因的压抑感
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
    // glReadPixels首行是图像底部，BMP(正高度)首行也是底部，直接顺序写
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
    std::cout << "[maze] corridors=" << st.corridors << " corners=" << st.corners
        << " branches=" << st.branches << " ramps=" << st.ramps << " rooms=" << st.rooms << std::endl;
    std::cout << "[maze] floorCells=" << st.floorCells << " reachable=" << st.reachable
        << " lights=" << st.lights << std::endl;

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

    // 灯位置上传一次即可
    int lightCount = (int)maze.lights.size();
    if (lightCount > 32) lightCount = 32;
    sceneShader.use();
    GLint posLoc = glGetUniformLocation(sceneShader.ID, "uLightPos");
    std::vector<float> posArr(32 * 3, 0.0f);
    for (int i = 0; i < lightCount; i++) {
        posArr[i * 3 + 0] = maze.lights[i].x;
        posArr[i * 3 + 1] = maze.lights[i].y;
        posArr[i * 3 + 2] = maze.lights[i].z;
    }
    glUniform3fv(posLoc, 32, posArr.data());
    glUniform1i(glGetUniformLocation(sceneShader.ID, "uLightCount"), lightCount);

    LightState ls;
    initLightStates(ls, maze, seed);
    GLint onLoc = glGetUniformLocation(sceneShader.ID, "uLightOn");
    GLint dimLoc = glGetUniformLocation(sceneShader.ID, "uDim");
    GLint tintLoc = glGetUniformLocation(sceneShader.ID, "uTint");
    GLint camLoc = glGetUniformLocation(sceneShader.ID, "uCamPos");

    camera = Camera(maze.spawn);
    camera.Yaw = maze.spawnYaw;
    camera.Pitch = 0.0f;
    camera.MovementSpeed = 3.2f;

    const float MAP_RANGE = 26.0f; // 小地图显示半径(米)
    const int MAP_PX = 240;

    auto drawAll = [&](float t) {
        float dim; float tint[3];
        updateLightStates(ls, maze, t, dim, tint);

        glClearColor(0.04f, 0.04f, 0.045f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // --- 主视图 ---
        sceneShader.use();
        glm::mat4 view = camera.GetViewMatrix();
        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom),
            (float)scrWidth / (float)scrHeight, 0.1f, 300.0f);
        sceneShader.setMat4("view", view);
        sceneShader.setMat4("projection", projection);
        glUniform1fv(onLoc, 32, ls.on);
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

        // 动态层：底色大四边形 + 玩家三角标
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
        // 截图模式：6个机位，各渲染约1.5秒后保存BMP
        struct View { glm::vec3 pos; float yaw; };
        std::vector<View> views;

        views.push_back({ maze.spawn, maze.spawnYaw }); // 1 出生走廊

        // 2 上坡视角：找坡道格，站在低处一端朝坡上看
        for (int i = 0; i < Maze::GW * Maze::GH && views.size() < 2; i++) {
            const Cell& c = maze.cells[i];
            if (c.type != 2) continue;
            int cx = i % Maze::GW, cz = i / Maze::GW;
            int ddx = c.rampDir == 0 ? 1 : (c.rampDir == 1 ? -1 : 0);
            int ddz = c.rampDir == 2 ? 1 : (c.rampDir == 3 ? -1 : 0);
            float px = (cx - ddx + 0.5f) * Maze::CELL, pz = (cz - ddz + 0.5f) * Maze::CELL;
            views.push_back({ glm::vec3(px, maze.floorAt(px, pz) + Maze::EYE, pz),
                              (float)(std::atan2(ddz, ddx) * 180.0 / 3.14159265) });
        }
        // 3 转角：找一个轴向混合且被多条走廊覆盖的格子
        for (int i = 0; i < Maze::GW * Maze::GH && views.size() < 3; i++) {
            const Cell& c = maze.cells[i];
            if (c.type == 1 && c.axes == 3 && c.owner >= 2) {
                int cx = i % Maze::GW, cz = i / Maze::GW;
                float px = (cx + 0.5f) * Maze::CELL, pz = (cz + 0.5f) * Maze::CELL;
                views.push_back({ glm::vec3(px, maze.floorAt(px, pz) + Maze::EYE, pz), 0.0f });
            }
        }
        // 4 房间
        if (!maze.roomCenters.empty() && views.size() < 4) {
            glm::vec2 rc = maze.roomCenters[0];
            float px = (rc.x + 0.5f) * Maze::CELL, pz = (rc.y + 0.5f) * Maze::CELL;
            views.push_back({ glm::vec3(px, maze.floorAt(px, pz) + Maze::EYE, pz), maze.spawnYaw });
        }
        // 5 最长走廊(看雾的纵深)
        {
            int bi = 0;
            for (int i = 1; i < (int)maze.runs.size(); i++)
                if (maze.runs[i].len > maze.runs[bi].len) bi = i;
            const RunInfo& r = maze.runs[bi];
            float px = (r.x + 0.5f) * Maze::CELL, pz = (r.z + 0.5f) * Maze::CELL;
            views.push_back({ glm::vec3(px, maze.floorAt(px, pz) + Maze::EYE, pz),
                              (float)(std::atan2(r.dz, r.dx) * 180.0 / 3.14159265) });
        }
        // 6 下坡视角：站上坡道顶端往回看
        for (int i = 0; i < Maze::GW * Maze::GH && views.size() < 6; i++) {
            const Cell& c = maze.cells[i];
            if (c.type != 2) continue;
            int cx = i % Maze::GW, cz = i / Maze::GW;
            int ddx = c.rampDir == 0 ? 1 : (c.rampDir == 1 ? -1 : 0);
            int ddz = c.rampDir == 2 ? 1 : (c.rampDir == 3 ? -1 : 0);
            float px = (cx + ddx + 0.5f) * Maze::CELL, pz = (cz + ddz + 0.5f) * Maze::CELL;
            views.push_back({ glm::vec3(px, maze.floorAt(px, pz) + Maze::EYE, pz),
                              (float)(std::atan2(-ddz, -ddx) * 180.0 / 3.14159265) });
        }

        std::system("if not exist build\\shots mkdir build\\shots");
        for (size_t v = 0; v < views.size(); v++) {
            camera.Position = views[v].pos;
            camera.Yaw = views[v].yaw;
            camera.Pitch = 0.0f;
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
    float fpsTimer = 0.0f, lastT = 0.0f;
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

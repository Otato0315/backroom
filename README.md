# Backrooms 后室低恐场景（计算机图形图像处理上机作业）

C++ + OpenGL 3.3 Core Profile，使用 GLAD / GLFW / GLM，无游戏引擎、无外部图片模型音频。

## 运行

```bat
build.bat
build\bin\backrooms.exe
```

- WASD 移动，鼠标转视角，ESC 退出
- 每次启动随机生成布局（走廊数、转角、分支、坡道、连通性均通过程序校验）
- `backrooms.exe --shots [种子]` 为截图模式，在固定种子布局的 6 个机位输出 BMP

## 环境要求

- Visual Studio 2022（MSVC v143 + Windows SDK）
- `libs/glfw3.lib` 已随仓库提供；如需重编：CMake 配置 `glfw-3.4` 源码后 Release 构建
- 包含目录：`include/`（GLFW、glad、KHR、glm）；链接库：`glfw3.lib opengl32.lib gdi32.lib user32.lib shell32.lib`
- `build.bat` 内 vcvars64.bat 路径按本机 VS 安装位置调整

## 目录结构

```
src/        main.cpp、Scene.h/cpp（生成器+网格）、glad.c
include/    第三方头文件 + 老师提供的 Shader.h、Camera.h
libs/       glfw3.lib
shaders/    scene.vert / scene.frag / map.vert / map.frag（运行时从磁盘读取）
docs/       项目说明文档（md + docx）与场景截图
build.bat   命令行编译脚本
```

## 作业约束对照

| 约束 | 实现 |
|---|---|
| 着色器独立文件 | `shaders/` 四个文件，磁盘读取编译 |
| 无外部素材 | 墙纸/地毯/天花板/灯板纹理全部为着色器内程序化噪声与周期函数 |
| 随机布局 | 41x41 格子，DFS 完美迷宫+环路+房间，约 870 地面格、160+ 路口、2 段双格缓坡，洪水填充验证连通 |
| 第一人称+碰撞 | WASD+鼠标，圆形探点查格子，地面高度连续插值 |
| 雾 | 指数雾，密度 0.055 |
| 光照 | 与场景灯板一一对应的点光源数组，随距离衰减 |
| HUD | 标题栏每 0.5s 刷新 FPS 与相机坐标；右上角正交小地图 |
| 低恐 | 坏灯频闪、周期整体变暗、色温漂移、雾限视野、墙面抓痕/手印、地面积水反光、全黑死胡同区；无强闪无血腥 |

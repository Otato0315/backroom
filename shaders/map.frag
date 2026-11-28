#version 330 core

in float Type;
out vec4 FragColor;

void main()
{
    vec3 c;
    if (Type < 0.5)      c = vec3(0.42, 0.38, 0.22); // 可行走地面
    else if (Type < 1.5) c = vec3(0.12, 0.11, 0.09); // 墙
    else if (Type < 2.5) c = vec3(0.95, 0.30, 0.25); // 玩家标记
    else                 c = vec3(0.05, 0.05, 0.04); // 地图底色
    FragColor = vec4(c, 1.0);
}

#version 330 core

layout (location = 0) in vec3 aPos; // x=世界x z=世界z y=类型

uniform vec2 uCenter; // 小地图中心(玩家位置)
uniform float uScale;

out float Type;

void main()
{
    Type = aPos.z;
    gl_Position = vec4((aPos.xy - uCenter) * uScale, 0.0, 1.0);
}

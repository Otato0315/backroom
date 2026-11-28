#version 330 core

in vec3 FragPos;
in vec3 Normal;
in vec2 UV;
in float Type;

uniform vec3  uCamPos;
uniform vec3  uLightPos[32];
uniform float uLightOn[32];   // 每盏灯当前亮度(频闪/坏灯)，0=灭
uniform int   uLightCount;
uniform float uDim;           // 全局调暗系数(低恐:偶发整体变暗)
uniform vec3  uTint;          // 缓慢漂移的整体色偏(低恐)
uniform float uTime;

out vec4 FragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x),
               mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 4; i++) { v += a * vnoise(p); p *= 2.03; a *= 0.5; }
    return v;
}

void main()
{
    vec3 n = normalize(Normal);
    vec3 base;

    if (Type < 0.5) {
        // 地毯：值噪声斑驳 + 稀疏织纹
        float nz = fbm(UV * 6.0);
        base = mix(vec3(0.40, 0.33, 0.17), vec3(0.58, 0.50, 0.28), nz);
        float weave = step(0.97, fract(UV.x * 16.0)) + step(0.97, fract(UV.y * 16.0));
        base *= 1.0 - 0.12 * min(weave, 1.0);
    } else if (Type < 1.5) {
        // 墙纸：竖条纹 + 大面污渍 + 墙脚磨损
        float s = fract(UV.x * 10.0);
        float stripe = mix(1.0, 0.86, smoothstep(0.0, 0.08, s) * smoothstep(0.5, 0.42, s));
        base = vec3(0.70, 0.64, 0.40) * stripe;
        float stain = fbm(UV * 3.0 + 7.0);
        base *= mix(1.0, 0.70, smoothstep(0.55, 0.85, stain));
        base *= mix(0.82, 1.0, smoothstep(0.0, 0.35, UV.y));
    } else if (Type < 2.5) {
        // 天花板：矿棉板网格
        vec2 g = abs(fract(UV * 4.0) - 0.5);
        float line = 1.0 - smoothstep(0.44, 0.5, max(g.x, g.y));
        base = mix(vec3(0.55, 0.55, 0.50), vec3(0.33, 0.33, 0.30), line * 0.8);
        base *= 0.94 + 0.06 * fbm(UV * 8.0);
    } else {
        // 荧光灯板：中心亮边缘暗，亮度跟随该灯开关状态
        vec2 e = abs(UV - 0.5) * 2.0;
        float core = 1.0 - smoothstep(0.15, 1.0, max(e.x, e.y));
        float on = 1.0; float bd = 1e9;
        for (int i = 0; i < 32; i++) {
            if (i >= uLightCount) break;
            float d = distance(FragPos.xz, uLightPos[i].xz);
            if (d < bd) { bd = d; on = uLightOn[i]; }
        }
        vec3 c = vec3(1.0, 0.98, 0.88) * (0.20 + 0.80 * core) * on * uDim;
        FragColor = vec4(c * uTint, 1.0);
        return;
    }

    // 环境光很低，主要靠荧光灯点光源
    vec3 lit = base * 0.07;
    for (int i = 0; i < 32; i++) {
        if (i >= uLightCount) break;
        vec3 d = uLightPos[i] - FragPos;
        float dist = length(d);
        vec3 ldir = d / max(dist, 0.001);
        float att = 1.0 / (1.0 + 0.05 * dist + 0.09 * dist * dist); // 距离衰减
        float nl = max(dot(n, ldir), 0.0);
        lit += base * vec3(1.0, 0.95, 0.75) * (0.85 * nl + 0.20) * att * uLightOn[i] * uDim;
    }

    // 指数雾：能见度压得很短，转角后面看不见
    float fd = length(FragPos - uCamPos);
    float fog = 1.0 - exp(-pow(fd * 0.055, 2.0));
    lit = mix(lit, vec3(0.085, 0.078, 0.055), fog);

    FragColor = vec4(lit * uTint, 1.0);
}

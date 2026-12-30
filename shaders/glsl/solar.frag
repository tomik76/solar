#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    vec4 lightDir; // xyz = dir toward light, w > 0.5 => point light at (0,0,0)
} ubo;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) flat in int inUnlit;

layout(location = 0) out vec4 outFragColor;

void main() {
    if (inUnlit == 1) {
        outFragColor = inColor;
        return;
    }

    vec3 N = normalize(inWorldNormal);
    vec3 L = (ubo.lightDir.w > 0.5)
        ? normalize(-inWorldPos)
        : normalize(ubo.lightDir.xyz);

    float ndl = max(dot(N, L), 0.0);
    float ambient = (ubo.lightDir.w > 0.5) ? 0.22 : 0.34;

    vec3 camPos = inverse(ubo.view)[3].xyz;
    vec3 V = normalize(camPos - inWorldPos);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 24.0) * 0.20;

    vec3 lit = inColor.rgb * (ambient + ndl * 0.85) + vec3(spec);
    outFragColor = vec4(lit, inColor.a);
}

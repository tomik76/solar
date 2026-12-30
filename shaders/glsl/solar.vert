#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    vec4 lightDir; // xyz = dir toward light, w = mode (1.0 Strategic, 0.0 Surface/EVA)
    vec4 fogColor; // rgb = horizon/fog color, w = fog density (0 = off)
    vec4 params;   // x = simTime, y = planetSeed, z = focusX, w = focusZ
    vec4 params2;  // x = showTacGrid, y = glowScale, z = cloudSeaMode, w = unused
} ubo;

layout(push_constant) uniform PushConsts {
    mat4 model;
    vec4 color; // rgb = base color; a < 0 unlit (alpha = -a); 0..1 standard lit; >= 2.0 procedural matId
} pc;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec3 outObjPos;
layout(location = 3) out vec4 outColor;
layout(location = 4) flat out int outMatId;

void main() {
    vec4 worldPos = pc.model * vec4(inPos, 1.0);
    outWorldPos = worldPos.xyz;

    if (pc.color.a >= 13.5 && pc.color.a <= 14.5) {
        // Particle quad batch: uv packed in inNormal.xy, brightness in inNormal.z
        outMatId = 14;
        outObjPos = inNormal;
        outWorldNormal = vec3(0.0, 1.0, 0.0);
        outColor = vec4(pc.color.rgb, 1.0);
    } else if (pc.color.a < 0.0) {
        outMatId = -1;
        outObjPos = inPos;
        mat3 normalMat = transpose(inverse(mat3(pc.model)));
        outWorldNormal = normalize(normalMat * inNormal);
        outColor = vec4(pc.color.rgb, clamp(-pc.color.a, 0.0, 1.0));
    } else if (pc.color.a >= 1.9) {
        outMatId = int(floor(pc.color.a + 0.5));
        outObjPos = inPos;
        mat3 normalMat = transpose(inverse(mat3(pc.model)));
        outWorldNormal = normalize(normalMat * inNormal);
        outColor = vec4(pc.color.rgb, 1.0);
    } else {
        outMatId = 0;
        outObjPos = inPos;
        mat3 normalMat = transpose(inverse(mat3(pc.model)));
        outWorldNormal = normalize(normalMat * inNormal);
        outColor = pc.color;
    }

    gl_Position = ubo.proj * ubo.view * worldPos;
}

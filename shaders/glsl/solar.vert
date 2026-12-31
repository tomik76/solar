#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    mat4 lightSpaceVP;
    vec4 lightDir;
    vec4 fogColor;
    vec4 params;
    vec4 params2;
    vec4 spotPos;
    vec4 spotDir;
    vec4 anomalyPos[4];
} ubo;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 color;
    vec4 matParams;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec3 outObjPos;
layout(location = 3) out vec2 outUV;
layout(location = 4) out vec4 outColor;
layout(location = 5) out vec4 outMatParams;
layout(location = 6) out vec4 outShadowCoord;
layout(location = 7) out vec3 outObjLightDir;

void main() {
    vec4 wp = pc.model * vec4(inPos, 1.0);
    mat3 invModel = inverse(mat3(pc.model));
    mat3 normalMat = transpose(invModel);

    vec3 worldL = (ubo.lightDir.w > 0.5)
        ? normalize(-wp.xyz)
        : normalize(ubo.lightDir.xyz);

    outWorldPos = wp.xyz;
    outWorldNormal = normalize(normalMat * inNormal);
    outObjPos = inPos;
    outUV = inUV;
    outColor = pc.color;
    outMatParams = pc.matParams;
    outShadowCoord = ubo.lightSpaceVP * wp;
    outObjLightDir = normalize(invModel * worldL);

    gl_Position = ubo.proj * ubo.view * wp;
}

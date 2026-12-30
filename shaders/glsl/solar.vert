#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    vec4 lightDir; // xyz = direction toward light (or ambient dir), w > 0.5 => point light at origin (Strategic)
} ubo;

layout(push_constant) uniform PushConsts {
    mat4 model;
    vec4 color; // rgb = base color, a < 0 => unlit/emissive (alpha 1), else lit with alpha = color.a
} pc;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec4 outColor;
layout(location = 3) flat out int outUnlit;

void main() {
    vec4 worldPos = pc.model * vec4(inPos, 1.0);
    outWorldPos = worldPos.xyz;
    // Uniform/mild non-uniform scale safe normal matrix (for flat rings normal is (0,1,0))
    mat3 normalMat = transpose(inverse(mat3(pc.model)));
    outWorldNormal = normalize(normalMat * inNormal);
    outUnlit = (pc.color.a < 0.0) ? 1 : 0;
    outColor = vec4(pc.color.rgb, (pc.color.a < 0.0) ? 1.0 : pc.color.a);
    gl_Position = ubo.proj * ubo.view * worldPos;
}

#version 450

layout(set = 0, binding = 0) uniform UBO {
    mat4 view;
    mat4 proj;
    mat4 lightSpaceVP;
    mat4 reflVP;
    vec4 lightDir;
    vec4 fogColor;
    vec4 params;
    vec4 params2;
    vec4 spotPos;
    vec4 spotDir;
    vec4 reflClip;
    vec4 anomalyPos[4];
} ubo;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 color;
    vec4 matParams;
} pc;

layout(location = 0) in vec3 inPos;

void main() {
    gl_Position = ubo.lightSpaceVP * pc.model * vec4(inPos, 1.0);
}

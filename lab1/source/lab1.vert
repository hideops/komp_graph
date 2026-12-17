#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inColor;

layout(set = 0, binding = 0) uniform ObjectUBO {
    mat4 mvp;
    vec4 tint;
} obj;

layout(location = 0) out vec3 vColor;

void main() {
    gl_Position = obj.mvp * vec4(inPos, 1.0);
    vColor = inColor * obj.tint.rgb;
}

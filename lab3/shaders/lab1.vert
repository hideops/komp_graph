#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(set = 0, binding = 0) uniform ObjectUBO {
    mat4 mvp;
    mat4 model;
    vec4 tint;
    vec4 lightPos;
    vec4 viewPos;
    mat4 lightVP;
} obj;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 uv;
layout(location = 3) out vec4 tint;
layout(location = 4) out vec3 lightPosition;
layout(location = 5) out vec3 viewPosition;
layout(location = 6) out vec4 shadowPosition;

void main() {
    vec4 world = obj.model * vec4(inPosition, 1.0);
    gl_Position = obj.mvp * vec4(inPosition, 1.0);
    worldPosition = world.xyz;
    worldNormal = normalize(mat3(transpose(inverse(obj.model))) * inNormal);
    uv = inUV;
    tint = obj.tint;
    lightPosition = obj.lightPos.xyz;
    viewPosition = obj.viewPos.xyz;
    shadowPosition = obj.lightVP * world;
}

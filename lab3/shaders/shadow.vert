#version 450
layout(location = 0) in vec3 inPosition;
layout(push_constant) uniform ShadowPush {
    mat4 lightVP;
    mat4 model;
} pushData;
void main() {
    gl_Position = pushData.lightVP * pushData.model * vec4(inPosition, 1.0);
}

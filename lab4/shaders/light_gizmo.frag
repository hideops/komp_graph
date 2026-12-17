#version 450

layout(location = 0) in vec3 gizmoColor;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(gizmoColor, 1.0);
}
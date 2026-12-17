#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;

layout(set = 0, binding = 0) uniform SceneUBO {
    mat4 viewProj;
    vec4 cameraPos;     
    vec4 ambient;        
    vec4 dirLightDir;    
    vec4 dirLightColor;  
    ivec4 counts;       
} scene;


layout(set = 1, binding = 0) uniform ModelUBO {
    mat4 model;
    mat4 normalMat;      
    vec4 albedo;         
    vec4 specular;       
} mdl;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;

void main() {
    vec4 wp = mdl.model * vec4(inPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = mat3(mdl.normalMat) * inNormal;
    gl_Position = scene.viewProj * wp;
}

#version 450
layout(location=0) in vec3 inPosition;
layout(location=1) in vec3 inColor;
layout(location=2) in vec3 inNormal;
layout(location=3) in vec2 inUV;
layout(location=0) out vec3 fragNormal;
layout(location=1) out vec3 fragWorldPos;
layout(location=2) out vec2 fragUV;
layout(set=0,binding=0) uniform SceneData {
 mat4 viewProjection; mat4 shadowVP[2]; vec4 cameraPosition; vec4 lightDirection;
 vec4 lightColorIntensity; vec4 ambient;
} scene;
layout(set=1,binding=0) uniform ObjectData {
 mat4 model; vec4 tint; vec4 albedo; vec4 specular;
} objectData;
void main() {
 vec4 world=objectData.model*vec4(inPosition,1.0);
 gl_Position=scene.viewProjection*world;
 fragWorldPos=world.xyz;
 fragNormal=normalize(transpose(inverse(mat3(objectData.model)))*inNormal);
 fragUV=inUV;
}

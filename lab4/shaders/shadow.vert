#version 450
layout(location=0) in vec3 inPosition;
layout(set=0,binding=0) uniform SceneData {
 mat4 viewProjection; mat4 shadowVP[2]; vec4 cameraPosition; vec4 lightDirection;
 vec4 lightColorIntensity; vec4 ambient;
} scene;
layout(set=1,binding=0) uniform ObjectData {
 mat4 model; vec4 tint; vec4 albedo; vec4 specular;
} objectData;
layout(push_constant) uniform PushConstants { mat4 reserved; vec4 params; } pc;
void main(){
 int light=int(pc.params.w+0.5);
 gl_Position=scene.shadowVP[light]*objectData.model*vec4(inPosition,1.0);
}

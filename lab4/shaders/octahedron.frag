#version 450
layout(location=0) in vec3 fragNormal;
layout(location=1) in vec3 fragWorldPos;
layout(location=2) in vec2 fragUV;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform SceneData {
 mat4 viewProjection; mat4 shadowVP[2]; vec4 cameraPosition; vec4 lightDirection;
 vec4 lightColorIntensity; vec4 ambient;
} scene;
layout(set=0,binding=1,std430) readonly buffer PointLights {
 uint count; uint padding0; uint padding1; uint padding2; vec4 points[];
} pointLights;
layout(set=0,binding=2,std430) readonly buffer SpotLights {
 uint count; uint padding0; uint padding1; uint padding2; vec4 spots[];
} spotLights;
layout(set=1,binding=0) uniform ObjectData {
 mat4 model; vec4 tint; vec4 albedo; vec4 specular;
} objectData;
layout(set=0,binding=3) uniform sampler2DShadow sunShadowMap;
layout(set=0,binding=4) uniform sampler2DShadow spotShadowMap;
layout(set=1,binding=1) uniform sampler2D albedoTexture;
layout(set=1,binding=2) uniform sampler2D specularTexture;
layout(set=1,binding=3) uniform sampler2D emissiveTexture;
// Same 80-byte push-constant range as light-gizmo pipeline.
// params: x=enabled, y=time, z=strength, w=reserved
layout(push_constant) uniform PushConstants { mat4 reserved; vec4 params; } pc;
float shadowVisibility(mat4 vp,sampler2DShadow sm){
 // Artistic experiment: reverse floor shadow direction around each octahedron.
 // Floor remains visible; only its shadow sampling coordinates are mirrored.
 vec3 shadowSamplePos = fragWorldPos;
 bool onFloor = abs(fragWorldPos.y + 0.85) < 0.002 && abs(normalize(fragNormal).y) > 0.99;
 if (onFloor) {
     float objectCenterX = fragWorldPos.x < 0.0 ? -1.15 : 1.15;
     shadowSamplePos.x = 2.0 * objectCenterX - fragWorldPos.x;
     shadowSamplePos.z = -fragWorldPos.z;
 }
 vec4 p=vp*vec4(shadowSamplePos,1.0);
 if(p.w<=0.0)return 1.0;
 vec3 q=p.xyz/p.w;
 vec2 uv=q.xy*0.5+0.5;
 if(uv.x<0.0||uv.x>1.0||uv.y<0.0||uv.y>1.0||q.z<0.0||q.z>1.0)return 1.0;
 return texture(sm,vec3(uv,q.z));
}
void main() {
 vec2 uv=fragUV;
 vec3 sampled=texture(albedoTexture,uv).rgb;
if (pc.params.x > 0.5) {
    float t = pc.params.y;
    vec2 movingUV = uv + vec2(t * 0.2, 0.0);
    vec3 second = texture(albedoTexture, movingUV * 1.8).rgb;
    sampled = second;
}
 vec3 base=sampled*objectData.tint.rgb*objectData.albedo.rgb;
 vec3 specMask=texture(specularTexture,uv).rgb*objectData.specular.rgb;
 vec3 emission=texture(emissiveTexture,uv).rgb*2.5;
 vec3 N=normalize(fragNormal);
 if (!gl_FrontFacing){
   N = -N;
 }
 vec3 V=normalize(scene.cameraPosition.xyz-fragWorldPos);
 vec3 L=normalize(-scene.lightDirection.xyz);
 float ndl=max(dot(N,L),0.0);
 float spec=ndl>0.0?pow(max(dot(N,normalize(L+V)),0.0),objectData.specular.w):0.0;
 vec3 light=scene.lightColorIntensity.rgb*scene.lightColorIntensity.a;
 float sunVis=(int(pc.params.w+0.5)&1)!=0?shadowVisibility(scene.shadowVP[0],sunShadowMap):1.0;
 vec3 result=base*scene.ambient.rgb+sunVis*light*(base*ndl+specMask*spec);
 for(uint i=0u;i<min(pointLights.count,32u);++i) {
   vec3 pos=pointLights.points[i*2u].xyz;
   vec3 color=pointLights.points[i*2u+1u].rgb;
   float intensity=pointLights.points[i*2u+1u].a;
   vec3 offset=pos-fragWorldPos;
   float dist2=max(dot(offset,offset),0.01);
   vec3 PL=normalize(offset);
   float pd=max(dot(N,PL),0.0);
   float ps=pd>0.0?pow(max(dot(N,normalize(PL+V)),0.0),objectData.specular.w):0.0;
   result+=color*(intensity/dist2)*(base*pd+specMask*ps);
 }
 for(uint i=0u;i<min(spotLights.count,16u);++i) {
   vec3 pos=spotLights.spots[i*3u].xyz;
   float intensity=spotLights.spots[i*3u].w;
   vec3 dir=normalize(spotLights.spots[i*3u+1u].xyz);
   float cosInner=spotLights.spots[i*3u+1u].w;
   vec3 color=spotLights.spots[i*3u+2u].rgb;
   float cosOuter=spotLights.spots[i*3u+2u].w;
   vec3 offset=pos-fragWorldPos;
   float dist2=max(dot(offset,offset),0.01);
   vec3 SL=normalize(offset);
   float cone=smoothstep(cosOuter,cosInner,dot(-SL,dir));
   float sd=max(dot(N,SL),0.0);
   float ss=sd>0.0?pow(max(dot(N,normalize(SL+V)),0.0),objectData.specular.w):0.0;
   float spotVis=(i==0u && pc.params.w>=2.0)?shadowVisibility(scene.shadowVP[1],spotShadowMap):1.0;
   result+=spotVis*color*(intensity*cone/dist2)*(base*sd+specMask*ss);
 }
 outColor=vec4(result+emission,1.0);
}

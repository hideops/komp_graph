#version 450

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 0) out vec4 outColor;

struct PointLight {
    vec4 position;   
    vec4 color;      
};

struct SpotLight {
    vec4 position;   
    vec4 direction; 
    vec4 color;     
    vec4 cone;       
};

layout(set = 0, binding = 0) uniform SceneUBO {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 dirLightDir;
    vec4 dirLightColor;
    ivec4 counts;
} scene;


layout(set = 0, binding = 1, std430) readonly buffer PointLights { PointLight pointLights[]; };
layout(set = 0, binding = 2, std430) readonly buffer SpotLights  { SpotLight  spotLights[];  };

layout(set = 1, binding = 0) uniform ModelUBO {
    mat4 model;
    mat4 normalMat;
    vec4 albedo;
    vec4 specular;
} mdl;


vec3 blinnPhong(vec3 N, vec3 V, vec3 L, vec3 radiance) {
    float ndl = max(dot(N, L), 0.0);
    vec3 diffuse = mdl.albedo.rgb * ndl;

    vec3 H = normalize(L + V);                     
    float spec = ndl > 0.0 ? pow(max(dot(N, H), 0.0), mdl.specular.w) : 0.0;

    return (diffuse + mdl.specular.rgb * spec) * radiance;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(scene.cameraPos.xyz - vWorldPos);

    vec3 color = scene.ambient.rgb * mdl.albedo.rgb;

    vec3 Ld = normalize(-scene.dirLightDir.xyz);
    color += blinnPhong(N, V, Ld, scene.dirLightColor.rgb * scene.dirLightColor.w);

    for (int i = 0; i < scene.counts.x; ++i) {
        PointLight l = pointLights[i];
        vec3 toLight = l.position.xyz - vWorldPos;
        float d2 = dot(toLight, toLight);
        vec3 L = toLight * inversesqrt(d2);
        float att = 1.0 / max(d2, 0.01);
        color += blinnPhong(N, V, L, l.color.rgb * l.color.w * att);
    }

    for (int i = 0; i < scene.counts.y; ++i) {
        SpotLight l = spotLights[i];
        vec3 toLight = l.position.xyz - vWorldPos;
        float d2 = dot(toLight, toLight);
        vec3 L = toLight * inversesqrt(d2);
        float att = 1.0 / max(d2, 0.01);

        float cosAngle = dot(-L, normalize(l.direction.xyz)); 
        float cone = smoothstep(l.cone.y, l.cone.x, cosAngle);

        color += blinnPhong(N, V, L, l.color.rgb * l.color.w * att * cone);
    }

    outColor = vec4(color, 1.0);
}

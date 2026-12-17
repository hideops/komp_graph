#version 450

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 tint;
layout(location = 4) in vec3 lightPosition;
layout(location = 5) in vec3 viewPosition;
layout(location = 6) in vec4 shadowPosition;

layout(set = 0, binding = 1) uniform sampler2D albedoMap;
layout(set = 0, binding = 2) uniform sampler2D specularMap;
layout(set = 0, binding = 3) uniform sampler2D emissiveMap;
layout(set = 0, binding = 4) uniform sampler2DShadow shadowMap;

layout(push_constant) uniform Effects {
    float time;
    int advancedSampling;
    float modulation;
    float padding;
} effects;

layout(location = 0) out vec4 outColor;

void main() {
    vec2 baseUV = uv;
    vec3 albedo = texture(albedoMap, baseUV).rgb;
    if (effects.advancedSampling != 0) {
        vec2 shifted = baseUV + vec2(sin(effects.time * 1.7 + baseUV.y * 5.0), cos(effects.time * 1.3 + baseUV.x * 6.0)) * 0.06;
        vec3 secondSample = texture(albedoMap, shifted * 1.7).rgb;
        vec3 thirdSample = texture(albedoMap, baseUV * 2.3 + vec2(effects.time * 0.1, -effects.time * 0.08)).rgb;
        float wave = 0.5 + 0.5 * sin(effects.time * 2.0 + baseUV.x * 10.0 + baseUV.y * 8.0);
        albedo = mix(albedo, secondSample, wave * effects.modulation);
        albedo = mix(albedo, thirdSample, 0.18);
        albedo *= vec3(0.85 + 0.15 * sin(effects.time + baseUV.x * 7.0), 0.9 + 0.1 * cos(effects.time * 1.2), 1.0);
    }
    albedo *= tint.rgb;
    vec3 n = normalize(worldNormal);
    vec3 l = normalize(lightPosition - worldPosition);
    vec3 v = normalize(viewPosition - worldPosition);
    vec3 h = normalize(l + v);
    float diff = max(dot(n,l),0.0);
    float specStrength = texture(specularMap,baseUV).r;
    float spec = pow(max(dot(n,h),0.0),48.0) * specStrength;

    float shadow = 1.0;
    if (shadowPosition.w > 0.0) {
        vec3 projected = shadowPosition.xyz / shadowPosition.w;
        vec2 shadowUV = projected.xy * 0.5 + 0.5;
        if (all(greaterThanEqual(shadowUV, vec2(0.0))) && all(lessThanEqual(shadowUV, vec2(1.0))) && projected.z >= 0.0 && projected.z <= 1.0) {
            shadow = texture(shadowMap, vec3(shadowUV, projected.z - 0.0015));
        }
    }
    vec3 ambient = albedo * 0.16;
    vec3 diffuse = albedo * diff * 0.85 * shadow;
    vec3 specular = vec3(spec * 0.9 * shadow);
    vec3 emissive = texture(emissiveMap,baseUV).rgb;
    outColor = vec4(ambient + diffuse + specular + emissive,1.0);
}

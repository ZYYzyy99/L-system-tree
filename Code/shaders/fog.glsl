uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uFogHeight;
uniform float uMistTime;
uniform float uMistAmount;
uniform vec3 uMistWind;
uniform sampler3D uVolume;
uniform mat4 uLightSpace;

// Periodic 3D noise advected in world space. Fine eddies drift at a
// different velocity, so the banks change shape as they pass the tree.
float mistAt(vec3 p) {
    vec3 q = (p - uMistWind * uMistTime) * vec3(0.017, 0.056, 0.023);
    float n = textureLod(uVolume, q + vec3(0.41, 0.27, 0.52), 0.0).r;
    float fine = textureLod(uVolume, q.zxy * 2.65 + vec3(0.0, 0.013, 0.008) * uMistTime, 0.0).r;
    float y = max(p.y, 0.0) / uFogHeight;
    float wisps = textureLod(uVolume, q.yzx * 5.8 - vec3(0.009, 0.0, 0.023) * uMistTime, 0.0).r;
    float field = n + 0.49 * (fine - 0.5) + 0.23 * (wisps - 0.5) - 0.18 * y * y;
    return smoothstep(0.43, 0.71, field) * (1.0 - smoothstep(0.75, 1.55, y));
}

float mistLight(vec3 p) {
    if (uShadowEnabled == 0) return 1.0;
    // The sun has an orthographic shadow projection.
    vec3 uvz = (uLightSpace * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(uvz, vec3(0))) || any(greaterThan(uvz, vec3(1)))) return 1.0;
    return step(uvz.z - 0.001, textureLod(uShadowMap, uvz.xy, 0.0).r);
}

vec3 atmosphere(vec3 rgb, vec3 world) {
    if (uFogDensity <= 0.0) return rgb;
    float d = length(world - uCameraPos);
    vec3 ray = (world - uCameraPos) / max(d, 0.0001);
    // Broad aerial perspective starts behind the subject.
    float haze = uFogDensity * (0.075 * d + 2.75 * max(d - 22.0, 0.0));
    haze *= exp(-max(ray.y, 0.0) * 17.0);
    vec3 farColor = mix(rgb, uFogColor, 1.0 - exp(-haze));
    if (uMistAmount <= 0.0) return farColor;

    // Clip the view ray against the mist layer and the visible surface.
    float dy = abs(ray.y) < 0.00001 ? 0.00001 : ray.y;
    float a = -uCameraPos.y / dy;
    float b = (1.55 * uFogHeight - uCameraPos.y) / dy;
    float beginT = max(0.0, min(a,b));
    float endT = min(d, max(a,b));
    endT = min(endT, 55.0);
    if (endT <= beginT) return farColor;

    float stride = (endT - beginT) / 24.0;
    float jitter = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.005837))));
    vec3 light = vec3(0.0);
    float transmission = 1.0;
    float forward = pow(max(0.0, dot(ray, uLightDir)), 3.0);
    for (int i = 0; i < 24; ++i) {
        float t = beginT + (float(i) + 0.5 + 0.55 * (jitter - 0.5)) * stride;
        vec3 p = uCameraPos + ray * t;
        float density = mistAt(p) * (1.0 - smoothstep(14.0, 52.0, t));
        if (density < 0.005) continue;
        float sun = mistLight(p);
        float selfShade = mistAt(p + 0.85 * uLightDir);
        vec3 ambient = uFogColor * vec3(0.55, 0.62, 0.72);
        vec3 direct = vec3(0.50, 0.41, 0.30) * sun * (1.0 - 0.62 * selfShade) * (1.0 + forward);
        float alpha = 1.0 - exp(-density * stride * uFogDensity * uMistAmount * 21.0);
        light += transmission * alpha * (ambient + direct);
        transmission *= 1.0 - alpha;
        if (transmission < 0.012) break;
    }
    return light + farColor * transmission;
}

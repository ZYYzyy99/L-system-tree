uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uFogHeight;
uniform float uMistTime;
uniform float uMistAmount;
uniform float uMistRange;
uniform vec3 uMistWind;
uniform sampler3D uVolume;
uniform mat4 uLightSpace;

// 2-octave periodic 3D noise advected in world space: coarse banks + drifting eddies.
float mistAt(vec3 p) {
    vec3 q = (p - uMistWind * uMistTime) * vec3(0.022, 0.062, 0.026);
    float n = textureLod(uVolume, q + vec3(0.41, 0.27, 0.52), 0.0).r;
    float fine = textureLod(uVolume, q.zxy * 2.35 + vec3(0.0, 0.013, 0.008) * uMistTime, 0.0).r;
    float y = max(p.y, 0.0) / max(uFogHeight, 0.05);
    float field = n + 0.42 * (fine - 0.5) - 0.20 * y * y;
    return smoothstep(0.44, 0.72, field) * (1.0 - smoothstep(0.70, 1.50, y));
}

// Low-frequency 1-tap self-shadow along the sun direction.
float mistSelfShade(vec3 p) {
    vec3 q = (p + 0.90 * uLightDir - uMistWind * uMistTime) * vec3(0.022, 0.062, 0.026);
    float n = textureLod(uVolume, q + vec3(0.41, 0.27, 0.52), 0.0).r;
    return smoothstep(0.40, 0.72, n);
}

float mistLightAt(vec3 uvz) {
    if (uShadowEnabled == 0) return 1.0;
    if (any(lessThan(uvz, vec3(0.0))) || any(greaterThan(uvz, vec3(1.0)))) return 1.0;
    // 硬件 sampler2DShadow 2x2 双线性 PCF：雾内阴影过渡更柔和且无额外采样开销
    float lit = texture(uShadowMap, vec3(uvz.xy, uvz.z - 0.0015));
    return mix(0.35, 1.0, lit);
}

vec3 atmosphere(vec3 rgb, vec3 world) {
    if (uFogDensity <= 0.0) return rgb;
    float d = length(world - uCameraPos);
    vec3 ray = (world - uCameraPos) / max(d, 0.0001);

    // Analytic aerial perspective for distant horizon blending (zero raymarching cost).
    float range = max(uMistRange, 0.0);
    float hazeStart = max(range, 16.0);
    float haze = uFogDensity * (0.06 * d + 2.4 * max(d - hazeStart, 0.0));
    haze *= exp(-max(ray.y, 0.0) * 16.0);
    vec3 farColor = mix(rgb, uFogColor, 1.0 - exp(-haze));
    if (uMistAmount <= 0.0 || range <= 0.5) return farColor;

    // Intersect the view ray with the vertical mist slab y in [yMin, yTop] (covers terrain valleys).
    float yMin = -3.5;
    float yTop = 1.50 * uFogHeight;
    float yBegin = 0.0;
    float yEnd = d;
    if (abs(ray.y) < 1e-4) {
        if (uCameraPos.y < yMin || uCameraPos.y > yTop) return farColor;
    } else {
        float t0 = (yMin - uCameraPos.y) / ray.y;
        float t1 = (yTop - uCameraPos.y) / ray.y;
        yBegin = min(t0, t1);
        yEnd = max(t0, t1);
    }

    // Intersect the view ray with the local bounding cylinder |p.xz| <= range.
    vec2 ro = uCameraPos.xz;
    vec2 rd = ray.xz;
    float a = dot(rd, rd);
    float cBegin = 0.0;
    float cEnd = d;
    if (a < 1e-6) {
        if (dot(ro, ro) >= range * range) return farColor;
    } else {
        float b = dot(ro, rd);
        float c = dot(ro, ro) - range * range;
        float disc = b * b - a * c;
        if (disc <= 0.0) return farColor;
        float s = sqrt(disc);
        cBegin = (-b - s) / a;
        cEnd = (-b + s) / a;
    }

    float beginT = max(0.0, max(yBegin, cBegin));
    float endT = min(d, min(yEnd, cEnd));
    float marchLen = endT - beginT;
    if (marchLen <= 0.05) return farColor;

    // Adaptive step count (4..12) + full-interval IGN jitter to eliminate shadow slicing.
    int steps = clamp(int(ceil(marchLen * 0.45)), 4, 12);
    float stride = marchLen / float(steps);
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

    vec3 light = vec3(0.0);
    float transmission = 1.0;
    float forward = pow(max(0.0, dot(ray, uLightDir)), 3.0);
    vec3 ambientCol = uFogColor * vec3(0.55, 0.62, 0.72);
    vec3 directBase = uLightColor * vec3(0.34, 0.31, 0.27) * (1.0 + forward);
    float invRange = 1.0 / range;
    float stepCoeff = stride * uFogDensity * uMistAmount * 21.0;

    float tStart = beginT + jitter * stride;
    vec3 p = uCameraPos + ray * tStart;
    vec3 pStep = ray * stride;
    vec3 lsPos = (uLightSpace * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    vec3 lsStep = (uLightSpace * vec4(pStep, 0.0)).xyz * 0.5;

    for (int i = 0; i < steps; ++i) {
        float rNorm = length(p.xz) * invRange;
        float radial = 1.0 - smoothstep(0.45, 1.0, rNorm);
        float density = mistAt(p) * radial;
        if (density > 0.005) {
            float sun = mistLightAt(lsPos);
            float selfShade = mistSelfShade(p);
            vec3 direct = directBase * sun * (1.0 - 0.58 * selfShade);
            float alpha = 1.0 - exp(-density * stepCoeff);
            light += transmission * alpha * (ambientCol + direct);
            transmission *= 1.0 - alpha;
            if (transmission < 0.015) break;
        }
        p += pStep;
        lsPos += lsStep;
    }
    return light + farColor * transmission;
}

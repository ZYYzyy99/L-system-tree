uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uFogHeight;
uniform float uMistTime;
uniform float uMistAmount;
uniform float uMistRange;
uniform vec3 uMistWind;
uniform sampler3D uVolume;
uniform mat4 uLightSpace;
uniform float uGodRayStrength;
uniform float uShaftTop;
uniform float uShaftRadius;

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

// Henyey-Greenstein Mie forward scattering phase function.
float hgPhase(float cosTheta, float g) {
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 0.035);
    return (1.0 - g2) / (12.5663706 * pow(denom, 1.5));
}

// True 3D shadow-map volumetric crepuscular light shafts (God Rays) streaming through canopy gaps.
vec3 computeGodRays(vec3 ray, float d, float jitter) {
    if (uGodRayStrength <= 0.001 || uShadowEnabled == 0) return vec3(0.0);

    float cosT = dot(ray, uLightDir);
    float phase = 0.40 * hgPhase(cosT, 0.50) + 0.60 * hgPhase(cosT, 0.80);
    // 低仰角（日出/日落/秋冬）斜射光束更具穿透力
    float lowSunBoost = mix(1.48, 0.88, smoothstep(0.18, 0.68, uLightDir.y));
    float gain = phase * lowSunBoost * uGodRayStrength;
    if (gain < 0.008) return vec3(0.0);

    // 将光束积分限制在树冠与投影走廊的紧凑包围圆柱内，保证高精度且极低开销
    float yMin = -1.5;
    float yTop = max(uShaftTop, 4.0);
    float yBegin = 0.0;
    float yEnd = d;
    if (abs(ray.y) < 1e-4) {
        if (uCameraPos.y < yMin || uCameraPos.y > yTop) return vec3(0.0);
    } else {
        float t0 = (yMin - uCameraPos.y) / ray.y;
        float t1 = (yTop - uCameraPos.y) / ray.y;
        yBegin = min(t0, t1);
        yEnd = max(t0, t1);
    }

    float R = max(uShaftRadius, 6.0);
    vec2 ro = uCameraPos.xz;
    vec2 rd = ray.xz;
    float a = dot(rd, rd);
    float cBegin = 0.0;
    float cEnd = d;
    if (a < 1e-6) {
        if (dot(ro, ro) >= R * R) return vec3(0.0);
    } else {
        float b = dot(ro, rd);
        float c = dot(ro, ro) - R * R;
        float disc = b * b - a * c;
        if (disc <= 0.0) return vec3(0.0);
        float s = sqrt(disc);
        cBegin = (-b - s) / a;
        cEnd = (-b + s) / a;
    }

    float beginT = max(0.8, max(yBegin, cBegin));
    float endT = min(min(d, 28.0), min(yEnd, cEnd));
    float len = endT - beginT;
    if (len <= 0.12) return vec3(0.0);

    int steps = clamp(int(ceil(len * 1.15)), 10, 18);
    float stride = len / float(steps);
    vec3 p = uCameraPos + ray * (beginT + jitter * stride);
    vec3 pStep = ray * stride;
    vec3 lsPos = (uLightSpace * vec4(p, 1.0)).xyz * 0.5 + 0.5;
    vec3 lsStep = (uLightSpace * vec4(pStep, 0.0)).xyz * 0.5;

    float accum = 0.0;
    float weightSum = 0.0;
    float invR2 = 1.0 / (R * R);
    float tCur = beginT + jitter * stride;
    for (int i = 0; i < steps; ++i) {
        if (all(greaterThanEqual(lsPos, vec3(0.0))) && all(lessThanEqual(lsPos, vec3(1.0)))) {
            float lit = texture(uShadowMap, vec3(lsPos.xy, lsPos.z - 0.0012));
            // 距相机近处柔和淡入，避免把前景树叶蒙上一层白雾；穿过树冠与投影走廊时充分累积
            float nearFade = smoothstep(1.2, 5.2, tCur);
            float rFade = exp(-dot(p.xz, p.xz) * invR2 * 2.6);
            float hFade = smoothstep(-1.5, 0.15, p.y) * (1.0 - smoothstep(yTop * 0.58, yTop, p.y));
            float w = nearFade * rFade * hFade;
            accum += lit * w;
            weightSum += w;
        }
        p += pStep;
        lsPos += lsStep;
        tCur += stride;
    }

    if (weightSum <= 1e-4) return vec3(0.0);
    // 适度拉开受光束与阴影条带的对比度，让穿过叶隙的丁达尔光柱边界更清晰
    float litRatio = accum / weightSum;
    float contrastShaft = pow(clamp(litRatio, 0.0, 1.0), 1.35) * (weightSum * stride);
    float shaft = contrastShaft * gain * 0.115;
    float k = 1.0 - exp(-shaft);
    return clamp(uLightColor * k * 0.58, 0.0, 0.78);
}

vec3 atmosphere(vec3 rgb, vec3 world) {
    if (uFogDensity <= 0.0 && uGodRayStrength <= 0.001) return rgb;
    float d = length(world - uCameraPos);
    vec3 ray = (world - uCameraPos) / max(d, 0.0001);
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

    vec3 outColor = rgb;

    if (uFogDensity > 0.0) {
        // Analytic aerial perspective for distant horizon blending (zero raymarching cost).
        float range = max(uMistRange, 0.0);
        float hazeStart = max(range, 16.0);
        float haze = uFogDensity * (0.06 * d + 2.4 * max(d - hazeStart, 0.0));
        haze *= exp(-max(ray.y, 0.0) * 16.0);
        vec3 farColor = mix(rgb, uFogColor, 1.0 - exp(-haze));
        outColor = farColor;

        if (uMistAmount > 0.0 && range > 0.5) {
            // Intersect the view ray with the vertical mist slab y in [yMin, yTop] (covers terrain valleys).
            float yMin = -3.5;
            float yTop = 1.50 * uFogHeight;
            float yBegin = 0.0;
            float yEnd = d;
            bool hit = true;
            if (abs(ray.y) < 1e-4) {
                if (uCameraPos.y < yMin || uCameraPos.y > yTop) hit = false;
            } else {
                float t0 = (yMin - uCameraPos.y) / ray.y;
                float t1 = (yTop - uCameraPos.y) / ray.y;
                yBegin = min(t0, t1);
                yEnd = max(t0, t1);
            }

            // Intersect the view ray with the local bounding cylinder |p.xz| <= range.
            float cBegin = 0.0;
            float cEnd = d;
            if (hit) {
                vec2 ro = uCameraPos.xz;
                vec2 rd = ray.xz;
                float a = dot(rd, rd);
                if (a < 1e-6) {
                    if (dot(ro, ro) >= range * range) hit = false;
                } else {
                    float b = dot(ro, rd);
                    float c = dot(ro, ro) - range * range;
                    float disc = b * b - a * c;
                    if (disc <= 0.0) {
                        hit = false;
                    } else {
                        float s = sqrt(disc);
                        cBegin = (-b - s) / a;
                        cEnd = (-b + s) / a;
                    }
                }
            }

            if (hit) {
                float beginT = max(0.0, max(yBegin, cBegin));
                float endT = min(d, min(yEnd, cEnd));
                float marchLen = endT - beginT;
                if (marchLen > 0.05) {
                    // Adaptive step count (4..12) + full-interval IGN jitter to eliminate shadow slicing.
                    int steps = clamp(int(ceil(marchLen * 0.45)), 4, 12);
                    float stride = marchLen / float(steps);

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
                    outColor = light + farColor * transmission;
                }
            }
        }
    }

    // 柔和滤色混合（Screen Blend）叠加穿过树冠的体积光束，暗部通透、亮部不过曝
    if (uGodRayStrength > 0.001) {
        vec3 beam = computeGodRays(ray, d, jitter);
        outColor = outColor + beam * (1.0 - outColor);
    }
    return outColor;
}

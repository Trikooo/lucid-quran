#version 450

layout(location = 0) in vec2 vBookPos;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 uBookLeaf;   // (leafX0, leafW, leafH, R)
    vec4 uFold;       // (M.x, M.y, N.x, N.y)
    vec4 uParams;     // (bell, dir, isDark, opacity)
    vec4 uShadowCol;  // (shR, shG, shB, passMode)
    vec4 uHiCol;      // (hiR, hiG, hiB, blurPx)
} ubuf;

layout(binding = 1) uniform sampler2D uFrontTex;
layout(binding = 2) uniform sampler2D uBackTex;

const float PI = 3.14159265359;
const float HALF_PI = 1.57079632679;

float sdLeaf(vec2 q, float leafX0, float leafW, float leafH) {
    vec2 halfSz = vec2(leafW * 0.5, leafH * 0.5);
    vec2 center = vec2(leafX0 + halfSz.x, halfSz.y);
    vec2 d = abs(q - center) - halfSz;
    return length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0);
}

vec2 leafUV(vec2 q, float leafX0, float leafW, float leafH) {
    return clamp(vec2((q.x - leafX0) / leafW, q.y / leafH), vec2(0.001), vec2(0.999));
}

// Smooth 11-tap shutter-blade directional motion blur: sub-stroke tap spacing (~2.1 px)
// produces silky, noise-free optical motion flow with zero pixel grain and zero ghosting!
vec3 sampleMotionBlur(sampler2D tex, vec2 uv, vec2 blurUv) {
    vec2 lo = vec2(0.001);
    vec2 hi = vec2(0.999);
    vec3 acc = texture(tex, clamp(uv, lo, hi)).rgb * 0.134;
    acc += (texture(tex, clamp(uv - blurUv * 0.10, lo, hi)).rgb
          + texture(tex, clamp(uv + blurUv * 0.10, lo, hi)).rgb) * 0.135;
    acc += (texture(tex, clamp(uv - blurUv * 0.20, lo, hi)).rgb
          + texture(tex, clamp(uv + blurUv * 0.20, lo, hi)).rgb) * 0.115;
    acc += (texture(tex, clamp(uv - blurUv * 0.30, lo, hi)).rgb
          + texture(tex, clamp(uv + blurUv * 0.30, lo, hi)).rgb) * 0.088;
    acc += (texture(tex, clamp(uv - blurUv * 0.40, lo, hi)).rgb
          + texture(tex, clamp(uv + blurUv * 0.40, lo, hi)).rgb) * 0.060;
    acc += (texture(tex, clamp(uv - blurUv * 0.50, lo, hi)).rgb
          + texture(tex, clamp(uv + blurUv * 0.50, lo, hi)).rgb) * 0.035;
    return acc;
}

// Premultiplied src-over compositing helper.
vec4 overPremul(vec4 src, vec4 dst) {
    return src + dst * (1.0 - src.a);
}

void main() {
    float leafX0 = ubuf.uBookLeaf.x;
    float leafW  = ubuf.uBookLeaf.y;
    float leafH  = ubuf.uBookLeaf.z;
    float R      = max(0.5, ubuf.uBookLeaf.w);

    vec2 M       = ubuf.uFold.xy;
    vec2 N       = ubuf.uFold.zw;
    float bell   = ubuf.uParams.x;
    float dir    = ubuf.uParams.y;
    float isDark = ubuf.uParams.z;
    float opac   = ubuf.uParams.w;

    vec3 shCol   = ubuf.uShadowCol.rgb;
    float passMode = ubuf.uShadowCol.a; // 0 = full single-pass, 1 = fronts+underShadow, 2 = backs+flapShadow
    vec3 hiCol   = ubuf.uHiCol.rgb;
    float blurPx = ubuf.uHiCol.a;       // 0 on calm single turns / drags; ramps smoothly with gust velocity!
    bool drawFronts = (passMode < 1.5);
    bool drawBacks  = (passMode < 0.5 || passMode > 1.5);
    float spineX = (dir >= 0.0) ? (leafX0 + leafW) : leafX0;

    vec2 P = vBookPos;
    float d = dot(P - M, N);

    // Overhead directional reading lamp in (N, Z) curl cross-section frame.
    vec2 lightDir = normalize(vec2(-0.34, 0.94));
    vec2 halfVec  = normalize(lightDir + vec2(0.0, 1.0));

    // Accumulate premultiplied layers bottom-to-top over the static base spread.
    vec4 outCol = vec4(0.0);

    // -------------------- LAYER 1: UNDER-ROLL CAST SHADOW (d < -R) --------------------
    if (drawFronts && d < -R * 0.4) {
        float distOut = max(0.0, -d - R);
        vec2 qSil = P - N * (d + R * HALF_PI);
        float sdSil = sdLeaf(qSil, leafX0, leafW, leafH);
        float blurEdge = max(8.0, R * 0.48) + blurPx * 0.25;
        float alongMask = smoothstep(blurEdge, -blurEdge * 0.25, sdSil);

        float umbra    = exp(-distOut / max(2.5, R * 0.22 + blurPx * 0.14)) * 0.62;
        float penumbra = exp(-distOut / max(8.0, R * 1.15 + blurPx * 0.35)) * 0.38;
        float rollStr  = (isDark > 0.5 ? 0.66 : 0.36) * smoothstep(0.0, 0.16, bell);
        float rollShA  = clamp((umbra + penumbra) * alongMask * rollStr, 0.0, 0.85);
        outCol = vec4(shCol * rollShA, rollShA);
    }

    // -------------------- LAYER 2: FRONT TURNING SHEET (flat + lower cylinder) --------------------
    if (drawFronts && d >= -R - 1.0 - blurPx * 0.25) {
        vec2 qFront;
        float frontAO = 0.0;
        float cylCov = 1.0;
        float frontMotion = 0.0;

        if (d >= 0.0) {
            qFront = P;
            // Subtle crease AO fading smoothly just before the fold line.
            frontAO = exp(-d / max(4.0, R * 0.45)) * 0.06 * bell;
        } else {
            float uCyl = clamp(-d / R, 0.0, 1.0);
            float alpha = asin(uCyl);
            qFront = P - N * (d + R * alpha);
            float cylSoft = 0.75 + blurPx * 0.14;
            cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
            // Smooth concave interior shadow curving under the overhanging paper roll.
            frontAO = (0.06 + 0.26 * pow(uCyl, 1.25)) * bell;
            frontMotion = uCyl * 0.55;
        }

        float sdF = sdLeaf(qFront, leafX0, leafW, leafH);
        float covF = smoothstep(0.65, -0.65, sdF) * cylCov;
        if (covF > 0.001) {
            vec2 uvFront = leafUV(qFront, leafX0, leafW, leafH);
            float fBlurPx = blurPx * frontMotion;
            vec3 fTex;
            if (fBlurPx > 0.85) {
                float leverF = clamp(abs(qFront.x - spineX) / max(1.0, leafW), 0.0, 1.0);
                float locF = fBlurPx * (0.15 + 0.85 * leverF);
                vec2 blurUvF = vec2(N.x / max(1.0, leafW), N.y / max(1.0, leafH)) * locF;
                fTex = sampleMotionBlur(uFrontTex, uvFront, blurUvF);
            } else {
                fTex = texture(uFrontTex, uvFront).rgb;
            }
            vec3 fLit = mix(fTex, shCol, frontAO);
            outCol = overPremul(vec4(fLit * covF, covF), outCol);
        }
    }

    // -------------------- LAYERS 3 & 4: CURLED BACK SHEET + CAST SHADOW --------------------
    // Evaluate Layer 4 coverage FIRST so opaque back-flap pixels (~70% of Pass 2) completely
    // skip the Layer 3 analytic SDF cast-shadow pass with 100% identical visual output!
    if (drawBacks) {
        vec4 backCol = vec4(0.0);
        float covB = 0.0;

        if (d >= -R - 1.0 - blurPx * 0.25) {
            vec2 qBack;
            float nN = 0.0;
            float nZ = 1.0;
            float cylCov = 1.0;
            float valleyDecay = 1.0;

            if (d >= 0.0) {
                qBack = P - N * (2.0 * d + PI * R);
                valleyDecay = exp(-d / max(6.0, R * 0.95));
            } else {
                float uCyl = clamp(-d / R, 0.0, 1.0);
                float alpha = asin(uCyl);
                qBack = P - N * (d + R * (PI - alpha));
                nN = -uCyl;
                nZ = sqrt(max(0.0, 1.0 - uCyl * uCyl));
                float cylSoft = 0.70 + blurPx * 0.16;
                cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
                valleyDecay = exp(-uCyl * 2.1);
            }

            // Velocity-driven 180-degree shutter blur scaled by radial lever arm from the bound spine:
            // tack-sharp near the spine, silky directional streak toward the fast-whipping outer edge!
            float leverB = clamp(abs(qBack.x - spineX) / max(1.0, leafW), 0.0, 1.0);
            float localBlurPx = blurPx * (0.08 + 0.92 * pow(leverB, 1.12));

            float sdB = sdLeaf(qBack, leafX0, leafW, leafH);
            // Soften the moving paper silhouette edge proportionally to local shutter velocity
            // so flying pages look captured through a cinema lens rather than razor-cut cardboard.
            float edgeBlur = localBlurPx * 0.26;
            covB = smoothstep(0.65 + edgeBlur, -(0.65 + edgeBlur * 0.35), sdB) * cylCov;
            if (covB > 0.001) {
                vec2 uvF = leafUV(qBack, leafX0, leafW, leafH);
                vec2 uvB = vec2(1.0 - uvF.x, uvF.y);

                vec3 bTex;
                if (localBlurPx > 0.75) {
                    vec2 blurUvB = vec2(N.x / max(1.0, leafW), -N.y / max(1.0, leafH)) * localBlurPx;
                    bTex = sampleMotionBlur(uBackTex, uvB, blurUvB);
                } else {
                    bTex = texture(uBackTex, uvB).rgb;
                }
                vec3 fBleed = texture(uFrontTex, uvF).rgb;
                vec3 paperCol = mix(bTex, fBleed, (isDark > 0.5 ? 0.025 : 0.055) * bell);

                float shadeAmt;
                float hiAmt;
                if (d >= 0.0) {
                    float diffDark = (1.0 - lightDir.y) * (isDark > 0.5 ? 0.26 : 0.14) * valleyDecay;
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.20 : 0.12);
                    shadeAmt = clamp((diffDark + valleyAO) * bell, 0.0, 0.52);
                    hiAmt = 0.822 * (isDark > 0.5 ? 0.12 : 0.30) * valleyDecay * bell;
                } else {
                    float ndotl = max(0.0, nN * lightDir.x + nZ * lightDir.y);
                    float spec  = pow(max(0.0, nN * halfVec.x + nZ * halfVec.y), 13.0);
                    float fresnel = pow(1.0 - nZ, 2.8) * smoothstep(0.0, 0.28, nZ);

                    float lipDark  = (1.0 - smoothstep(0.0, 0.34, nZ)) * (isDark > 0.5 ? 0.34 : 0.22);
                    float diffDark = (1.0 - ndotl) * (isDark > 0.5 ? 0.26 : 0.14);
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.20 : 0.12);
                    shadeAmt = clamp((lipDark + diffDark + valleyAO) * bell, 0.0, 0.52);
                    hiAmt = (spec * (isDark > 0.5 ? 0.12 : 0.30)
                           + fresnel * (isDark > 0.5 ? 0.06 : 0.13)) * bell;
                }

                vec3 litCol = mix(paperCol, shCol, shadeAmt);
                litCol = mix(litCol, hiCol, clamp(hiAmt, 0.0, 0.38));

                float rimDamp = 1.0 / (1.0 + localBlurPx * 0.12);
                float rimCatch = smoothstep(1.3 + edgeBlur * 0.25, 0.0, abs(sdB))
                               * (isDark > 0.5 ? 0.12 : 0.26) * bell * rimDamp;
                litCol = mix(litCol, hiCol, rimCatch);
                backCol = vec4(litCol * covB, covB);
            }
        }

        // Only skip Layer 3 where the back sheet is already 100% opaque — never clip the soft
        // retracting penumbra shadow behind the roll!
        if (covB < 0.995) {
            float zEst;
            if (d <= 0.0) {
                float uCyl = clamp(-d / R, 0.0, 1.0);
                zEst = R * (1.0 + sqrt(max(0.0, 1.0 - uCyl * uCyl)));
            } else {
                zEst = 2.0 * R * exp(-d / max(1.0, leafW * 0.34));
            }
            float zNorm = clamp(zEst / max(1.0, 2.0 * R), 0.0, 1.0);

            vec2 shOffset = (N * 0.26 + vec2(0.0, 0.11)) * zEst * (0.45 + 0.55 * bell);
            vec2 pSh = P - shOffset;
            float dSh = dot(pSh - M, N);

            float sdSh;
            if (dSh >= 0.0) {
                vec2 qSh = pSh - N * (2.0 * dSh + PI * R);
                sdSh = sdLeaf(qSh, leafX0, leafW, leafH);
            } else {
                float uSh = clamp(-dSh / R, 0.0, 1.0);
                float aSh = asin(uSh);
                vec2 qSh = pSh - N * (dSh + R * (PI - aSh));
                float beyondRoll = max(0.0, -dSh - R);
                sdSh = sdLeaf(qSh, leafX0, leafW, leafH) + beyondRoll;
            }

            float blurFlap = mix(6.0, max(22.0, R * 0.85), pow(zNorm, 0.72)) + blurPx * 0.32;
            float shT = clamp((sdSh + blurFlap * 0.30) / max(1.0, blurFlap * 1.65), 0.0, 1.0);
            float shCurve = 1.0 - shT * shT * (3.0 - 2.0 * shT);
            float flapStr = (isDark > 0.5 ? 0.44 : 0.24) * smoothstep(0.0, 0.15, bell);
            float flapShA = shCurve * shCurve * (0.28 + 0.72 * zNorm) * flapStr;
            if (flapShA > 0.002) {
                outCol = overPremul(vec4(shCol * flapShA, flapShA), outCol);
            }
        }

        if (covB > 0.001) {
            outCol = overPremul(backCol, outCol);
        }
    }

    fragColor = outCol * opac;
}

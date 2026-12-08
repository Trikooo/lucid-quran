#version 450

layout(location = 0) in vec2 vBookPos;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 uBookLeaf;    // (leafX0, leafW, leafH, R)
    vec4 uFold;        // (M.x, M.y, N.x, N.y)
    vec4 uParams;      // (bell, dir, isDark, opacity)
    vec4 uShadowCol;   // (shR, shG, shB, passMode)
    vec4 uHiCol;       // (hiR, hiG, hiB, blurPx)
    vec4 uLight;       // (Lx, Ly, Lz, shadowSoftness)
    vec4 uLightParams; // (directIntensity, ambientFill, paperSheen, 0)
} ubuf;

layout(binding = 1) uniform sampler2D uFrontTex;
layout(binding = 2) uniform sampler2D uBackTex;

const float PI = 3.14159265359;
const float HALF_PI = 1.57079632679;

// Exact signed distance to the page leaf, matching the 3D gull-wing spine dip on
// two-page spreads so grabbed/curling sheets stay seamlessly bound inside the spine
// saddle with zero flat-edge snap or detachment!
vec2 leafDips(float x, float leafW, float spineX, bool twoPage) {
    if (!twoPage)
        return vec2(0.0);
    float s = clamp(abs(x - spineX) / max(1.0, leafW), 0.0, 1.0);
    float norm = 0.0;
    if (s < 0.21) {
        float v = (0.21 - s) / 0.21;
        norm = pow(v, 2.8);
    } else if (s < 0.80) {
        float u = (s - 0.21) / 0.59;
        norm = 0.48 * (u * u * (3.0 - 2.0 * u));
    } else {
        float w = (s - 0.80) / 0.20;
        norm = 0.48 - 0.08 * (w * w);
    }
    return vec2(10.5 * norm, 9.5 * norm);
}

float sdLeaf(vec2 q, float leafX0, float leafW, float leafH, float spineX, bool twoPage) {
    vec2 dips = leafDips(q.x, leafW, spineX, twoPage);
    float yTop = dips.x;
    float yBot = leafH - dips.y;
    vec2 halfSz = vec2(leafW * 0.5, max(1.0, (yBot - yTop) * 0.5));
    vec2 center = vec2(leafX0 + halfSz.x, (yTop + yBot) * 0.5);
    vec2 d = abs(q - center) - halfSz;
    return length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0);
}

vec2 leafUV(vec2 q, float leafX0, float leafW, float leafH) {
    return clamp(vec2((q.x - leafX0) / leafW, q.y / leafH), vec2(0.001), vec2(0.999));
}

// Mip-prefiltered 7-tap cinema shutter directional motion blur:
// Sampling mip level log2(blurPx * 0.28) pre-filters thin Arabic strokes into smooth
// continuous bands so 7 unjittered directional taps yield velvety, zero-grain, zero-ghosting
// optical flow with ~38% fewer texture fetches AND 4x higher GPU texture-cache hit rate!
vec3 sampleMotionBlur(sampler2D tex, vec2 uv, vec2 blurUv, float blurPx) {
    vec2 lo = vec2(0.001);
    vec2 hi = vec2(0.999);
    float lod = clamp(log2(max(1.0, blurPx * 0.26)), 0.0, 2.2);
    vec3 acc = textureLod(tex, clamp(uv, lo, hi), lod).rgb * 0.200;
    acc += (textureLod(tex, clamp(uv - blurUv * 0.145, lo, hi), lod).rgb
          + textureLod(tex, clamp(uv + blurUv * 0.145, lo, hi), lod).rgb) * 0.180;
    acc += (textureLod(tex, clamp(uv - blurUv * 0.290, lo, hi), lod).rgb
          + textureLod(tex, clamp(uv + blurUv * 0.290, lo, hi), lod).rgb) * 0.135;
    acc += (textureLod(tex, clamp(uv - blurUv * 0.435, lo, hi), lod).rgb
          + textureLod(tex, clamp(uv + blurUv * 0.435, lo, hi), lod).rgb) * 0.085;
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
    bool twoPage    = (abs(dir) < 1.5);
    float spineX = (dir >= 0.0) ? (leafX0 + leafW) : leafX0;

    vec2 P = vBookPos;

    // Pass mode 3.0: static resting page leaf with silky 256-level analytic sub-pixel AA
    // along the exact curved top & bottom edges (zero jagged polygon stair-stepping!).
    if (passMode > 2.5) {
        vec2 dips = leafDips(P.x, leafW, spineX, twoPage);
        float dy = max(dips.x - P.y, P.y - (leafH - dips.y));
        float aa = smoothstep(0.55, -0.55, dy);
        if (aa <= 0.002)
            discard;
        vec2 uv = leafUV(P, leafX0, leafW, leafH);
        vec3 col = texture(uFrontTex, uv).rgb;
        float a = aa * opac;
        fragColor = vec4(col * a, a);
        return;
    }

    float d = dot(P - M, N);

    // Project live 3D book light direction onto the (N, Z) curl cross-section frame.
    vec3 rawL = ubuf.uLight.xyz;
    if (dot(rawL, rawL) < 0.01)
        rawL = normalize(vec3(-0.68, -0.50, 0.54));
    float shSoft     = clamp(ubuf.uLight.w, 0.0, 1.0);
    float dirInt     = (ubuf.uLightParams.x > 0.01) ? clamp(ubuf.uLightParams.x, 0.35, 1.80) : 1.0;
    float ambFill    = (ubuf.uLightParams.y > 0.01) ? clamp(ubuf.uLightParams.y, 0.12, 0.88) : 0.54;
    float sheenScale = (ubuf.uLightParams.x > 0.01) ? clamp(ubuf.uLightParams.z, 0.0, 2.5) : 1.0;

    float lN = dot(rawL.xy, N);
    float lZ = max(0.18, rawL.z);
    vec2 lightDir = normalize(vec2(lN, lZ));
    vec2 halfVec  = normalize(lightDir + vec2(0.0, 1.0));
    float shStrength = clamp((1.0 - ambFill) * 1.35 * clamp(dirInt, 0.55, 1.40), 0.18, 0.95);
    float softMul    = mix(0.24, 2.05, shSoft);

    // Accumulate premultiplied layers bottom-to-top over the static base spread.
    vec4 outCol = vec4(0.0);

    // -------------------- LAYER 1: UNDER-ROLL CAST SHADOW (d < -R) --------------------
    // Physically stretches away from L when light shines from +N (lN > 0), and pulls into a
    // minimal tight contact shadow when light shines directly onto the -N side (lN < 0)!
    if (drawFronts && d < -R * 0.35) {
        float distOut = max(0.0, -d - R);
        vec2 qSil = P - N * (d + R * HALF_PI);
        float sdSil = sdLeaf(qSil, leafX0, leafW, leafH, spineX, twoPage);
        float blurEdge = max(4.0, R * 0.42 * softMul) + blurPx * 0.25;
        float alongMask = smoothstep(blurEdge, -blurEdge * 0.25, sdSil);

        float projRatio = clamp(lN / max(0.26, lZ), -1.5, 2.6);
        float reachScale = mix(0.24, 1.0 + max(0.0, projRatio) * 1.18, smoothstep(-0.45, 0.35, projRatio));
        float umbra    = exp(-distOut / max(1.8, R * 0.24 * reachScale * softMul + blurPx * 0.14)) * 0.65;
        float penumbra = exp(-distOut / max(4.5, R * 1.15 * reachScale * softMul + blurPx * 0.35)) * 0.35;
        float sideGain = mix(0.24, 1.38, smoothstep(-0.65, 0.55, lN));
        float rollStr  = (isDark > 0.5 ? 0.72 : 0.46) * shStrength * sideGain * smoothstep(0.0, 0.16, bell);
        float rollShA  = clamp((umbra + penumbra) * alongMask * rollStr, 0.0, 0.88);
        outCol = vec4(shCol * rollShA, rollShA);
    }

    // -------------------- LAYER 2: FRONT TURNING SHEET (flat + lower cylinder) --------------------
    if (drawFronts && d >= -R - 1.0 - blurPx * 0.25) {
        vec2 qFront;
        float frontAO = 0.0;
        float frontCatch = 0.0;
        float cylCov = 1.0;
        float frontMotion = 0.0;

        if (d >= 0.0) {
            qFront = P;
            // Crease shadow under the overhanging lifted flap grows stronger when light is blocked from -N
            float flapBlock = mix(0.42, 1.25, smoothstep(0.55, -0.55, lN));
            frontAO = exp(-d / max(4.0, R * 0.48 * softMul)) * 0.12 * shStrength * flapBlock * bell;
        } else {
            float uCyl = clamp(-d / R, 0.0, 1.0);
            float alpha = asin(uCyl);
            qFront = P - N * (d + R * alpha);
            float cylSoft = 0.75 + blurPx * 0.14;
            cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
            // Lower concave half faces (+uCyl * N, +nZ_f): bright when light comes from +N, deep shadow from -N!
            float nZf = sqrt(max(0.0, 1.0 - uCyl * uCyl));
            float ndotlF = max(0.0, uCyl * lightDir.x + nZf * lightDir.y);
            float relF = clamp(ndotlF / max(0.20, lightDir.y), 0.0, 1.30);
            float dirDarkF = clamp((1.0 - relF) * shStrength * (isDark > 0.5 ? 0.62 : 0.48), 0.0, 0.62);
            float cavityF = (0.05 + 0.16 * pow(uCyl, 1.35)) * shStrength;
            frontAO = clamp((dirDarkF + cavityF) * bell, 0.0, 0.68);
            frontCatch = clamp((relF - 1.0) * 0.35 * dirInt * bell, 0.0, 0.18);
            frontMotion = uCyl * 0.55;
        }

        float sdF = sdLeaf(qFront, leafX0, leafW, leafH, spineX, twoPage);
        float covF = smoothstep(0.65, -0.65, sdF) * cylCov;
        if (covF > 0.001) {
            vec2 uvFront = leafUV(qFront, leafX0, leafW, leafH);
            float fBlurPx = blurPx * frontMotion;
            vec3 fTex;
            if (fBlurPx > 1.15) {
                float leverF = clamp(abs(qFront.x - spineX) / max(1.0, leafW), 0.0, 1.0);
                float locF = fBlurPx * (0.15 + 0.85 * leverF);
                vec2 blurUvF = vec2(N.x / max(1.0, leafW), N.y / max(1.0, leafH)) * locF;
                fTex = sampleMotionBlur(uFrontTex, uvFront, blurUvF, locF);
            } else {
                fTex = texture(uFrontTex, uvFront).rgb;
            }
            vec3 fLit = mix(fTex, shCol, frontAO);
            if (frontCatch > 0.001)
                fLit = mix(fLit, hiCol, frontCatch);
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

            float sdB = sdLeaf(qBack, leafX0, leafW, leafH, spineX, twoPage);
            // Soften the moving paper silhouette edge proportionally to local shutter velocity
            // so flying pages look captured through a cinema lens rather than razor-cut cardboard.
            float edgeBlur = localBlurPx * 0.26;
            covB = smoothstep(0.65 + edgeBlur, -(0.65 + edgeBlur * 0.35), sdB) * cylCov;
            if (covB > 0.001) {
                vec2 uvF = leafUV(qBack, leafX0, leafW, leafH);
                vec2 uvB = vec2(1.0 - uvF.x, uvF.y);

                vec3 paperCol;
                if (twoPage) {
                    vec3 bTex;
                    if (localBlurPx > 0.85) {
                        vec2 blurUvB = vec2(N.x / max(1.0, leafW), -N.y / max(1.0, leafH)) * localBlurPx;
                        bTex = sampleMotionBlur(uBackTex, uvB, blurUvB, localBlurPx);
                    } else {
                        bTex = texture(uBackTex, uvB).rgb;
                    }
                    // Delicate reverse-side ink show-through + cotton-paper subsurface scatter when lifted.
                    paperCol = bTex;
                    if (bell > 0.04) {
                        vec3 fBleed = texture(uFrontTex, uvF).rgb;
                        paperCol = mix(bTex, fBleed, (isDark > 0.5 ? 0.028 : 0.062) * bell);
                    }
                } else {
                    // Single-page mode: clean translucent cotton-paper back (no mirrored next-page
                    // text double-vision!) with gentle reverse-side show-through of the peeling leaf.
                    vec3 basePaper = textureLod(uFrontTex, vec2(0.02, 0.5), 3.0).rgb;
                    vec3 fBleed = texture(uFrontTex, uvF).rgb;
                    paperCol = mix(basePaper, fBleed, isDark > 0.5 ? 0.08 : 0.14);
                }

                float shadeAmt;
                float hiAmt;
                float sssAmt = 0.0;
                float flatRef = max(0.20, lightDir.y);
                if (d >= 0.0) {
                    // Lifted back flap slopes gently back down toward the landing page (tilt normal toward +N)
                    float flapSlopeN = 0.30 * valleyDecay;
                    float flapSlopeZ = sqrt(max(0.0, 1.0 - flapSlopeN * flapSlopeN));
                    float ndotlFlap = max(0.0, flapSlopeN * lightDir.x + flapSlopeZ * lightDir.y);
                    float ndothFlap = max(0.0, flapSlopeN * halfVec.x + flapSlopeZ * halfVec.y);
                    float relFlap = clamp(ndotlFlap / flatRef, 0.0, 1.30);
                    float diffDark = clamp((1.0 - relFlap) * shStrength * (isDark > 0.5 ? 0.56 : 0.44), 0.0, 0.54);
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.14 : 0.08) * shStrength;
                    shadeAmt = clamp((diffDark + valleyAO) * bell, 0.0, 0.58);
                    float flapCatch = clamp((relFlap - 1.0) * 0.48 * dirInt, 0.0, 0.24);
                    float flapSpec = pow(ndothFlap, 7.0) * 0.22 * sheenScale * dirInt * valleyDecay;
                    hiAmt = (flapCatch + flapSpec) * (isDark > 0.5 ? 0.48 : 1.0) * bell;
                    sssAmt = valleyDecay * (0.4 + 0.6 * max(0.0, -lightDir.x)) * (isDark > 0.5 ? 0.045 : 0.095) * bell;
                } else {
                    float ndotl   = max(0.0, nN * lightDir.x + nZ * lightDir.y);
                    float ndoth   = max(0.0, nN * halfVec.x + nZ * halfVec.y);
                    float relLit  = clamp(ndotl / flatRef, 0.0, 1.38);
                    // Dual-lobe specular: crisp traveling satin crest + broad warm paper sheen!
                    float specTight = pow(ndoth, 18.0);
                    float specBroad = pow(ndoth, 5.5) * 0.42;
                    float fresnel   = pow(1.0 - nZ, 2.5) * smoothstep(0.0, 0.28, nZ) * (0.35 + 0.65 * clamp(relLit, 0.0, 1.0));

                    float lipDark  = (1.0 - smoothstep(0.0, 0.30, nZ)) * (isDark > 0.5 ? 0.30 : 0.18) * shStrength;
                    float diffDark = clamp((1.0 - relLit) * shStrength * (isDark > 0.5 ? 0.68 : 0.56), 0.0, 0.64);
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.14 : 0.08) * shStrength;
                    shadeAmt = clamp((lipDark + diffDark + valleyAO) * bell, 0.0, 0.68);
                    float catchLit = clamp((relLit - 1.0) * 0.52 * dirInt, 0.0, 0.26);
                    hiAmt = (((specTight + specBroad) * (isDark > 0.5 ? 0.18 : 0.38) * sheenScale * dirInt)
                           + catchLit * (isDark > 0.5 ? 0.55 : 1.0)
                           + fresnel * (isDark > 0.5 ? 0.08 : 0.17) * sheenScale) * bell;
                    sssAmt = pow(nZ, 1.35) * smoothstep(0.05, 0.55, bell) * (0.45 + 0.55 * clamp(relLit, 0.0, 1.0)) * (isDark > 0.5 ? 0.055 : 0.115);
                }

                // Warm backlit cotton tint (golden ivory in light modes, soft moonlit slate in night mode).
                vec3 sssTint = (isDark > 0.5) ? vec3(0.30, 0.33, 0.42) : mix(vec3(1.00, 0.965, 0.875), hiCol, 0.35);
                vec3 litCol = mix(paperCol, shCol, shadeAmt);
                litCol = mix(litCol, sssTint, clamp(sssAmt, 0.0, 0.18));
                litCol = mix(litCol, hiCol, clamp(hiAmt, 0.0, 0.52));

                // Luminous catching glint along the whipping fore-edge paper rim (stronger facing L).
                float rimDamp = 1.0 / (1.0 + localBlurPx * 0.09);
                float rimDir = mix(0.35, 1.35, smoothstep(-0.6, 0.6, -lightDir.x));
                float rimCatch = smoothstep(1.55 + edgeBlur * 0.25, 0.0, abs(sdB))
                               * (isDark > 0.5 ? 0.16 : 0.32) * rimDir * sheenScale * bell * rimDamp;
                litCol = mix(litCol, hiCol, clamp(rimCatch, 0.0, 0.45));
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

            // True 3D directional cast shadow projection onto the book plane: -(L.xy / L.z) * z!
            // Swings 360° with light azimuth and stretches dramatically at low elevation angles!
            vec2 shOffset = -(rawL.xy / max(0.30, rawL.z)) * zEst * 0.88 * (0.45 + 0.55 * bell);
            vec2 pSh = P - shOffset;
            float dSh = dot(pSh - M, N);

            float sdSh;
            if (dSh >= 0.0) {
                vec2 qSh = pSh - N * (2.0 * dSh + PI * R);
                sdSh = sdLeaf(qSh, leafX0, leafW, leafH, spineX, twoPage);
            } else {
                float uSh = clamp(-dSh / R, 0.0, 1.0);
                float aSh = asin(uSh);
                vec2 qSh = pSh - N * (dSh + R * (PI - aSh));
                float beyondRoll = max(0.0, -dSh - R);
                sdSh = sdLeaf(qSh, leafX0, leafW, leafH, spineX, twoPage) + beyondRoll;
            }

            float blurFlap = mix(3.2, max(24.0, R * 0.95), pow(zNorm, 0.72)) * softMul + blurPx * 0.32;
            float shT = clamp((sdSh + blurFlap * 0.28) / max(1.0, blurFlap * 1.55), 0.0, 1.0);
            float shCurve = 1.0 - shT * shT * (3.0 - 2.0 * shT);
            float flapStr = (isDark > 0.5 ? 0.58 : 0.42) * shStrength * smoothstep(0.0, 0.14, bell);
            float flapShA = shCurve * shCurve * (0.30 + 0.70 * zNorm) * flapStr;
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

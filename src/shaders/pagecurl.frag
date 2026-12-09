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
    vec4 uBeam;        // (chiaroscuroContrast, beamWidth, beamSoftness, beamOffset)
    vec4 uBeamSh;      // (shLoR, shLoG, shLoB, travelX)
    vec4 uBeamSun;     // (sunHiR, sunHiG, sunHiB, travelY)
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

// Unified book coordinates matching mushafrenderer.cpp / BookLighting::evalChiaroscuroBeam 1:1.
vec2 toBookUV(vec2 p, float leafW, float leafH, bool twoPage) {
    if (twoPage)
        return vec2(0.04 + 0.46 * (p.x / max(1.0, leafW)), 0.03 + 0.94 * (p.y / max(1.0, leafH)));
    return vec2(0.16 + 0.68 * (p.x / max(1.0, leafW)), 0.04 + 0.92 * (p.y / max(1.0, leafH)));
}

// Real-time chiaroscuro window sunlight shaft factor in [0, 1], exact match with BookLighting.
float evalBeam(vec2 bookUV, vec2 travelDir, float shSoft, float halfW, float baseSoft, float beamOff) {
    float du = bookUV.x - 0.50;
    float dv = bookUV.y - 0.49;
    float perp = abs(du * (-travelDir.y) + dv * travelDir.x - beamOff);
    float along = clamp(du * travelDir.x + dv * travelDir.y + 0.65, 0.0, 1.5);
    float softMulB = mix(0.32, 1.85, shSoft);
    float penumbra = (baseSoft + 0.055 * along) * (0.45 + 0.55 * softMulB);
    return smoothstep(halfW + penumbra, halfW - penumbra, perp);
}

// Gentle highlight roll-off so sunlit paper crests gleam brighter than flat pages
// without harsh channel clipping or washing out dark calligraphy.
vec3 softCompressRGB(vec3 col) {
    vec3 excess = max(col - vec3(0.92), vec3(0.0));
    return min(col, vec3(0.92)) + excess / (vec3(1.0) + excess * 4.5);
}

// Mip-prefiltered 7-tap cinema shutter directional motion blur.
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
    float blurPx = ubuf.uHiCol.a;
    bool drawFronts = (passMode < 1.5);
    bool drawBacks  = (passMode < 0.5 || passMode > 1.5);
    bool twoPage    = (abs(dir) < 1.5);
    float spineX = (dir >= 0.0) ? (leafX0 + leafW) : leafX0;

    vec2 P = vBookPos;

    // Pass mode 3.0: static resting page leaf with analytic sub-pixel AA along curved edges.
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

    // Live chiaroscuro beam parameters (zero cost when beamContrast <= 0.002).
    float beamContrast = clamp(ubuf.uBeam.x, 0.0, 1.0);
    bool hasBeam       = (beamContrast > 0.002);
    float beamHalfW    = max(0.06, ubuf.uBeam.y);
    float beamSoft     = max(0.006, ubuf.uBeam.z);
    float beamOff      = ubuf.uBeam.w;
    vec3 beamShCol     = ubuf.uBeamSh.rgb;
    vec3 beamSunCol    = ubuf.uBeamSun.rgb;
    vec2 beamTravel    = vec2(ubuf.uBeamSh.w, ubuf.uBeamSun.w);
    float beamDrop     = 0.0;
    if (hasBeam) {
        float sunLuma = max(0.15, dot(beamSunCol, vec3(0.2126, 0.7152, 0.0722)));
        float shLuma  = max(0.08, dot(beamShCol,  vec3(0.2126, 0.7152, 0.0722)));
        beamDrop = clamp(1.0 - (shLuma / sunLuma), 0.0, 0.62);
    }

    float lN = dot(rawL.xy, N);
    float lZ = max(0.18, rawL.z);
    vec2 lightDir = normalize(vec2(lN, lZ));
    vec2 halfVec  = normalize(lightDir + vec2(0.0, 1.0));
    float areaWrap   = mix(0.04, 0.48, shSoft);
    float softAtten  = mix(1.12, 0.72, shSoft);
    float shStrength = clamp((1.0 - ambFill) * 1.28 * clamp(dirInt, 0.55, 1.45) * softAtten, 0.18, 0.92);
    float softMul    = mix(0.26, 1.75, shSoft);
    float beamSoftMul = clamp(0.28 + beamSoft * 4.5, 0.28, 1.25);

    vec4 outCol = vec4(0.0);

    // -------------------- LAYER 1: UNDER-ROLL CAST SHADOW (d < -R) --------------------
    if (drawFronts && d < -R * 0.35) {
        float distOut = max(0.0, -d - R);
        vec2 qSil = P - N * (d + R * HALF_PI);
        float sdSil = sdLeaf(qSil, leafX0, leafW, leafH, spineX, twoPage);
        float blurEdge = max(4.0, R * 0.46 * softMul) + blurPx * 0.25;
        float alongMask = smoothstep(blurEdge, -blurEdge * 0.35, sdSil);

        float projRatio = clamp(lN / max(0.26, lZ), -1.5, 2.6);
        float reachScale = mix(0.26, 1.0 + max(0.0, projRatio) * 1.15, smoothstep(-0.45, 0.35, projRatio));
        float umbraW   = mix(0.64, 0.40, shSoft);
        float penumW   = 1.0 - umbraW;
        float umbra    = exp(-distOut / max(2.2, R * 0.28 * reachScale * softMul + blurPx * 0.14)) * umbraW;
        float penumbra = exp(-distOut / max(6.0, R * 1.25 * reachScale * softMul + blurPx * 0.35)) * penumW;
        float sideGain = mix(0.32, 1.32, smoothstep(-0.65, 0.55, lN));
        float rollEnv  = (umbra + penumbra) * alongMask * smoothstep(0.0, 0.16, bell);
        float rollShA  = rollEnv * (isDark > 0.5 ? 0.66 : 0.42) * shStrength * sideGain;

        if (hasBeam && rollEnv > 0.002) {
            float gBeam = evalBeam(toBookUV(P, leafW, leafH, twoPage), beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
            float beamBlock = rollEnv * gBeam * beamDrop * 1.15 * smoothstep(-0.40, 0.25, lN);
            rollShA = max(rollShA, beamBlock) + min(rollShA, beamBlock) * 0.35;
        }
        rollShA = clamp(rollShA, 0.0, 0.80);
        if (rollShA > 0.002)
            outCol = vec4(shCol * rollShA, rollShA);
    }

    // -------------------- LAYER 2: FRONT TURNING SHEET (flat + lower cylinder) --------------------
    if (drawFronts && d >= -R - 1.0 - blurPx * 0.25) {
        vec2 qFront;
        float frontMul = 1.0;
        float cylCov = 1.0;
        float frontMotion = 0.0;
        float zFront = 0.0;
        float uCylF = 0.0;
        float nZf = 1.0;

        if (d >= 0.0) {
            qFront = P;
            float flapBlock = mix(0.45, 1.22, smoothstep(0.55, -0.55, lN));
            float creaseSh = exp(-d / max(5.0, R * 0.52 * softMul)) * 0.14 * shStrength * flapBlock * bell;
            frontMul = 1.0 - creaseSh;
        } else {
            uCylF = clamp(-d / R, 0.0, 1.0);
            float alpha = asin(uCylF);
            qFront = P - N * (d + R * alpha);
            float cylSoft = 0.75 + blurPx * 0.14;
            cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
            nZf = sqrt(max(0.0, 1.0 - uCylF * uCylF));
            zFront = R * (1.0 - nZf);
            frontMotion = uCylF * 0.55;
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

            float liveBeamF = 0.0;
            if (hasBeam && d < 0.0) {
                vec2 restBUV = toBookUV(qFront, leafW, leafH, twoPage);
                vec2 liveP = P - (rawL.xy / max(0.32, rawL.z)) * (zFront * 0.45);
                vec2 liveBUV = toBookUV(liveP, leafW, leafH, twoPage);
                float restBeam = evalBeam(restBUV, beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
                liveBeamF = evalBeam(liveBUV, beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
                vec3 chRest = mix(beamShCol, beamSunCol, restBeam);
                vec3 chLive = mix(beamShCol, beamSunCol, liveBeamF);
                fTex = fTex * (chLive / max(chRest, vec3(0.08)));
            } else if (hasBeam) {
                liveBeamF = evalBeam(toBookUV(P, leafW, leafH, twoPage), beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
            }

            if (d < 0.0) {
                float effWrapF = hasBeam ? mix(areaWrap, mix(0.08, 0.22, shSoft), liveBeamF * beamContrast) : areaWrap;
                float rawF = uCylF * lightDir.x + nZf * lightDir.y;
                float ndotlF = clamp((rawF + effWrapF) / (1.0 + effWrapF), 0.0, 1.0);
                float flatRefF = max(0.22, (lightDir.y + effWrapF) / (1.0 + effWrapF));
                float ratioF = ndotlF / flatRefF;
                float relF = (ratioF <= 1.0)
                    ? mix(ratioF, sqrt(max(0.0, ratioF)), 0.28)
                    : (1.0 + (ratioF - 1.0) / (1.0 + 0.72 * (ratioF - 1.0)));
                relF = clamp(relF, 0.0, 1.32);
                float effAmbF = hasBeam ? mix(ambFill, ambFill * 0.65, liveBeamF * beamContrast) : ambFill;
                float diffF = effAmbF + (1.0 - effAmbF) * relF;
                float flapBlock = mix(0.42, 1.20, smoothstep(0.55, -0.55, lN));
                float cavityF = 1.0 - (0.12 * flapBlock + 0.14 * pow(uCylF, 1.45)) * shStrength;
                frontMul = mix(1.0, clamp(diffF * cavityF, isDark > 0.5 ? 0.30 : 0.44, 1.24), bell);
            }

            vec3 fLit = softCompressRGB(max(fTex * frontMul, vec3(0.0)));
            outCol = overPremul(vec4(fLit * covF, covF), outCol);
        }
    }

    // -------------------- LAYERS 3 & 4: CURLED BACK SHEET + SUNBEAM-OCCLUDING SHADOW --------------------
    if (drawBacks) {
        vec4 backCol = vec4(0.0);
        float covB = 0.0;

        if (d >= -R - 1.0 - blurPx * 0.25) {
            vec2 qBack;
            float nN = 0.0;
            float nZ = 1.0;
            float cylCov = 1.0;
            float zBack = 0.0;

            if (d >= 0.0) {
                qBack = P - N * (2.0 * d + PI * R);
                // C1-continuous elastic drape: normal is (0, 1) at d = 0 (zero seam!),
                // gently tilts downward along the lifted flap, and returns to flat.
                float uFlat = d / max(8.0, R * 1.6);
                nN = 0.14 * uFlat * exp(-uFlat);
                nZ = sqrt(max(0.0, 1.0 - nN * nN));
                zBack = 2.0 * R * exp(-d / max(1.0, leafW * 0.34));
            } else {
                float uCyl = clamp(-d / R, 0.0, 1.0);
                float alpha = asin(uCyl);
                qBack = P - N * (d + R * (PI - alpha));
                nN = -uCyl;
                nZ = sqrt(max(0.0, 1.0 - uCyl * uCyl));
                float cylSoft = 0.70 + blurPx * 0.16;
                cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
                zBack = R * (1.0 + nZ);
            }

            float leverB = clamp(abs(qBack.x - spineX) / max(1.0, leafW), 0.0, 1.0);
            float localBlurPx = blurPx * (0.08 + 0.92 * pow(leverB, 1.12));

            float sdB = sdLeaf(qBack, leafX0, leafW, leafH, spineX, twoPage);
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
                    paperCol = bTex;
                    if (bell > 0.04) {
                        vec3 fBleed = texture(uFrontTex, uvF).rgb;
                        paperCol = mix(bTex, fBleed, (isDark > 0.5 ? 0.028 : 0.056) * bell);
                    }
                } else {
                    vec3 basePaper = textureLod(uFrontTex, vec2(0.02, 0.5), 3.0).rgb;
                    vec3 fBleed = texture(uFrontTex, uvF).rgb;
                    paperCol = mix(basePaper, fBleed, isDark > 0.5 ? 0.08 : 0.14);
                }

                // Real-time 3D chiaroscuro beam re-projection:
                // 1) Remove the flat chiaroscuro baked at the back page's resting spread position.
                // 2) Evaluate the live 3D sunlight shaft at the curled pixel's actual (P, zBack) position!
                float liveBeamB = 0.0;
                if (hasBeam) {
                    vec2 restBackPos;
                    if (twoPage) {
                        float backOriginX = (dir >= 0.0) ? leafW : 0.0;
                        restBackPos = vec2(backOriginX + uvB.x * leafW, uvB.y * leafH);
                    } else {
                        restBackPos = vec2(0.02 * leafW, 0.5 * leafH);
                    }
                    vec2 restBUV = toBookUV(restBackPos, leafW, leafH, twoPage);
                    vec2 liveP = P - (rawL.xy / max(0.32, rawL.z)) * (zBack * 0.45);
                    vec2 liveBUV = toBookUV(liveP, leafW, leafH, twoPage);

                    float restBeam = evalBeam(restBUV, beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
                    liveBeamB = evalBeam(liveBUV, beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
                    vec3 chRest = mix(beamShCol, beamSunCol, restBeam);
                    vec3 chLive = mix(beamShCol, beamSunCol, liveBeamB);
                    paperCol = paperCol * (chLive / max(chRest, vec3(0.08)));
                }

                // Real-time 3D surface-angle (N · L) shading reacting to the exact curl normal:
                // - Inside a direct chiaroscuro sunbeam, tighten areaWrap so the light-facing
                //   top ridge catches bright direct sun while the turning underside drops cleanly.
                // - Outside the sunbeam (room shadow), dampen directional contrast to soft ambient.
                float sunWeight = hasBeam ? mix(0.28, 1.0, liveBeamB) : 1.0;
                float effWrap   = hasBeam ? mix(areaWrap, mix(0.08, 0.22, shSoft), liveBeamB * beamContrast) : areaWrap;
                float effAmb    = hasBeam ? mix(mix(ambFill, 0.78, beamContrast * 0.55), ambFill * 0.58, liveBeamB * beamContrast) : ambFill;

                float flatRef = max(0.22, (lightDir.y + effWrap) / (1.0 + effWrap));
                float rawDot  = nN * lightDir.x + nZ * lightDir.y;
                float ndotl   = clamp((rawDot + effWrap) / (1.0 + effWrap), 0.0, 1.0);
                float ndoth   = max(0.0, nN * halfVec.x + nZ * halfVec.y);

                float ratio = ndotl / flatRef;
                float relLit = (ratio <= 1.0)
                    ? mix(ratio, sqrt(max(0.0, ratio)), 0.26)
                    : (1.0 + (ratio - 1.0) / (1.0 + 0.62 * (ratio - 1.0)));
                relLit = clamp(mix(1.0, relLit, sunWeight), 0.0, 1.48);

                // Relative diffuse exposure (strictly 1.000 at flat horizontal nN=0, nZ=1 -> zero seam at d=0!)
                float diffMul = effAmb + (1.0 - effAmb) * relLit;
                // Gentle grazing-lip falloff near outer horizon (nZ -> 0)
                float lipSoft = 1.0 - (1.0 - smoothstep(0.0, 0.24, nZ)) * (isDark > 0.5 ? 0.20 : 0.10) * shStrength;
                // Subtle cellulose sheen on curved crest facing the light (strictly 0 at d=0!)
                float velvet  = pow(ndoth, 2.5) * (1.0 - nZ) * (isDark > 0.5 ? 0.032 : 0.055)
                              * sheenScale * clamp(dirInt, 0.4, 1.4) * sunWeight;

                float maxBoost = hasBeam ? mix(1.16, 1.34, liveBeamB * beamContrast) : 1.22;
                float litMul   = mix(1.0, clamp(diffMul * lipSoft + velvet, isDark > 0.5 ? 0.34 : 0.48, maxBoost), bell);

                // Subtle warm/cool shadow shift only when rolling away from the light
                float shAmt = clamp((1.0 - litMul) * 0.55, 0.0, 0.42);
                vec3 shTint = (isDark > 0.5) ? vec3(0.92, 0.95, 1.04) : mix(vec3(1.0), normalize(max(shCol, vec3(0.05))) * 1.732, 0.22);
                vec3 litCol = max(paperCol * litMul * mix(vec3(1.0), shTint, shAmt), vec3(0.0));

                // Subtle cotton translucency on brightly lit curved crests
                float backGlow = pow(nZ, 1.4) * (1.0 - nZ) * 4.0 * max(0.0, relLit - 0.85)
                               * (isDark > 0.5 ? 0.030 : 0.055) * sunWeight * bell;
                litCol = litCol * (1.0 + backGlow * (hiCol / max(0.5, hiCol.g)));
                litCol = softCompressRGB(litCol);

                // Delicate cut-edge thickness catch along the moving fore-edge paper rim
                float rimDamp = 1.0 / (1.0 + localBlurPx * 0.09);
                float rimDir = mix(0.35, 1.28, smoothstep(-0.6, 0.6, -lightDir.x));
                float rimCatch = smoothstep(1.35 + edgeBlur * 0.25, 0.0, abs(sdB))
                               * (isDark > 0.5 ? 0.08 : 0.13) * rimDir * sheenScale * sunWeight * bell * rimDamp;
                litCol = mix(litCol, hiCol, clamp(rimCatch, 0.0, 0.20));
                backCol = vec4(litCol * covB, covB);
            }
        }

        // Layer 3: Real-time 3D directional cast shadow onto the underlying page!
        // Physically blocks both room light AND direct chiaroscuro sunlight!
        if (covB < 0.995) {
            float zEst;
            if (d <= 0.0) {
                float uCyl = clamp(-d / R, 0.0, 1.0);
                zEst = R * (1.0 + sqrt(max(0.0, 1.0 - uCyl * uCyl)));
            } else {
                zEst = 2.0 * R * exp(-d / max(1.0, leafW * 0.34));
            }
            float zNorm = clamp(zEst / max(1.0, 2.0 * R), 0.0, 1.0);

            // True 3D directional shadow ray projection onto z = 0: -(L.xy / L.z) * z!
            vec2 shOffset = -(rawL.xy / max(0.30, rawL.z)) * zEst * 0.92 * (0.45 + 0.55 * bell);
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

            float bellRamp = smoothstep(0.0, 0.14, bell);
            // Contact-to-elevated profile: crisp & deeper close to the page, softer higher up!
            float proxWeight = 0.96 - 0.28 * zNorm;

            // Ambient/directional room shadow
            float blurAmb = mix(3.5, max(22.0, R * 0.95), pow(zNorm, 0.65)) * softMul + blurPx * 0.30;
            float shT = clamp((sdSh + blurAmb * 0.36) / max(1.0, blurAmb * 1.55), 0.0, 1.0);
            float shCurve = 1.0 - shT * shT * (3.0 - 2.0 * shT);
            float shProfile = mix(shCurve * shCurve, shCurve, shSoft * 0.50);
            float flapStr = (isDark > 0.5 ? 0.54 : 0.40) * shStrength * bellRamp;
            float flapShA = shProfile * proxWeight * flapStr;

            // Direct chiaroscuro sunbeam occlusion shadow: drops sunlit ground to room-shadow brightness!
            if (hasBeam) {
                float gBeam = evalBeam(toBookUV(P, leafW, leafH, twoPage), beamTravel, shSoft, beamHalfW, beamSoft, beamOff);
                if (gBeam > 0.002) {
                    float blurBeam = mix(2.5, max(14.0, R * 0.62), pow(zNorm, 0.70)) * beamSoftMul + blurPx * 0.28;
                    float bT = clamp((sdSh + blurBeam * 0.28) / max(1.0, blurBeam * 1.35), 0.0, 1.0);
                    float bCurve = 1.0 - bT * bT * (3.0 - 2.0 * bT);
                    float beamBlockA = bCurve * gBeam * beamDrop * 1.28 * proxWeight * bellRamp;
                    flapShA = max(flapShA, beamBlockA) + min(flapShA, beamBlockA) * 0.38;
                }
            }

            flapShA = clamp(flapShA, 0.0, 0.78);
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

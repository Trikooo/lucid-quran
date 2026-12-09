#include "pagecurlmaterial.h"

#include <QFile>
#include <QMatrix4x4>
#include <QtGui/private/qshaderdescription_p.h>
#include <rhi/qshader.h>
#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265359f;
constexpr float kHalfPi = 1.57079632679f;

QShaderDescription::UniformBlock makeUniformBlockDesc() {
    QShaderDescription::UniformBlock block;
    block.blockName = "buf";
    block.structName = "ubuf";
    block.size = sizeof(CurlUniforms);
    block.binding = 0;
    block.descriptorSet = 0;

    auto addMember = [&](const char *name, QShaderDescription::VariableType type, int offset, int size, int matStride = 0) {
        QShaderDescription::BlockVariable mv;
        mv.name = name;
        mv.type = type;
        mv.offset = offset;
        mv.size = size;
        mv.matrixStride = matStride;
        block.members.append(mv);
    };

    addMember("qt_Matrix", QShaderDescription::Mat4, 0, 64, 16);
    addMember("uBookLeaf", QShaderDescription::Vec4, 64, 16);
    addMember("uFold", QShaderDescription::Vec4, 80, 16);
    addMember("uParams", QShaderDescription::Vec4, 96, 16);
    addMember("uShadowCol", QShaderDescription::Vec4, 112, 16);
    addMember("uHiCol", QShaderDescription::Vec4, 128, 16);
    addMember("uLight", QShaderDescription::Vec4, 144, 16);
    addMember("uLightParams", QShaderDescription::Vec4, 160, 16);
    addMember("uBeam", QShaderDescription::Vec4, 176, 16);
    addMember("uBeamSh", QShaderDescription::Vec4, 192, 16);
    addMember("uBeamSun", QShaderDescription::Vec4, 208, 16);
    return block;
}

const char *kVertBody150 = R"GLSL(
in vec2 qt_VertexPosition;
in vec2 qt_VertexTexCoord;
out vec2 vBookPos;

struct buf {
    mat4 qt_Matrix;
    vec4 uBookLeaf;
    vec4 uFold;
    vec4 uParams;
    vec4 uShadowCol;
    vec4 uHiCol;
    vec4 uLight;
    vec4 uLightParams;
    vec4 uBeam;
    vec4 uBeamSh;
    vec4 uBeamSun;
};
uniform buf ubuf;

void main() {
    vBookPos = qt_VertexTexCoord;
    gl_Position = ubuf.qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
}
)GLSL";

const char *kVertBody120 = R"GLSL(
attribute vec2 qt_VertexPosition;
attribute vec2 qt_VertexTexCoord;
varying vec2 vBookPos;

struct buf {
    mat4 qt_Matrix;
    vec4 uBookLeaf;
    vec4 uFold;
    vec4 uParams;
    vec4 uShadowCol;
    vec4 uHiCol;
    vec4 uLight;
    vec4 uLightParams;
    vec4 uBeam;
    vec4 uBeamSh;
    vec4 uBeamSun;
};
uniform buf ubuf;

void main() {
    vBookPos = qt_VertexTexCoord;
    gl_Position = ubuf.qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
}
)GLSL";

const char *kFragCore = R"GLSL(
struct buf {
    mat4 qt_Matrix;
    vec4 uBookLeaf;
    vec4 uFold;
    vec4 uParams;
    vec4 uShadowCol;
    vec4 uHiCol;
    vec4 uLight;
    vec4 uLightParams;
    vec4 uBeam;
    vec4 uBeamSh;
    vec4 uBeamSun;
};
uniform buf ubuf;
uniform sampler2D uFrontTex;
uniform sampler2D uBackTex;

const float PI = 3.14159265359;
const float HALF_PI = 1.57079632679;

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

vec2 toBookUV(vec2 p, float leafW, float leafH, bool twoPage) {
    if (twoPage)
        return vec2(0.04 + 0.46 * (p.x / max(1.0, leafW)), 0.03 + 0.94 * (p.y / max(1.0, leafH)));
    return vec2(0.16 + 0.68 * (p.x / max(1.0, leafW)), 0.04 + 0.92 * (p.y / max(1.0, leafH)));
}

float evalBeam(vec2 bookUV, vec2 travelDir, float shSoft, float halfW, float baseSoft, float beamOff) {
    float du = bookUV.x - 0.50;
    float dv = bookUV.y - 0.49;
    float perp = abs(du * (-travelDir.y) + dv * travelDir.x - beamOff);
    float along = clamp(du * travelDir.x + dv * travelDir.y + 0.65, 0.0, 1.5);
    float softMulB = mix(0.32, 1.85, shSoft);
    float penumbra = (baseSoft + 0.055 * along) * (0.45 + 0.55 * softMulB);
    return smoothstep(halfW + penumbra, halfW - penumbra, perp);
}

vec3 softCompressRGB(vec3 col) {
    vec3 excess = max(col - vec3(0.92), vec3(0.0));
    return min(col, vec3(0.92)) + excess / (vec3(1.0) + excess * 4.5);
}

vec3 sampleMotionBlur(sampler2D tex, vec2 uv, vec2 blurUv, float blurPx) {
    vec2 lo = vec2(0.001);
    vec2 hi = vec2(0.999);
    float lod = clamp(log2(max(1.0, blurPx * 0.26)), 0.0, 2.2);
    vec3 acc = TEX_SAMPLE_LOD(tex, clamp(uv, lo, hi), lod).rgb * 0.200;
    acc += (TEX_SAMPLE_LOD(tex, clamp(uv - blurUv * 0.145, lo, hi), lod).rgb
          + TEX_SAMPLE_LOD(tex, clamp(uv + blurUv * 0.145, lo, hi), lod).rgb) * 0.180;
    acc += (TEX_SAMPLE_LOD(tex, clamp(uv - blurUv * 0.290, lo, hi), lod).rgb
          + TEX_SAMPLE_LOD(tex, clamp(uv + blurUv * 0.290, lo, hi), lod).rgb) * 0.135;
    acc += (TEX_SAMPLE_LOD(tex, clamp(uv - blurUv * 0.435, lo, hi), lod).rgb
          + TEX_SAMPLE_LOD(tex, clamp(uv + blurUv * 0.435, lo, hi), lod).rgb) * 0.085;
    return acc;
}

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
    float passMode = ubuf.uShadowCol.a;
    vec3 hiCol   = ubuf.uHiCol.rgb;
    float blurPx = ubuf.uHiCol.a;
    bool drawFronts = (passMode < 1.5);
    bool drawBacks  = (passMode < 0.5 || passMode > 1.5);
    bool twoPage    = (abs(dir) < 1.5);
    float spineX = (dir >= 0.0) ? (leafX0 + leafW) : leafX0;

    vec2 P = vBookPos;

    if (passMode > 2.5) {
        vec2 dips = leafDips(P.x, leafW, spineX, twoPage);
        float dy = max(dips.x - P.y, P.y - (leafH - dips.y));
        float aa = smoothstep(0.55, -0.55, dy);
        if (aa <= 0.002)
            discard;
        vec2 uv = leafUV(P, leafX0, leafW, leafH);
        vec3 col = TEX_SAMPLE(uFrontTex, uv).rgb;
        float a = aa * opac;
        FRAG_OUT = vec4(col * a, a);
        return;
    }

    float d = dot(P - M, N);

    vec3 rawL = ubuf.uLight.xyz;
    if (dot(rawL, rawL) < 0.01)
        rawL = normalize(vec3(-0.68, -0.50, 0.54));
    float shSoft     = clamp(ubuf.uLight.w, 0.0, 1.0);
    float dirInt     = (ubuf.uLightParams.x > 0.01) ? clamp(ubuf.uLightParams.x, 0.35, 1.80) : 1.0;
    float ambFill    = (ubuf.uLightParams.y > 0.01) ? clamp(ubuf.uLightParams.y, 0.12, 0.88) : 0.54;
    float sheenScale = (ubuf.uLightParams.x > 0.01) ? clamp(ubuf.uLightParams.z, 0.0, 2.5) : 1.0;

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

    // Layer 1: Under-roll cast shadow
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

    // Layer 2: Front turning sheet (flat remaining leaf + lower concave cylinder half).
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
                fTex = TEX_SAMPLE(uFrontTex, uvFront).rgb;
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

    // Layers 3 & 4: Curled back sheet + real-time sunbeam-occluding cast shadow.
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
                        bTex = TEX_SAMPLE(uBackTex, uvB).rgb;
                    }
                    paperCol = bTex;
                    if (bell > 0.04) {
                        vec3 fBleed = TEX_SAMPLE(uFrontTex, uvF).rgb;
                        paperCol = mix(bTex, fBleed, (isDark > 0.5 ? 0.028 : 0.056) * bell);
                    }
                } else {
                    vec3 basePaper = TEX_SAMPLE_LOD(uFrontTex, vec2(0.02, 0.5), 3.0).rgb;
                    vec3 fBleed = TEX_SAMPLE(uFrontTex, uvF).rgb;
                    paperCol = mix(basePaper, fBleed, isDark > 0.5 ? 0.08 : 0.14);
                }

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

                float diffMul = effAmb + (1.0 - effAmb) * relLit;
                float lipSoft = 1.0 - (1.0 - smoothstep(0.0, 0.24, nZ)) * (isDark > 0.5 ? 0.20 : 0.10) * shStrength;
                float velvet  = pow(ndoth, 2.5) * (1.0 - nZ) * (isDark > 0.5 ? 0.032 : 0.055)
                              * sheenScale * clamp(dirInt, 0.4, 1.4) * sunWeight;

                float maxBoost = hasBeam ? mix(1.16, 1.34, liveBeamB * beamContrast) : 1.22;
                float litMul   = mix(1.0, clamp(diffMul * lipSoft + velvet, isDark > 0.5 ? 0.34 : 0.48, maxBoost), bell);

                float shAmt = clamp((1.0 - litMul) * 0.55, 0.0, 0.42);
                vec3 shTint = (isDark > 0.5) ? vec3(0.92, 0.95, 1.04) : mix(vec3(1.0), normalize(max(shCol, vec3(0.05))) * 1.732, 0.22);
                vec3 litCol = max(paperCol * litMul * mix(vec3(1.0), shTint, shAmt), vec3(0.0));

                float backGlow = pow(nZ, 1.4) * (1.0 - nZ) * 4.0 * max(0.0, relLit - 0.85)
                               * (isDark > 0.5 ? 0.030 : 0.055) * sunWeight * bell;
                litCol = litCol * (1.0 + backGlow * (hiCol / max(0.5, hiCol.g)));
                litCol = softCompressRGB(litCol);

                float rimDamp = 1.0 / (1.0 + localBlurPx * 0.09);
                float rimDir = mix(0.35, 1.28, smoothstep(-0.6, 0.6, -lightDir.x));
                float rimCatch = smoothstep(1.35 + edgeBlur * 0.25, 0.0, abs(sdB))
                               * (isDark > 0.5 ? 0.08 : 0.13) * rimDir * sheenScale * sunWeight * bell * rimDamp;
                litCol = mix(litCol, hiCol, clamp(rimCatch, 0.0, 0.20));
                backCol = vec4(litCol * covB, covB);
            }
        }

        if (covB < 0.995) {
            float zEst;
            if (d <= 0.0) {
                float uCyl = clamp(-d / R, 0.0, 1.0);
                zEst = R * (1.0 + sqrt(max(0.0, 1.0 - uCyl * uCyl)));
            } else {
                zEst = 2.0 * R * exp(-d / max(1.0, leafW * 0.34));
            }
            float zNorm = clamp(zEst / max(1.0, 2.0 * R), 0.0, 1.0);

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
            float proxWeight = 0.96 - 0.28 * zNorm;

            float blurAmb = mix(3.5, max(22.0, R * 0.95), pow(zNorm, 0.65)) * softMul + blurPx * 0.30;
            float shT = clamp((sdSh + blurAmb * 0.36) / max(1.0, blurAmb * 1.55), 0.0, 1.0);
            float shCurve = 1.0 - shT * shT * (3.0 - 2.0 * shT);
            float shProfile = mix(shCurve * shCurve, shCurve, shSoft * 0.50);
            float flapStr = (isDark > 0.5 ? 0.54 : 0.40) * shStrength * bellRamp;
            float flapShA = shProfile * proxWeight * flapStr;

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

    FRAG_OUT = outCol * opac;
}
)GLSL";

QByteArray readResourceBytes(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QShader buildVertexShader() {
    QShader shader;
    shader.setStage(QShader::VertexStage);

    QShaderDescription desc;
    auto *dp = QShaderDescriptionPrivate::get(&desc);
    QShaderDescription::InOutVariable inPos;
    inPos.name = "qt_VertexPosition";
    inPos.type = QShaderDescription::Vec2;
    inPos.location = 0;
    QShaderDescription::InOutVariable inUv;
    inUv.name = "qt_VertexTexCoord";
    inUv.type = QShaderDescription::Vec2;
    inUv.location = 1;
    dp->inVars << inPos << inUv;

    QShaderDescription::InOutVariable outPos;
    outPos.name = "vBookPos";
    outPos.type = QShaderDescription::Vec2;
    outPos.location = 0;
    dp->outVars << outPos;

    dp->uniformBlocks << makeUniformBlockDesc();
    shader.setDescription(desc);

    const QByteArray glsl150 = QByteArray("#version 150\n") + kVertBody150;
    const QByteArray glsl330 = QByteArray("#version 330\n") + kVertBody150;
    const QByteArray glsl300es = QByteArray("#version 300 es\nprecision highp float;\n") + kVertBody150;
    const QByteArray glsl120 = QByteArray("#version 120\n") + kVertBody120;
    const QByteArray glsl100es = QByteArray("#version 100\nprecision highp float;\n") + kVertBody120;

    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(150)), QShaderCode(glsl150, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(330)), QShaderCode(glsl330, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(300, QShaderVersion::GlslEs)), QShaderCode(glsl300es, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(120)), QShaderCode(glsl120, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(100, QShaderVersion::GlslEs)), QShaderCode(glsl100es, "main"));

    const QByteArray spv = readResourceBytes(QStringLiteral(":/shaders/pagecurl.vert.spv"));
    if (!spv.isEmpty())
        shader.setShader(QShaderKey(QShader::SpirvShader, QShaderVersion(100)), QShaderCode(spv, "main"));

    return shader;
}

QShader buildFragmentShader() {
    QShader shader;
    shader.setStage(QShader::FragmentStage);

    QShaderDescription desc;
    auto *dp = QShaderDescriptionPrivate::get(&desc);

    QShaderDescription::InOutVariable inPos;
    inPos.name = "vBookPos";
    inPos.type = QShaderDescription::Vec2;
    inPos.location = 0;
    dp->inVars << inPos;

    QShaderDescription::InOutVariable outCol;
    outCol.name = "fragColor";
    outCol.type = QShaderDescription::Vec4;
    outCol.location = 0;
    dp->outVars << outCol;

    dp->uniformBlocks << makeUniformBlockDesc();

    QShaderDescription::InOutVariable sFront;
    sFront.name = "uFrontTex";
    sFront.type = QShaderDescription::Sampler2D;
    sFront.binding = 1;
    sFront.descriptorSet = 0;
    QShaderDescription::InOutVariable sBack;
    sBack.name = "uBackTex";
    sBack.type = QShaderDescription::Sampler2D;
    sBack.binding = 2;
    sBack.descriptorSet = 0;
    dp->combinedImageSamplers << sFront << sBack;

    shader.setDescription(desc);

    const QByteArray modernHeader = "in vec2 vBookPos;\nout vec4 fragColor;\n#define TEX_SAMPLE texture\n#define TEX_SAMPLE_LOD textureLod\n#define FRAG_OUT fragColor\n";
    const QByteArray legacyHeader = "varying vec2 vBookPos;\n#define TEX_SAMPLE texture2D\n#define TEX_SAMPLE_LOD texture2D\n#define FRAG_OUT gl_FragColor\n";

    const QByteArray glsl150 = QByteArray("#version 150\n") + modernHeader + kFragCore;
    const QByteArray glsl330 = QByteArray("#version 330\n") + modernHeader + kFragCore;
    const QByteArray glsl300es = QByteArray("#version 300 es\nprecision highp float;\n") + modernHeader + kFragCore;
    const QByteArray glsl120 = QByteArray("#version 120\n") + legacyHeader + kFragCore;
    const QByteArray glsl100es = QByteArray("#version 100\nprecision highp float;\n") + legacyHeader + kFragCore;

    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(150)), QShaderCode(glsl150, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(330)), QShaderCode(glsl330, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(300, QShaderVersion::GlslEs)), QShaderCode(glsl300es, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(120)), QShaderCode(glsl120, "main"));
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(100, QShaderVersion::GlslEs)), QShaderCode(glsl100es, "main"));

    const QByteArray spv = readResourceBytes(QStringLiteral(":/shaders/pagecurl.frag.spv"));
    if (!spv.isEmpty())
        shader.setShader(QShaderKey(QShader::SpirvShader, QShaderVersion(100)), QShaderCode(spv, "main"));

    return shader;
}

class PageCurlShader : public QSGMaterialShader {
public:
    PageCurlShader() {
        static const QShader kVert = buildVertexShader();
        static const QShader kFrag = buildFragmentShader();
        setShader(VertexStage, kVert);
        setShader(FragmentStage, kFrag);
    }

    bool updateUniformData(RenderState &state, QSGMaterial *newMaterial, QSGMaterial *) override {
        auto *mat = static_cast<PageCurlMaterial *>(newMaterial);
        QByteArray *buf = state.uniformData();
        if (!buf || buf->size() < int(sizeof(CurlUniforms)))
            return false;

        CurlUniforms data = mat->uniforms;
        const QMatrix4x4 m = state.combinedMatrix();
        std::memcpy(data.qt_Matrix, m.constData(), 64);
        data.uParams[3] = state.opacity();
        std::memcpy(buf->data(), &data, sizeof(CurlUniforms));
        return true;
    }

    void updateSampledImage(RenderState &state, int binding, QSGTexture **texture,
                            QSGMaterial *newMaterial, QSGMaterial *) override {
        auto *mat = static_cast<PageCurlMaterial *>(newMaterial);
        QSGTexture *t = nullptr;
        if (binding == 1) {
            t = mat->frontTexture;
            // Commit one upcoming pre-fetched page texture directly into this frame's
            // RHI resource update batch so sheet launch frames hit ZERO GPU upload stalls!
            if (mat->preUploadTexture)
                mat->preUploadTexture->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        } else if (binding == 2) {
            t = mat->backTexture;
        }
        if (t)
            t->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = t;
    }
};

// ---------------- Software-backend pixel-exact shader mirror ----------------
struct Vec2 {
    float x, y;
    Vec2 operator+(const Vec2 &o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2 &o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

struct Vec3 {
    float r, g, b;
    Vec3 operator*(float s) const { return {r * s, g * s, b * s}; }
    Vec3 operator+(const Vec3 &o) const { return {r + o.r, g + o.g, b + o.b}; }
};

struct Vec4 {
    float r, g, b, a;
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float smoothstepf(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline Vec3 mix3(const Vec3 &a, const Vec3 &b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
inline Vec4 overPremulSw(const Vec4 &src, const Vec4 &dst) {
    const float inv = 1.0f - src.a;
    return {src.r + dst.r * inv, src.g + dst.g * inv, src.b + dst.b * inv, src.a + dst.a * inv};
}
inline float sdLeafSw(const Vec2 &q, float leafX0, float leafW, float leafH, float spineX, bool twoPage) {
    float dipTop = 0.0f;
    float dipBot = 0.0f;
    if (twoPage) {
        const float s = clampf(std::fabs(q.x - spineX) / std::max(1.0f, leafW), 0.0f, 1.0f);
        float norm = 0.0f;
        if (s < 0.21f) {
            const float v = (0.21f - s) / 0.21f;
            norm = std::pow(v, 2.8f);
        } else if (s < 0.80f) {
            const float u = (s - 0.21f) / 0.59f;
            norm = 0.48f * (u * u * (3.0f - 2.0f * u));
        } else {
            const float w = (s - 0.80f) / 0.20f;
            norm = 0.48f - 0.08f * (w * w);
        }
        dipTop = 10.5f * norm;
        dipBot = 9.5f * norm;
    }
    const float yTop = dipTop;
    const float yBot = leafH - dipBot;
    const float hx = leafW * 0.5f;
    const float hy = std::max(1.0f, (yBot - yTop) * 0.5f);
    const float dx = std::fabs(q.x - (leafX0 + hx)) - hx;
    const float dy = std::fabs(q.y - (yTop + yBot) * 0.5f) - hy;
    const float ox = dx > 0.0f ? dx : 0.0f;
    const float oy = dy > 0.0f ? dy : 0.0f;
    return std::hypot(ox, oy) + std::min(std::max(dx, dy), 0.0f);
}

inline Vec3 sampleBilinear(const QImage &img, float u, float v) {
    const int sw = img.width(), sh = img.height();
    const float fx = clampf(u, 0.001f, 0.999f) * float(sw - 1);
    const float fy = clampf(v, 0.001f, 0.999f) * float(sh - 1);
    const int x0 = int(fx), y0 = int(fy);
    const int x1 = std::min(sw - 1, x0 + 1), y1 = std::min(sh - 1, y0 + 1);
    const float tx = fx - float(x0), ty = fy - float(y0);
    const float w00 = (1.0f - tx) * (1.0f - ty);
    const float w10 = tx * (1.0f - ty);
    const float w01 = (1.0f - tx) * ty;
    const float w11 = tx * ty;
    constexpr float inv255 = 1.0f / 255.0f;

    if (img.format() == QImage::Format_RGBA8888_Premultiplied || img.format() == QImage::Format_RGBA8888) {
        const uchar *r0 = img.constScanLine(y0);
        const uchar *r1 = img.constScanLine(y1);
        const uchar *p00 = r0 + x0 * 4, *p10 = r0 + x1 * 4;
        const uchar *p01 = r1 + x0 * 4, *p11 = r1 + x1 * 4;
        return {
            (w00 * p00[0] + w10 * p10[0] + w01 * p01[0] + w11 * p11[0]) * inv255,
            (w00 * p00[1] + w10 * p10[1] + w01 * p01[1] + w11 * p11[1]) * inv255,
            (w00 * p00[2] + w10 * p10[2] + w01 * p01[2] + w11 * p11[2]) * inv255
        };
    }

    const auto *r0 = reinterpret_cast<const QRgb *>(img.constScanLine(y0));
    const auto *r1 = reinterpret_cast<const QRgb *>(img.constScanLine(y1));
    const QRgb c00 = r0[x0], c10 = r0[x1], c01 = r1[x0], c11 = r1[x1];
    return {
        (w00 * qRed(c00) + w10 * qRed(c10) + w01 * qRed(c01) + w11 * qRed(c11)) * inv255,
        (w00 * qGreen(c00) + w10 * qGreen(c10) + w01 * qGreen(c01) + w11 * qGreen(c11)) * inv255,
        (w00 * qBlue(c00) + w10 * qBlue(c10) + w01 * qBlue(c01) + w11 * qBlue(c11)) * inv255
    };
}

inline Vec3 sampleMotionBlurSw(const QImage &img, float u, float v, float bu, float bv) {
    constexpr float kOff[11] = {-0.48f, -0.384f, -0.288f, -0.192f, -0.096f, 0.0f, 0.096f, 0.192f, 0.288f, 0.384f, 0.48f};
    constexpr float kWt[11]  = {0.036f, 0.062f, 0.090f, 0.116f, 0.132f, 0.128f, 0.132f, 0.116f, 0.090f, 0.062f, 0.036f};
    Vec3 acc{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 11; ++i) {
        const Vec3 c = sampleBilinear(img, u + bu * kOff[i], v + bv * kOff[i]);
        acc = acc + c * kWt[i];
    }
    return acc;
}

} // namespace

PageCurlMaterial::PageCurlMaterial() {
    setFlag(QSGMaterial::Blending, true);
    setFlag(QSGMaterial::NoBatching, true);
}

QSGMaterialType *PageCurlMaterial::type() const {
    static QSGMaterialType s_type;
    return &s_type;
}

QSGMaterialShader *PageCurlMaterial::createShader(QSGRendererInterface::RenderMode) const {
    return new PageCurlShader();
}

int PageCurlMaterial::compare(const QSGMaterial *other) const {
    return (this == other) ? 0 : (this < other ? -1 : 1);
}

void renderPageCurlSoftware(QImage &dst,
                            qreal dpr,
                            const QRectF &bookInnerRect,
                            const CurlUniforms &u,
                            const QImage &frontImg,
                            const QImage &backImg) {
    if (frontImg.isNull() || backImg.isNull())
        return;

    const float leafX0 = u.uBookLeaf[0];
    const float leafW = u.uBookLeaf[1];
    const float leafH = u.uBookLeaf[2];
    const float R = std::max(0.5f, u.uBookLeaf[3]);
    const Vec2 M{u.uFold[0], u.uFold[1]};
    const Vec2 N{u.uFold[2], u.uFold[3]};
    const float bell = u.uParams[0];
    const float dir = u.uParams[1];
    const float isDark = u.uParams[2];
    const Vec3 shCol{u.uShadowCol[0], u.uShadowCol[1], u.uShadowCol[2]};
    const float passMode = u.uShadowCol[3];
    const bool drawFronts = (passMode < 1.5f);
    const bool drawBacks = (passMode < 0.5f || passMode > 1.5f);
    const Vec3 hiCol{u.uHiCol[0], u.uHiCol[1], u.uHiCol[2]};
    const float blurPx = u.uHiCol[3];
    const bool twoPage = (std::fabs(dir) < 1.5f);
    const float spineX = (dir >= 0.0f) ? (leafX0 + leafW) : leafX0;

    float rawLx = u.uLight[0];
    float rawLy = u.uLight[1];
    float rawLz = u.uLight[2];
    if (rawLx * rawLx + rawLy * rawLy + rawLz * rawLz < 0.01f) {
        const float invL = 1.0f / std::sqrt(0.68f * 0.68f + 0.50f * 0.50f + 0.54f * 0.54f);
        rawLx = -0.68f * invL;
        rawLy = -0.50f * invL;
        rawLz =  0.54f * invL;
    }
    const float shSoft     = clampf(u.uLight[3], 0.0f, 1.0f);
    const float dirInt     = (u.uLightParams[0] > 0.01f) ? clampf(u.uLightParams[0], 0.35f, 1.80f) : 1.0f;
    const float ambFill    = (u.uLightParams[1] > 0.01f) ? clampf(u.uLightParams[1], 0.12f, 0.88f) : 0.54f;
    const float sheenScale = (u.uLightParams[0] > 0.01f) ? clampf(u.uLightParams[2], 0.0f, 2.5f) : 1.0f;

    const float lN = rawLx * N.x + rawLy * N.y;
    const float lZ = std::max(0.18f, rawLz);
    const float lLen = std::hypot(lN, lZ);
    const Vec2 lightDir{lN / lLen, lZ / lLen};
    const float hLen = std::hypot(lightDir.x, lightDir.y + 1.0f);
    const Vec2 halfVec{lightDir.x / hLen, (lightDir.y + 1.0f) / hLen};
    const float areaWrap = 0.04f + (0.48f - 0.04f) * shSoft;
    const float softAtten = 1.12f + (0.72f - 1.12f) * shSoft;
    const float shStrength = clampf((1.0f - ambFill) * 1.28f * clampf(dirInt, 0.55f, 1.45f) * softAtten, 0.18f, 0.92f);
    const float softMul = 0.26f + (1.75f - 0.26f) * shSoft;

    const float beamContrast = clampf(u.uBeam[0], 0.0f, 1.0f);
    const bool hasBeam = (beamContrast > 0.002f);
    const float beamHalfW = std::max(0.06f, u.uBeam[1]);
    const float beamSoft = std::max(0.006f, u.uBeam[2]);
    const float beamOff = u.uBeam[3];
    const Vec3 beamShCol{u.uBeamSh[0], u.uBeamSh[1], u.uBeamSh[2]};
    const Vec3 beamSunCol{u.uBeamSun[0], u.uBeamSun[1], u.uBeamSun[2]};
    const Vec2 beamTravel{u.uBeamSh[3], u.uBeamSun[3]};
    const float beamSoftMul = clampf(0.28f + beamSoft * 4.5f, 0.28f, 1.25f);
    float beamDrop = 0.0f;
    if (hasBeam) {
        const float sunLuma = std::max(0.15f, beamSunCol.r * 0.2126f + beamSunCol.g * 0.7152f + beamSunCol.b * 0.0722f);
        const float shLuma = std::max(0.08f, beamShCol.r * 0.2126f + beamShCol.g * 0.7152f + beamShCol.b * 0.0722f);
        beamDrop = clampf(1.0f - (shLuma / sunLuma), 0.0f, 0.62f);
    }

    auto toBookUVSw = [&](Vec2 p) -> Vec2 {
        if (twoPage)
            return {0.04f + 0.46f * (p.x / std::max(1.0f, leafW)), 0.03f + 0.94f * (p.y / std::max(1.0f, leafH))};
        return {0.16f + 0.68f * (p.x / std::max(1.0f, leafW)), 0.04f + 0.92f * (p.y / std::max(1.0f, leafH))};
    };
    auto evalBeamSw = [&](Vec2 bookUV) -> float {
        const float du = bookUV.x - 0.50f;
        const float dv = bookUV.y - 0.49f;
        const float perp = std::fabs(du * (-beamTravel.y) + dv * beamTravel.x - beamOff);
        const float along = clampf(du * beamTravel.x + dv * beamTravel.y + 0.65f, 0.0f, 1.5f);
        const float softMulB = 0.32f + (1.85f - 0.32f) * shSoft;
        const float penumbra = (beamSoft + 0.055f * along) * (0.45f + 0.55f * softMulB);
        return smoothstepf(beamHalfW + penumbra, beamHalfW - penumbra, perp);
    };
    auto softComp = [](float v) -> float {
        if (v <= 0.92f)
            return std::max(0.0f, v);
        const float ex = v - 0.92f;
        return 0.92f + ex / (1.0f + ex * 4.5f);
    };

    const int W = dst.width();
    const int H = dst.height();
    const int minX = 0;
    const int maxX = W - 1;
    const int minY = 0;
    const int maxY = H - 1;
    const float invDpr = float(1.0 / dpr);
    const float ox = float(bookInnerRect.left());
    const float oy = float(bookInnerRect.top());

    const float projRatio = clampf(lN / std::max(0.26f, lZ), -1.5f, 2.6f);
    const float reachScale = 0.26f + (1.0f + std::max(0.0f, projRatio) * 1.15f - 0.26f) * smoothstepf(-0.45f, 0.35f, projRatio);
    const float umbraW = 0.64f + (0.40f - 0.64f) * shSoft;
    const float penumW = 1.0f - umbraW;
    const float sideGain = 0.32f + (1.32f - 0.32f) * smoothstepf(-0.65f, 0.55f, lN);
    const float bellRamp = smoothstepf(0.0f, 0.14f, bell);
    const float rollBase = (isDark > 0.5f ? 0.66f : 0.42f) * shStrength * sideGain;
    const float flapStr = (isDark > 0.5f ? 0.54f : 0.40f) * shStrength * bellRamp;
    const float flapBlock = 0.45f + (1.22f - 0.45f) * smoothstepf(0.55f, -0.55f, lN);
    const float bleedAmt = (isDark > 0.5f ? 0.028f : 0.056f) * bell;
    const float rimDir = 0.35f + (1.28f - 0.35f) * smoothstepf(-0.6f, 0.6f, -lightDir.x);
    const float shLen = std::sqrt(std::max(0.05f, shCol.r) * std::max(0.05f, shCol.r)
                                + std::max(0.05f, shCol.g) * std::max(0.05f, shCol.g)
                                + std::max(0.05f, shCol.b) * std::max(0.05f, shCol.b));
    const Vec3 shNorm{(std::max(0.05f, shCol.r) / shLen) * 1.732f,
                      (std::max(0.05f, shCol.g) / shLen) * 1.732f,
                      (std::max(0.05f, shCol.b) / shLen) * 1.732f};
    const Vec3 shTintBase = (isDark > 0.5f) ? Vec3{0.92f, 0.95f, 1.04f} : mix3(Vec3{1.0f, 1.0f, 1.0f}, shNorm, 0.22f);
    const float hiG = std::max(0.5f, hiCol.g);
    const Vec3 hiRatio{hiCol.r / hiG, hiCol.g / hiG, hiCol.b / hiG};
    const float invBeamLz = 0.45f / std::max(0.32f, rawLz);

    for (int py = minY; py <= maxY; ++py) {
        auto *row = reinterpret_cast<QRgb *>(dst.scanLine(py));
        const float ly = (float(py) + 0.5f) * invDpr - oy;

        for (int px = minX; px <= maxX; ++px) {
            const float lx = (float(px) + 0.5f) * invDpr - ox;
            const Vec2 P{lx, ly};
            const float d = (P.x - M.x) * N.x + (P.y - M.y) * N.y;

            Vec4 outCol{0.0f, 0.0f, 0.0f, 0.0f};

            // Layer 1: Under-roll shadow
            if (drawFronts && d < -R * 0.35f) {
                const float distOut = std::max(0.0f, -d - R);
                const Vec2 qSil = P - N * (d + R * kHalfPi);
                const float sdSil = sdLeafSw(qSil, leafX0, leafW, leafH, spineX, twoPage);
                const float blurEdge = std::max(4.0f, R * 0.46f * softMul) + blurPx * 0.25f;
                const float alongMask = smoothstepf(blurEdge, -blurEdge * 0.35f, sdSil);
                const float umbra = std::exp(-distOut / std::max(2.2f, R * 0.28f * reachScale * softMul + blurPx * 0.14f)) * umbraW;
                const float penumbra = std::exp(-distOut / std::max(6.0f, R * 1.25f * reachScale * softMul + blurPx * 0.35f)) * penumW;
                const float rollEnv = (umbra + penumbra) * alongMask * smoothstepf(0.0f, 0.16f, bell);
                float rollShA = rollEnv * rollBase;
                if (hasBeam && rollEnv > 0.002f) {
                    const float gBeam = evalBeamSw(toBookUVSw(P));
                    const float beamBlock = rollEnv * gBeam * beamDrop * 1.15f * smoothstepf(-0.40f, 0.25f, lN);
                    rollShA = std::max(rollShA, beamBlock) + std::min(rollShA, beamBlock) * 0.35f;
                }
                rollShA = clampf(rollShA, 0.0f, 0.80f);
                if (rollShA > 0.002f)
                    outCol = {shCol.r * rollShA, shCol.g * rollShA, shCol.b * rollShA, rollShA};
            }

            // Layer 2: Front turning sheet
            if (drawFronts && d >= -R - 1.0f - blurPx * 0.25f) {
                Vec2 qFront;
                float frontMul = 1.0f;
                float cylCov = 1.0f;
                float frontMotion = 0.0f;
                float zFront = 0.0f;
                float uCylF = 0.0f;
                float nZf = 1.0f;
                if (d >= 0.0f) {
                    qFront = P;
                    const float creaseSh = std::exp(-d / std::max(5.0f, R * 0.52f * softMul)) * 0.14f * shStrength * flapBlock * bell;
                    frontMul = 1.0f - creaseSh;
                } else {
                    uCylF = clampf(-d / R, 0.0f, 1.0f);
                    const float alpha = std::asin(uCylF);
                    qFront = P - N * (d + R * alpha);
                    const float cylSoft = 0.75f + blurPx * 0.14f;
                    cylCov = smoothstepf(R + cylSoft, R - cylSoft, -d);
                    nZf = std::sqrt(std::max(0.0f, 1.0f - uCylF * uCylF));
                    zFront = R * (1.0f - nZf);
                    frontMotion = uCylF * 0.55f;
                }
                const float sdF = sdLeafSw(qFront, leafX0, leafW, leafH, spineX, twoPage);
                const float covF = smoothstepf(0.65f, -0.65f, sdF) * cylCov;
                if (covF > 0.001f) {
                    const float uFr = (qFront.x - leafX0) / leafW;
                    const float vFr = qFront.y / leafH;
                    const float fBlurPx = blurPx * frontMotion;
                    Vec3 fTex;
                    if (fBlurPx > 1.15f) {
                        const float leverF = clampf(std::fabs(qFront.x - spineX) / std::max(1.0f, leafW), 0.0f, 1.0f);
                        const float locF = fBlurPx * (0.15f + 0.85f * leverF);
                        fTex = sampleMotionBlurSw(frontImg, uFr, vFr,
                                                  (N.x / std::max(1.0f, leafW)) * locF,
                                                  (N.y / std::max(1.0f, leafH)) * locF);
                    } else {
                        fTex = sampleBilinear(frontImg, uFr, vFr);
                    }
                    float liveBeamF = 0.0f;
                    if (hasBeam && d < 0.0f) {
                        const float restBeam = evalBeamSw(toBookUVSw(qFront));
                        const Vec2 liveP{P.x - rawLx * zFront * invBeamLz, P.y - rawLy * zFront * invBeamLz};
                        liveBeamF = evalBeamSw(toBookUVSw(liveP));
                        const Vec3 chRest = mix3(beamShCol, beamSunCol, restBeam);
                        const Vec3 chLive = mix3(beamShCol, beamSunCol, liveBeamF);
                        fTex.r *= chLive.r / std::max(0.08f, chRest.r);
                        fTex.g *= chLive.g / std::max(0.08f, chRest.g);
                        fTex.b *= chLive.b / std::max(0.08f, chRest.b);
                    } else if (hasBeam) {
                        liveBeamF = evalBeamSw(toBookUVSw(P));
                    }
                    if (d < 0.0f) {
                        const float beamWrap = 0.08f + (0.22f - 0.08f) * shSoft;
                        const float effWrapF = hasBeam ? (areaWrap + (beamWrap - areaWrap) * (liveBeamF * beamContrast)) : areaWrap;
                        const float rawF = uCylF * lightDir.x + nZf * lightDir.y;
                        const float ndotlF = clampf((rawF + effWrapF) / (1.0f + effWrapF), 0.0f, 1.0f);
                        const float flatRefF = std::max(0.22f, (lightDir.y + effWrapF) / (1.0f + effWrapF));
                        const float ratioF = ndotlF / flatRefF;
                        float relF = (ratioF <= 1.0f)
                            ? (ratioF * 0.72f + std::sqrt(std::max(0.0f, ratioF)) * 0.28f)
                            : (1.0f + (ratioF - 1.0f) / (1.0f + 0.72f * (ratioF - 1.0f)));
                        relF = clampf(relF, 0.0f, 1.32f);
                        const float effAmbF = hasBeam ? (ambFill + (ambFill * 0.65f - ambFill) * (liveBeamF * beamContrast)) : ambFill;
                        const float diffF = effAmbF + (1.0f - effAmbF) * relF;
                        const float cavityF = 1.0f - (0.12f * flapBlock + 0.14f * std::pow(uCylF, 1.45f)) * shStrength;
                        frontMul = 1.0f + (clampf(diffF * cavityF, isDark > 0.5f ? 0.30f : 0.44f, 1.24f) - 1.0f) * bell;
                    }
                    const Vec3 fLit{softComp(fTex.r * frontMul),
                                    softComp(fTex.g * frontMul),
                                    softComp(fTex.b * frontMul)};
                    outCol = overPremulSw({fLit.r * covF, fLit.g * covF, fLit.b * covF, covF}, outCol);
                }
            }

            // Layer 3: Real-time 3D directional cast shadow with sunbeam occlusion
            if (drawBacks) {
                float zEst;
                if (d <= 0.0f) {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    zEst = R * (1.0f + std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl)));
                } else {
                    zEst = 2.0f * R * std::exp(-d / std::max(1.0f, leafW * 0.34f));
                }
                const float zNorm = clampf(zEst / std::max(1.0f, 2.0f * R), 0.0f, 1.0f);
                const float shScale = zEst * 0.92f * (0.45f + 0.55f * bell) / std::max(0.30f, rawLz);
                const Vec2 pSh{P.x + rawLx * shScale, P.y + rawLy * shScale};
                const float dSh = (pSh.x - M.x) * N.x + (pSh.y - M.y) * N.y;

                float sdSh;
                if (dSh >= 0.0f) {
                    const Vec2 qSh = pSh - N * (2.0f * dSh + kPi * R);
                    sdSh = sdLeafSw(qSh, leafX0, leafW, leafH, spineX, twoPage);
                } else {
                    const float uSh = clampf(-dSh / R, 0.0f, 1.0f);
                    const Vec2 qSh = pSh - N * (dSh + R * (kPi - std::asin(uSh)));
                    sdSh = sdLeafSw(qSh, leafX0, leafW, leafH, spineX, twoPage) + std::max(0.0f, -dSh - R);
                }

                const float proxWeight = 0.96f - 0.28f * zNorm;
                const float blurAmb = (3.5f + (std::max(22.0f, R * 0.95f) - 3.5f) * std::pow(zNorm, 0.65f)) * softMul + blurPx * 0.30f;
                const float shT = clampf((sdSh + blurAmb * 0.36f) / std::max(1.0f, blurAmb * 1.55f), 0.0f, 1.0f);
                const float shCurve = 1.0f - shT * shT * (3.0f - 2.0f * shT);
                const float shProfile = shCurve * shCurve + (shCurve - shCurve * shCurve) * (shSoft * 0.50f);
                float flapShA = shProfile * proxWeight * flapStr;

                if (hasBeam) {
                    const float gBeam = evalBeamSw(toBookUVSw(P));
                    if (gBeam > 0.002f) {
                        const float blurBeam = (2.5f + (std::max(14.0f, R * 0.62f) - 2.5f) * std::pow(zNorm, 0.70f)) * beamSoftMul + blurPx * 0.28f;
                        const float bT = clampf((sdSh + blurBeam * 0.28f) / std::max(1.0f, blurBeam * 1.35f), 0.0f, 1.0f);
                        const float bCurve = 1.0f - bT * bT * (3.0f - 2.0f * bT);
                        const float beamBlockA = bCurve * gBeam * beamDrop * 1.28f * proxWeight * bellRamp;
                        flapShA = std::max(flapShA, beamBlockA) + std::min(flapShA, beamBlockA) * 0.38f;
                    }
                }
                flapShA = clampf(flapShA, 0.0f, 0.78f);
                if (flapShA > 0.002f)
                    outCol = overPremulSw({shCol.r * flapShA, shCol.g * flapShA, shCol.b * flapShA, flapShA}, outCol);
            }

            // Layer 4: Curled back sheet with live 3D chiaroscuro & physical N · L shading
            if (drawBacks && d >= -R - 1.0f - blurPx * 0.25f) {
                Vec2 qBack;
                float nN = 0.0f, nZ = 1.0f, cylCov = 1.0f, zBack = 0.0f;
                if (d >= 0.0f) {
                    qBack = P - N * (2.0f * d + kPi * R);
                    const float uFlat = d / std::max(8.0f, R * 1.6f);
                    nN = 0.14f * uFlat * std::exp(-uFlat);
                    nZ = std::sqrt(std::max(0.0f, 1.0f - nN * nN));
                    zBack = 2.0f * R * std::exp(-d / std::max(1.0f, leafW * 0.34f));
                } else {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    const float alpha = std::asin(uCyl);
                    qBack = P - N * (d + R * (kPi - alpha));
                    nN = -uCyl;
                    nZ = std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl));
                    const float cylSoft = 0.70f + blurPx * 0.16f;
                    cylCov = smoothstepf(R + cylSoft, R - cylSoft, -d);
                    zBack = R * (1.0f + nZ);
                }

                const float leverB = clampf(std::fabs(qBack.x - spineX) / std::max(1.0f, leafW), 0.0f, 1.0f);
                const float localBlurPx = blurPx * (0.08f + 0.92f * std::pow(leverB, 1.12f));

                const float sdB = sdLeafSw(qBack, leafX0, leafW, leafH, spineX, twoPage);
                const float edgeBlur = localBlurPx * 0.26f;
                const float covB = smoothstepf(0.65f + edgeBlur, -(0.65f + edgeBlur * 0.35f), sdB) * cylCov;
                if (covB > 0.001f) {
                    const float uF = clampf((qBack.x - leafX0) / leafW, 0.001f, 0.999f);
                    const float vF = clampf(qBack.y / leafH, 0.001f, 0.999f);
                    const float uB = 1.0f - uF;
                    Vec3 paperCol;
                    if (twoPage) {
                        Vec3 bTex;
                        if (localBlurPx > 0.85f) {
                            bTex = sampleMotionBlurSw(backImg, uB, vF,
                                                      (N.x / std::max(1.0f, leafW)) * localBlurPx,
                                                      (-N.y / std::max(1.0f, leafH)) * localBlurPx);
                        } else {
                            bTex = sampleBilinear(backImg, uB, vF);
                        }
                        paperCol = bTex;
                        if (bell > 0.04f) {
                            const Vec3 fBleed = sampleBilinear(frontImg, uF, vF);
                            paperCol = mix3(bTex, fBleed, bleedAmt);
                        }
                    } else {
                        const Vec3 basePaper = sampleBilinear(frontImg, 0.02f, 0.5f);
                        const Vec3 fBleed = sampleBilinear(frontImg, uF, vF);
                        paperCol = mix3(basePaper, fBleed, isDark > 0.5f ? 0.08f : 0.14f);
                    }

                    float liveBeamB = 0.0f;
                    if (hasBeam) {
                        Vec2 restBackPos;
                        if (twoPage) {
                            const float backOriginX = (dir >= 0.0f) ? leafW : 0.0f;
                            restBackPos = {backOriginX + uB * leafW, vF * leafH};
                        } else {
                            restBackPos = {0.02f * leafW, 0.5f * leafH};
                        }
                        const float restBeam = evalBeamSw(toBookUVSw(restBackPos));
                        const Vec2 liveP{P.x - rawLx * zBack * invBeamLz, P.y - rawLy * zBack * invBeamLz};
                        liveBeamB = evalBeamSw(toBookUVSw(liveP));
                        const Vec3 chRest = mix3(beamShCol, beamSunCol, restBeam);
                        const Vec3 chLive = mix3(beamShCol, beamSunCol, liveBeamB);
                        paperCol.r *= chLive.r / std::max(0.08f, chRest.r);
                        paperCol.g *= chLive.g / std::max(0.08f, chRest.g);
                        paperCol.b *= chLive.b / std::max(0.08f, chRest.b);
                    }

                    const float sunWeight = hasBeam ? (0.28f + 0.72f * liveBeamB) : 1.0f;
                    const float beamWrap = 0.08f + (0.22f - 0.08f) * shSoft;
                    const float effWrap = hasBeam ? (areaWrap + (beamWrap - areaWrap) * (liveBeamB * beamContrast)) : areaWrap;
                    const float shAmb = ambFill + (0.78f - ambFill) * (beamContrast * 0.55f);
                    const float effAmb = hasBeam ? (shAmb + (ambFill * 0.58f - shAmb) * (liveBeamB * beamContrast)) : ambFill;

                    const float flatRef = std::max(0.22f, (lightDir.y + effWrap) / (1.0f + effWrap));
                    const float rawDot = nN * lightDir.x + nZ * lightDir.y;
                    const float ndotl = clampf((rawDot + effWrap) / (1.0f + effWrap), 0.0f, 1.0f);
                    const float ndoth = std::max(0.0f, nN * halfVec.x + nZ * halfVec.y);
                    const float ratio = ndotl / flatRef;
                    float relLit = (ratio <= 1.0f)
                        ? (ratio * 0.74f + std::sqrt(std::max(0.0f, ratio)) * 0.26f)
                        : (1.0f + (ratio - 1.0f) / (1.0f + 0.62f * (ratio - 1.0f)));
                    relLit = clampf(1.0f + (relLit - 1.0f) * sunWeight, 0.0f, 1.48f);

                    const float diffMul = effAmb + (1.0f - effAmb) * relLit;
                    const float lipSoft = 1.0f - (1.0f - smoothstepf(0.0f, 0.24f, nZ)) * (isDark > 0.5f ? 0.20f : 0.10f) * shStrength;
                    const float velvet = std::pow(ndoth, 2.5f) * (1.0f - nZ) * (isDark > 0.5f ? 0.032f : 0.055f)
                                       * sheenScale * clampf(dirInt, 0.4f, 1.4f) * sunWeight;
                    const float maxBoost = hasBeam ? (1.16f + (1.34f - 1.16f) * (liveBeamB * beamContrast)) : 1.22f;
                    const float litMul = 1.0f + (clampf(diffMul * lipSoft + velvet, isDark > 0.5f ? 0.34f : 0.48f, maxBoost) - 1.0f) * bell;

                    const float shAmt = clampf((1.0f - litMul) * 0.55f, 0.0f, 0.42f);
                    const Vec3 shMix = mix3(Vec3{1.0f, 1.0f, 1.0f}, shTintBase, shAmt);
                    const float backGlow = std::pow(nZ, 1.4f) * (1.0f - nZ) * 4.0f * std::max(0.0f, relLit - 0.85f)
                                         * (isDark > 0.5f ? 0.030f : 0.055f) * sunWeight * bell;
                    Vec3 litCol{
                        softComp(paperCol.r * litMul * shMix.r * (1.0f + backGlow * hiRatio.r)),
                        softComp(paperCol.g * litMul * shMix.g * (1.0f + backGlow * hiRatio.g)),
                        softComp(paperCol.b * litMul * shMix.b * (1.0f + backGlow * hiRatio.b))
                    };

                    const float rimDamp = 1.0f / (1.0f + localBlurPx * 0.09f);
                    const float rimCatch = smoothstepf(1.35f + edgeBlur * 0.25f, 0.0f, std::fabs(sdB))
                                         * (isDark > 0.5f ? 0.08f : 0.13f) * rimDir * sheenScale * sunWeight * bell * rimDamp;
                    litCol = mix3(litCol, hiCol, clampf(rimCatch, 0.0f, 0.20f));

                    outCol = overPremulSw({litCol.r * covB, litCol.g * covB, litCol.b * covB, covB}, outCol);
                }
            }

            if (outCol.a > 0.002f) {
                const QRgb bg = row[px];
                const float invA = 1.0f - outCol.a;
                const int rr = clampf(outCol.r * 255.0f + qRed(bg) * invA + 0.5f, 0.0f, 255.0f);
                const int gg = clampf(outCol.g * 255.0f + qGreen(bg) * invA + 0.5f, 0.0f, 255.0f);
                const int bb = clampf(outCol.b * 255.0f + qBlue(bg) * invA + 0.5f, 0.0f, 255.0f);
                row[px] = qRgba(rr, gg, bb, 255);
            }
        }
    }
}

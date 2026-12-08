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

    // Pass mode 3.0: static resting page leaf with silky 256-level analytic sub-pixel AA
    // along the exact curved top & bottom edges (zero jagged polygon stair-stepping!).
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

    float lN = dot(rawL.xy, N);
    float lZ = max(0.18, rawL.z);
    vec2 lightDir = normalize(vec2(lN, lZ));
    vec2 halfVec  = normalize(lightDir + vec2(0.0, 1.0));
    float shStrength = clamp((1.0 - ambFill) * 1.35 * clamp(dirInt, 0.55, 1.40), 0.18, 0.95);
    float softMul    = mix(0.24, 2.05, shSoft);

    vec4 outCol = vec4(0.0);

    // Layer 1: Under-roll two-lobe Gaussian soft cast shadow (behind rolling cylinder).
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

    // Layer 2: Front turning sheet (flat remaining leaf + lower concave cylinder half).
    if (drawFronts && d >= -R - 1.0 - blurPx * 0.25) {
        vec2 qFront;
        float frontAO = 0.0;
        float frontCatch = 0.0;
        float cylCov = 1.0;
        float frontMotion = 0.0;

        if (d >= 0.0) {
            qFront = P;
            float flapBlock = mix(0.42, 1.25, smoothstep(0.55, -0.55, lN));
            frontAO = exp(-d / max(4.0, R * 0.48 * softMul)) * 0.12 * shStrength * flapBlock * bell;
        } else {
            float uCyl = clamp(-d / R, 0.0, 1.0);
            float alpha = asin(uCyl);
            qFront = P - N * (d + R * alpha);
            float cylSoft = 0.75 + blurPx * 0.14;
            cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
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
                fTex = TEX_SAMPLE(uFrontTex, uvFront).rgb;
            }
            vec3 fLit = mix(fTex, shCol, frontAO);
            if (frontCatch > 0.001)
                fLit = mix(fLit, hiCol, frontCatch);
            outCol = overPremul(vec4(fLit * covF, covF), outCol);
        }
    }

    // Layers 3 & 4: Curled back sheet + analytic SDF cast shadow.
    // Evaluate back-flap coverage FIRST so opaque flap pixels skip the shadow SDF completely!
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
                        paperCol = mix(bTex, fBleed, (isDark > 0.5 ? 0.028 : 0.062) * bell);
                    }
                } else {
                    vec3 basePaper = TEX_SAMPLE_LOD(uFrontTex, vec2(0.02, 0.5), 3.0).rgb;
                    vec3 fBleed = TEX_SAMPLE(uFrontTex, uvF).rgb;
                    paperCol = mix(basePaper, fBleed, isDark > 0.5 ? 0.08 : 0.14);
                }

                float shadeAmt;
                float hiAmt;
                float sssAmt = 0.0;
                float flatRef = max(0.20, lightDir.y);
                if (d >= 0.0) {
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

                vec3 sssTint = (isDark > 0.5) ? vec3(0.30, 0.33, 0.42) : mix(vec3(1.00, 0.965, 0.875), hiCol, 0.35);
                vec3 litCol = mix(paperCol, shCol, shadeAmt);
                litCol = mix(litCol, sssTint, clamp(sssAmt, 0.0, 0.18));
                litCol = mix(litCol, hiCol, clamp(hiAmt, 0.0, 0.52));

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
    const float shStrength = clampf((1.0f - ambFill) * 1.35f * clampf(dirInt, 0.55f, 1.40f), 0.18f, 0.95f);
    const float softMul = 0.24f + (2.05f - 0.24f) * shSoft;

    const int W = dst.width();
    const int H = dst.height();
    // Allow grabbed/turning pages to extend freely over the stacked fore-edges, leather borders, and desk!
    const int minX = 0;
    const int maxX = W - 1;
    const int minY = 0;
    const int maxY = H - 1;
    const float invDpr = float(1.0 / dpr);
    const float ox = float(bookInnerRect.left());
    const float oy = float(bookInnerRect.top());

    const float projRatio = clampf(lN / std::max(0.26f, lZ), -1.5f, 2.6f);
    const float reachScale = 0.24f + (1.0f + std::max(0.0f, projRatio) * 1.18f - 0.24f) * smoothstepf(-0.45f, 0.35f, projRatio);
    const float sideGain = 0.24f + (1.38f - 0.24f) * smoothstepf(-0.65f, 0.55f, lN);
    const float rollStr = (isDark > 0.5f ? 0.72f : 0.46f) * shStrength * sideGain * smoothstepf(0.0f, 0.16f, bell);
    const float flapStr = (isDark > 0.5f ? 0.58f : 0.42f) * shStrength * smoothstepf(0.0f, 0.14f, bell);
    const float flapBlock = 0.42f + (1.25f - 0.42f) * smoothstepf(0.55f, -0.55f, lN);
    const float bleedAmt = (isDark > 0.5f ? 0.028f : 0.062f) * bell;
    const Vec3 sssTint = (isDark > 0.5f) ? Vec3{0.30f, 0.33f, 0.42f} : mix3(Vec3{1.00f, 0.965f, 0.875f}, hiCol, 0.35f);
    const float flatRef = std::max(0.20f, lightDir.y);
    const float rimDir = 0.35f + (1.35f - 0.35f) * smoothstepf(-0.6f, 0.6f, -lightDir.x);

    for (int py = minY; py <= maxY; ++py) {
        auto *row = reinterpret_cast<QRgb *>(dst.scanLine(py));
        const float ly = (float(py) + 0.5f) * invDpr - oy;

        for (int px = minX; px <= maxX; ++px) {
            const float lx = (float(px) + 0.5f) * invDpr - ox;
            const Vec2 P{lx, ly};
            const float d = (P.x - M.x) * N.x + (P.y - M.y) * N.y;

            Vec4 outCol{0.0f, 0.0f, 0.0f, 0.0f};

            // Layer 1: Under-roll shadow (physically elongated away from L!)
            if (drawFronts && d < -R * 0.35f) {
                const float distOut = std::max(0.0f, -d - R);
                const Vec2 qSil = P - N * (d + R * kHalfPi);
                const float sdSil = sdLeafSw(qSil, leafX0, leafW, leafH, spineX, twoPage);
                const float blurEdge = std::max(4.0f, R * 0.42f * softMul) + blurPx * 0.25f;
                const float alongMask = smoothstepf(blurEdge, -blurEdge * 0.25f, sdSil);
                const float umbra = std::exp(-distOut / std::max(1.8f, R * 0.24f * reachScale * softMul + blurPx * 0.14f)) * 0.65f;
                const float penumbra = std::exp(-distOut / std::max(4.5f, R * 1.15f * reachScale * softMul + blurPx * 0.35f)) * 0.35f;
                const float rollShA = clampf((umbra + penumbra) * alongMask * rollStr, 0.0f, 0.88f);
                outCol = {shCol.r * rollShA, shCol.g * rollShA, shCol.b * rollShA, rollShA};
            }

            // Layer 2: Front turning sheet
            if (drawFronts && d >= -R - 1.0f - blurPx * 0.25f) {
                Vec2 qFront;
                float frontAO = 0.0f;
                float frontCatch = 0.0f;
                float cylCov = 1.0f;
                float frontMotion = 0.0f;
                if (d >= 0.0f) {
                    qFront = P;
                    frontAO = std::exp(-d / std::max(4.0f, R * 0.48f * softMul)) * 0.12f * shStrength * flapBlock * bell;
                } else {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    const float alpha = std::asin(uCyl);
                    qFront = P - N * (d + R * alpha);
                    const float cylSoft = 0.75f + blurPx * 0.14f;
                    cylCov = smoothstepf(R + cylSoft, R - cylSoft, -d);
                    const float nZf = std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl));
                    const float ndotlF = std::max(0.0f, uCyl * lightDir.x + nZf * lightDir.y);
                    const float relF = clampf(ndotlF / flatRef, 0.0f, 1.30f);
                    const float dirDarkF = clampf((1.0f - relF) * shStrength * (isDark > 0.5f ? 0.62f : 0.48f), 0.0f, 0.62f);
                    const float cavityF = (0.05f + 0.16f * std::pow(uCyl, 1.35f)) * shStrength;
                    frontAO = clampf((dirDarkF + cavityF) * bell, 0.0f, 0.68f);
                    frontCatch = clampf((relF - 1.0f) * 0.35f * dirInt * bell, 0.0f, 0.18f);
                    frontMotion = uCyl * 0.55f;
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
                    Vec3 fLit = mix3(fTex, shCol, frontAO);
                    if (frontCatch > 0.001f)
                        fLit = mix3(fLit, hiCol, frontCatch);
                    outCol = overPremulSw({fLit.r * covF, fLit.g * covF, fLit.b * covF, covF}, outCol);
                }
            }

            // Layer 3: True 3D directional SDF flap cast shadow
            if (drawBacks) {
                float zEst;
                if (d <= 0.0f) {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    zEst = R * (1.0f + std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl)));
                } else {
                    zEst = 2.0f * R * std::exp(-d / std::max(1.0f, leafW * 0.34f));
                }
                const float zNorm = clampf(zEst / std::max(1.0f, 2.0f * R), 0.0f, 1.0f);
                const float shScale = zEst * 0.88f * (0.45f + 0.55f * bell) / std::max(0.30f, rawLz);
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

                const float blurFlap = (3.2f + (std::max(24.0f, R * 0.95f) - 3.2f) * std::pow(zNorm, 0.72f)) * softMul + blurPx * 0.32f;
                const float shT = clampf((sdSh + blurFlap * 0.28f) / std::max(1.0f, blurFlap * 1.55f), 0.0f, 1.0f);
                const float shCurve = 1.0f - shT * shT * (3.0f - 2.0f * shT);
                const float flapShA = shCurve * shCurve * (0.30f + 0.70f * zNorm) * flapStr;
                if (flapShA > 0.002f)
                    outCol = overPremulSw({shCol.r * flapShA, shCol.g * flapShA, shCol.b * flapShA, flapShA}, outCol);
            }

            // Layer 4: Curled back sheet
            if (drawBacks && d >= -R - 1.0f - blurPx * 0.25f) {
                Vec2 qBack;
                float nN = 0.0f, nZ = 1.0f, cylCov = 1.0f, valleyDecay = 1.0f;
                if (d >= 0.0f) {
                    qBack = P - N * (2.0f * d + kPi * R);
                    valleyDecay = std::exp(-d / std::max(6.0f, R * 0.95f));
                } else {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    const float alpha = std::asin(uCyl);
                    qBack = P - N * (d + R * (kPi - alpha));
                    nN = -uCyl;
                    nZ = std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl));
                    const float cylSoft = 0.70f + blurPx * 0.16f;
                    cylCov = smoothstepf(R + cylSoft, R - cylSoft, -d);
                    valleyDecay = std::exp(-uCyl * 2.1f);
                }

                const float leverB = clampf(std::fabs(qBack.x - spineX) / std::max(1.0f, leafW), 0.0f, 1.0f);
                const float localBlurPx = blurPx * (0.08f + 0.92f * std::pow(leverB, 1.12f));

                const float sdB = sdLeafSw(qBack, leafX0, leafW, leafH, spineX, twoPage);
                const float edgeBlur = localBlurPx * 0.26f;
                const float covB = smoothstepf(0.65f + edgeBlur, -(0.65f + edgeBlur * 0.35f), sdB) * cylCov;
                if (covB > 0.001f) {
                    const float uF = clampf((qBack.x - leafX0) / leafW, 0.001f, 0.999f);
                    const float vF = clampf(qBack.y / leafH, 0.001f, 0.999f);
                    Vec3 paperCol;
                    if (twoPage) {
                        Vec3 bTex;
                        if (localBlurPx > 0.85f) {
                            bTex = sampleMotionBlurSw(backImg, 1.0f - uF, vF,
                                                      (N.x / std::max(1.0f, leafW)) * localBlurPx,
                                                      (-N.y / std::max(1.0f, leafH)) * localBlurPx);
                        } else {
                            bTex = sampleBilinear(backImg, 1.0f - uF, vF);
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

                    float shadeAmt = 0.0f;
                    float hiAmt = 0.0f;
                    float sssAmt = 0.0f;
                    if (d >= 0.0f) {
                        const float flapSlopeN = 0.30f * valleyDecay;
                        const float flapSlopeZ = std::sqrt(std::max(0.0f, 1.0f - flapSlopeN * flapSlopeN));
                        const float ndotlFlap = std::max(0.0f, flapSlopeN * lightDir.x + flapSlopeZ * lightDir.y);
                        const float ndothFlap = std::max(0.0f, flapSlopeN * halfVec.x + flapSlopeZ * halfVec.y);
                        const float relFlap = clampf(ndotlFlap / flatRef, 0.0f, 1.30f);
                        const float diffDark = clampf((1.0f - relFlap) * shStrength * (isDark > 0.5f ? 0.56f : 0.44f), 0.0f, 0.54f);
                        const float valleyAO = valleyDecay * (isDark > 0.5f ? 0.14f : 0.08f) * shStrength;
                        shadeAmt = clampf((diffDark + valleyAO) * bell, 0.0f, 0.58f);
                        const float flapCatch = clampf((relFlap - 1.0f) * 0.48f * dirInt, 0.0f, 0.24f);
                        const float flapSpec = std::pow(ndothFlap, 7.0f) * 0.22f * sheenScale * dirInt * valleyDecay;
                        hiAmt = (flapCatch + flapSpec) * (isDark > 0.5f ? 0.48f : 1.0f) * bell;
                        sssAmt = valleyDecay * (0.4f + 0.6f * std::max(0.0f, -lightDir.x)) * (isDark > 0.5f ? 0.045f : 0.095f) * bell;
                    } else {
                        const float ndotl = std::max(0.0f, nN * lightDir.x + nZ * lightDir.y);
                        const float ndoth = std::max(0.0f, nN * halfVec.x + nZ * halfVec.y);
                        const float relLit = clampf(ndotl / flatRef, 0.0f, 1.38f);
                        const float specTight = std::pow(ndoth, 18.0f);
                        const float specBroad = std::pow(ndoth, 5.5f) * 0.42f;
                        const float fresnel = std::pow(1.0f - nZ, 2.5f) * smoothstepf(0.0f, 0.28f, nZ) * (0.35f + 0.65f * clampf(relLit, 0.0f, 1.0f));

                        const float lipDark = (1.0f - smoothstepf(0.0f, 0.30f, nZ)) * (isDark > 0.5f ? 0.30f : 0.18f) * shStrength;
                        const float diffDark = clampf((1.0f - relLit) * shStrength * (isDark > 0.5f ? 0.68f : 0.56f), 0.0f, 0.64f);
                        const float valleyAO = valleyDecay * (isDark > 0.5f ? 0.14f : 0.08f) * shStrength;
                        shadeAmt = clampf((lipDark + diffDark + valleyAO) * bell, 0.0f, 0.68f);
                        const float catchLit = clampf((relLit - 1.0f) * 0.52f * dirInt, 0.0f, 0.26f);
                        hiAmt = (((specTight + specBroad) * (isDark > 0.5f ? 0.18f : 0.38f) * sheenScale * dirInt)
                               + catchLit * (isDark > 0.5f ? 0.55f : 1.0f)
                               + fresnel * (isDark > 0.5f ? 0.08f : 0.17f) * sheenScale) * bell;
                        sssAmt = std::pow(nZ, 1.35f) * smoothstepf(0.05f, 0.55f, bell) * (0.45f + 0.55f * clampf(relLit, 0.0f, 1.0f)) * (isDark > 0.5f ? 0.055f : 0.115f);
                    }

                    Vec3 litCol = mix3(paperCol, shCol, shadeAmt);
                    litCol = mix3(litCol, sssTint, clampf(sssAmt, 0.0f, 0.18f));
                    litCol = mix3(litCol, hiCol, clampf(hiAmt, 0.0f, 0.52f));

                    const float rimDamp = 1.0f / (1.0f + localBlurPx * 0.09f);
                    const float rimCatch = smoothstepf(1.55f + edgeBlur * 0.25f, 0.0f, std::fabs(sdB))
                                         * (isDark > 0.5f ? 0.16f : 0.32f) * rimDir * sheenScale * bell * rimDamp;
                    litCol = mix3(litCol, hiCol, clampf(rimCatch, 0.0f, 0.45f));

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

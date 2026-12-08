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
        rawL = vec3(-0.56, -0.44, 0.70);
    vec2 lightDir = normalize(vec2(dot(rawL.xy, N), max(0.28, rawL.z)));
    vec2 halfVec  = normalize(lightDir + vec2(0.0, 1.0));

    vec4 outCol = vec4(0.0);

    // Layer 1: Under-roll two-lobe Gaussian soft cast shadow (behind rolling cylinder).
    if (drawFronts && d < -R * 0.4) {
        float distOut = max(0.0, -d - R);
        vec2 qSil = P - N * (d + R * HALF_PI);
        float sdSil = sdLeaf(qSil, leafX0, leafW, leafH, spineX, twoPage);
        float blurEdge = max(8.0, R * 0.48) + blurPx * 0.25;
        float alongMask = smoothstep(blurEdge, -blurEdge * 0.25, sdSil);

        float umbra    = exp(-distOut / max(2.5, R * 0.22 + blurPx * 0.14)) * 0.62;
        float penumbra = exp(-distOut / max(8.0, R * 1.15 + blurPx * 0.35)) * 0.38;
        float rollStr  = (isDark > 0.5 ? 0.66 : 0.36) * smoothstep(0.0, 0.16, bell);
        float rollShA  = clamp((umbra + penumbra) * alongMask * rollStr, 0.0, 0.85);
        outCol = vec4(shCol * rollShA, rollShA);
    }

    // Layer 2: Front turning sheet (flat remaining leaf + lower concave cylinder half).
    if (drawFronts && d >= -R - 1.0 - blurPx * 0.25) {
        vec2 qFront;
        float frontAO = 0.0;
        float cylCov = 1.0;
        float frontMotion = 0.0;

        if (d >= 0.0) {
            qFront = P;
            frontAO = exp(-d / max(4.0, R * 0.45)) * 0.06 * bell;
        } else {
            float uCyl = clamp(-d / R, 0.0, 1.0);
            float alpha = asin(uCyl);
            qFront = P - N * (d + R * alpha);
            float cylSoft = 0.75 + blurPx * 0.14;
            cylCov = smoothstep(R + cylSoft, R - cylSoft, -d);
            frontAO = (0.06 + 0.26 * pow(uCyl, 1.25)) * bell;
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
                if (d >= 0.0) {
                    float diffDark = (1.0 - lightDir.y) * (isDark > 0.5 ? 0.25 : 0.13) * valleyDecay;
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.21 : 0.13);
                    shadeAmt = clamp((diffDark + valleyAO) * bell, 0.0, 0.52);
                    hiAmt = 0.78 * (isDark > 0.5 ? 0.14 : 0.34) * valleyDecay * bell;
                    sssAmt = valleyDecay * (isDark > 0.5 ? 0.045 : 0.095) * bell;
                } else {
                    float ndotl   = max(0.0, nN * lightDir.x + nZ * lightDir.y);
                    float ndoth   = max(0.0, nN * halfVec.x + nZ * halfVec.y);
                    float specTight = pow(ndoth, 18.0);
                    float specBroad = pow(ndoth, 5.5) * 0.42;
                    float fresnel   = pow(1.0 - nZ, 2.5) * smoothstep(0.0, 0.28, nZ);

                    float lipDark  = (1.0 - smoothstep(0.0, 0.34, nZ)) * (isDark > 0.5 ? 0.36 : 0.23);
                    float diffDark = (1.0 - ndotl) * (isDark > 0.5 ? 0.25 : 0.13);
                    float valleyAO = valleyDecay * (isDark > 0.5 ? 0.21 : 0.13);
                    shadeAmt = clamp((lipDark + diffDark + valleyAO) * bell, 0.0, 0.54);
                    hiAmt = ((specTight + specBroad) * (isDark > 0.5 ? 0.14 : 0.34)
                           + fresnel * (isDark > 0.5 ? 0.08 : 0.17)) * bell;
                    sssAmt = pow(nZ, 1.35) * smoothstep(0.05, 0.55, bell) * (isDark > 0.5 ? 0.055 : 0.115);
                }

                vec3 sssTint = (isDark > 0.5) ? vec3(0.30, 0.33, 0.42) : vec3(1.00, 0.965, 0.875);
                vec3 litCol = mix(paperCol, shCol, shadeAmt);
                litCol = mix(litCol, sssTint, clamp(sssAmt, 0.0, 0.16));
                litCol = mix(litCol, hiCol, clamp(hiAmt, 0.0, 0.44));

                float rimDamp = 1.0 / (1.0 + localBlurPx * 0.09);
                float rimCatch = smoothstep(1.55 + edgeBlur * 0.25, 0.0, abs(sdB))
                               * (isDark > 0.5 ? 0.16 : 0.32) * bell * rimDamp;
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

            vec2 shOffset = (N * 0.14 - rawL.xy * 0.34) * zEst * (0.45 + 0.55 * bell);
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
        rawLx = -0.56f;
        rawLy = -0.44f;
        rawLz = 0.70f;
    }
    const float lN = rawLx * N.x + rawLy * N.y;
    const float lZ = std::max(0.28f, rawLz);
    const float lLen = std::hypot(lN, lZ);
    const Vec2 lightDir{lN / lLen, lZ / lLen};
    const float hLen = std::hypot(lightDir.x, lightDir.y + 1.0f);
    const Vec2 halfVec{lightDir.x / hLen, (lightDir.y + 1.0f) / hLen};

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

    const float rollStr = (isDark > 0.5f ? 0.66f : 0.36f) * smoothstepf(0.0f, 0.16f, bell);
    const float flapStr = (isDark > 0.5f ? 0.44f : 0.24f) * smoothstepf(0.0f, 0.15f, bell);
    const float bleedAmt = (isDark > 0.5f ? 0.028f : 0.062f) * bell;
    const Vec3 sssTint = (isDark > 0.5f) ? Vec3{0.30f, 0.33f, 0.42f} : Vec3{1.00f, 0.965f, 0.875f};

    for (int py = minY; py <= maxY; ++py) {
        auto *row = reinterpret_cast<QRgb *>(dst.scanLine(py));
        const float ly = (float(py) + 0.5f) * invDpr - oy;

        for (int px = minX; px <= maxX; ++px) {
            const float lx = (float(px) + 0.5f) * invDpr - ox;
            const Vec2 P{lx, ly};
            const float d = (P.x - M.x) * N.x + (P.y - M.y) * N.y;

            Vec4 outCol{0.0f, 0.0f, 0.0f, 0.0f};

            // Layer 1: Under-roll shadow
            if (drawFronts && d < -R * 0.4f) {
                const float distOut = std::max(0.0f, -d - R);
                const Vec2 qSil = P - N * (d + R * kHalfPi);
                const float sdSil = sdLeafSw(qSil, leafX0, leafW, leafH, spineX, twoPage);
                const float blurEdge = std::max(8.0f, R * 0.48f) + blurPx * 0.25f;
                const float alongMask = smoothstepf(blurEdge, -blurEdge * 0.25f, sdSil);
                const float umbra = std::exp(-distOut / std::max(2.5f, R * 0.22f + blurPx * 0.14f)) * 0.62f;
                const float penumbra = std::exp(-distOut / std::max(8.0f, R * 1.15f + blurPx * 0.35f)) * 0.38f;
                const float rollShA = clampf((umbra + penumbra) * alongMask * rollStr, 0.0f, 0.85f);
                outCol = {shCol.r * rollShA, shCol.g * rollShA, shCol.b * rollShA, rollShA};
            }

            // Layer 2: Front turning sheet
            if (drawFronts && d >= -R - 1.0f - blurPx * 0.25f) {
                Vec2 qFront;
                float frontAO = 0.0f;
                float cylCov = 1.0f;
                float frontMotion = 0.0f;
                if (d >= 0.0f) {
                    qFront = P;
                    frontAO = std::exp(-d / std::max(4.0f, R * 0.45f)) * 0.06f * bell;
                } else {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    const float alpha = std::asin(uCyl);
                    qFront = P - N * (d + R * alpha);
                    const float cylSoft = 0.75f + blurPx * 0.14f;
                    cylCov = smoothstepf(R + cylSoft, R - cylSoft, -d);
                    frontAO = (0.06f + 0.26f * std::pow(uCyl, 1.25f)) * bell;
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
                    const Vec3 fLit = mix3(fTex, shCol, frontAO);
                    outCol = overPremulSw({fLit.r * covF, fLit.g * covF, fLit.b * covF, covF}, outCol);
                }
            }

            // Layer 3: Analytic SDF flap cast shadow
            if (drawBacks) {
                float zEst;
                if (d <= 0.0f) {
                    const float uCyl = clampf(-d / R, 0.0f, 1.0f);
                    zEst = R * (1.0f + std::sqrt(std::max(0.0f, 1.0f - uCyl * uCyl)));
                } else {
                    zEst = 2.0f * R * std::exp(-d / std::max(1.0f, leafW * 0.34f));
                }
                const float zNorm = clampf(zEst / std::max(1.0f, 2.0f * R), 0.0f, 1.0f);
                const float shScale = zEst * (0.45f + 0.55f * bell);
                const Vec2 pSh{P.x - (N.x * 0.14f - rawLx * 0.34f) * shScale,
                               P.y - (N.y * 0.14f - rawLy * 0.34f) * shScale};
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

                const float blurFlap = 6.0f + (std::max(22.0f, R * 0.85f) - 6.0f) * std::pow(zNorm, 0.72f) + blurPx * 0.32f;
                const float shT = clampf((sdSh + blurFlap * 0.30f) / std::max(1.0f, blurFlap * 1.65f), 0.0f, 1.0f);
                const float shCurve = 1.0f - shT * shT * (3.0f - 2.0f * shT);
                const float flapShA = shCurve * shCurve * (0.28f + 0.72f * zNorm) * flapStr;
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
                        const float diffDark = (1.0f - lightDir.y) * (isDark > 0.5f ? 0.25f : 0.13f) * valleyDecay;
                        const float valleyAO = valleyDecay * (isDark > 0.5f ? 0.21f : 0.13f);
                        shadeAmt = clampf((diffDark + valleyAO) * bell, 0.0f, 0.52f);
                        hiAmt = 0.78f * (isDark > 0.5f ? 0.14f : 0.34f) * valleyDecay * bell;
                        sssAmt = valleyDecay * (isDark > 0.5f ? 0.045f : 0.095f) * bell;
                    } else {
                        const float ndotl = std::max(0.0f, nN * lightDir.x + nZ * lightDir.y);
                        const float ndoth = std::max(0.0f, nN * halfVec.x + nZ * halfVec.y);
                        const float specTight = std::pow(ndoth, 18.0f);
                        const float specBroad = std::pow(ndoth, 5.5f) * 0.42f;
                        const float fresnel = std::pow(1.0f - nZ, 2.5f) * smoothstepf(0.0f, 0.28f, nZ);

                        const float lipDark = (1.0f - smoothstepf(0.0f, 0.34f, nZ)) * (isDark > 0.5f ? 0.36f : 0.23f);
                        const float diffDark = (1.0f - ndotl) * (isDark > 0.5f ? 0.25f : 0.13f);
                        const float valleyAO = valleyDecay * (isDark > 0.5f ? 0.21f : 0.13f);
                        shadeAmt = clampf((lipDark + diffDark + valleyAO) * bell, 0.0f, 0.54f);
                        hiAmt = ((specTight + specBroad) * (isDark > 0.5f ? 0.14f : 0.34f)
                               + fresnel * (isDark > 0.5f ? 0.08f : 0.17f)) * bell;
                        sssAmt = std::pow(nZ, 1.35f) * smoothstepf(0.05f, 0.55f, bell) * (isDark > 0.5f ? 0.055f : 0.115f);
                    }

                    Vec3 litCol = mix3(paperCol, shCol, shadeAmt);
                    litCol = mix3(litCol, sssTint, clampf(sssAmt, 0.0f, 0.16f));
                    litCol = mix3(litCol, hiCol, clampf(hiAmt, 0.0f, 0.44f));

                    const float rimDamp = 1.0f / (1.0f + localBlurPx * 0.09f);
                    const float rimCatch = smoothstepf(1.55f + edgeBlur * 0.25f, 0.0f, std::fabs(sdB))
                                         * (isDark > 0.5f ? 0.16f : 0.32f) * bell * rimDamp;
                    litCol = mix3(litCol, hiCol, rimCatch);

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

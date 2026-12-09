#pragma once

#include <QImage>
#include <QRectF>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <cstring>

// std140-aligned 224-byte uniform block shared across OpenGL, GLES, Vulkan SPIR-V,
// and the matching software-backend evaluator.
struct alignas(16) CurlUniforms {
    float qt_Matrix[16] = {};     // offset 0,   size 64
    float uBookLeaf[4] = {};      // offset 64,  size 16: (leafX0, leafW, leafH, R)
    float uFold[4] = {};          // offset 80,  size 16: (M.x, M.y, N.x, N.y)
    float uParams[4] = {};        // offset 96,  size 16: (bell, dir, isDark, opacity)
    float uShadowCol[4] = {};     // offset 112, size 16: (shR, shG, shB, passMode)
    float uHiCol[4] = {};         // offset 128, size 16: (hiR, hiG, hiB, blurPx)
    float uLight[4] = {};         // offset 144, size 16: (Lx, Ly, Lz, shadowSoftness)
    float uLightParams[4] = {};   // offset 160, size 16: (directIntensity, ambientFill, paperSheen, 0)
    float uBeam[4] = {};          // offset 176, size 16: (chiaroscuroContrast, beamWidth, beamSoftness, beamOffset)
    float uBeamSh[4] = {};        // offset 192, size 16: (shLoR, shLoG, shLoB, travelX)
    float uBeamSun[4] = {};       // offset 208, size 16: (sunHiR, sunHiG, sunHiB, travelY)
};
static_assert(sizeof(CurlUniforms) == 224, "CurlUniforms must match std140 224-byte layout");

class PageCurlMaterial : public QSGMaterial {
public:
    PageCurlMaterial();

    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode renderMode) const override;
    int compare(const QSGMaterial *other) const override;

    CurlUniforms uniforms;
    QSGTexture *frontTexture = nullptr;
    QSGTexture *backTexture = nullptr;
    QSGTexture *preUploadTexture = nullptr; // Optional next-frame texture committed on idle frames
};

// Pixel-exact software evaluator matching the GPU fragment shader 1-for-1,
// used only when Qt Quick runs on QSGRendererInterface::Software (e.g. headless --screenshot).
void renderPageCurlSoftware(QImage &dst,
                            qreal dpr,
                            const QRectF &bookInnerRect,
                            const CurlUniforms &u,
                            const QImage &frontImg,
                            const QImage &backImg);

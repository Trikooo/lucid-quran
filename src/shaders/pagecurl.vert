#version 450

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in vec2 qt_VertexTexCoord;

layout(location = 0) out vec2 vBookPos;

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

void main() {
    vBookPos = qt_VertexTexCoord;
    gl_Position = ubuf.qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
}

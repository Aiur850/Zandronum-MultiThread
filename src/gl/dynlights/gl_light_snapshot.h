#pragma once
#include "gl/utility/gl_geometric.h"

class ADynamicLight;
// Captured on the render owner. Workers never receive an actor or CVAR.
struct GLLightSnapshot
{
    Plane plane;
    float x, y, z, radius, intensity;
    int red, green, blue, desaturation;
    bool visible, checkside, additive, subtractive;
};
struct GLPreparedLight
{
    bool valid = false, subtractive = false;
    Vector nearPt, up, right;
    float scale = 0, r = 0, g = 0, b = 0;
};
struct GLPreparedWallLight
{
    GLPreparedLight light;
    float uv[8]{};
    bool touches = false;
};
GLLightSnapshot gl_SnapshotLight(Plane plane, ADynamicLight *light, int desaturation, bool checkside, bool forceadditive);
GLPreparedLight gl_PrepareLight(GLLightSnapshot input);
void gl_LightCoordinates(const GLPreparedLight &light, const float *vertices, unsigned count, float *uv);
GLPreparedWallLight gl_PrepareWallLight(GLLightSnapshot input, const float *vertices);
void gl_ApplyPreparedLight(const GLPreparedLight &light);

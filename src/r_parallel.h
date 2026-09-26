#pragma once
struct visplane_s;
bool R_ParallelNormalPlane(visplane_s *plane);
void R_BeginRenderMeasure();
void R_EndRenderMeasure();
void R_RecordRenderSort(unsigned items, bool parallel, unsigned validated);
void R_RecordRasterBatch(bool slope, unsigned pixels, unsigned checked);

// A batch lives entirely inside one wallscan, before its NetUpdate boundary.
class R_ParallelWall
{
    bool active = false;
public:
    R_ParallelWall(int bits, int x1, int x2, const short *top, const short *bottom, bool textureEligible);
    ~R_ParallelWall();
    R_ParallelWall(const R_ParallelWall &) = delete;
    R_ParallelWall &operator=(const R_ParallelWall &) = delete;
    bool Active() const { return active; }
    unsigned Column();
    void FourColumns();
    void Finish();
};

void R_RecordLightBatch(unsigned items, unsigned checked);

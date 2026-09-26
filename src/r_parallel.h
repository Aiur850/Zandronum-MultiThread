#pragma once
struct visplane_s;
bool R_ParallelNormalPlane(visplane_s *plane);
void R_BeginRenderMeasure();
void R_EndRenderMeasure();
void R_RecordRenderSort(unsigned items, bool parallel, unsigned validated);

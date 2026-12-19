#pragma once
#include "globals.h"

class PiecewiseCubic
{
private:
    int SEGMENTS_PER_CURVE = 15;
    int n = 0;
    std::vector<Vector2> points;
    vector<float> pnt;

public:
    PiecewiseCubic(int segments);
    std::vector<Vector2> get_points();
    Vector2 GetPoint(float t);
    void Interpolate(std::vector<Vector2> segmentPoints);
    std::vector<Vector2> GetDrawingPoints();
    vector<Vector2> applyThickness(vector<Vector2>& points, float thickness);
    vector<Vector2> GetDrawingPoints(float thickness);  // array, size
};
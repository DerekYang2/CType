#include "PiecewiseCubic.h"

PiecewiseCubic::PiecewiseCubic(int segments)
{
    SEGMENTS_PER_CURVE = max(1, segments);
    points.clear();
    pnt.clear();
}

std::vector<Vector2> PiecewiseCubic::get_points()
{
    return points;
}

Vector2 PiecewiseCubic::GetPoint(float t)
{
    int n2 = 2 * n;
    int i, ii;
    float p0[2], p1[2], p2[2], p3[2], a0, a1, a2, a3, d1, d2, tt, ttt;
    
    float p[2];
    // handle t out of range
    if (t <= 0.0f)
    {
        return Vector2(pnt[0], pnt[1]);
    }
    if (t >= float(n - 1))
    {
        return Vector2(pnt[n2 - 2], pnt[n2 - 1]);
    }
    // select patch
    i=floor(t);             // start point of patch
    t-=i;                   // parameter <0,1>
    i<<=1; tt=t*t; ttt=tt*t;
    // control points
    ii = i - 2; if (ii < 0) ii = 0; if (ii >= n2) ii = n2 - 2;
    p0[0] = pnt[ii], p0[1] = pnt[ii + 1];
    
    ii = i; if (ii < 0) ii = 0; if (ii >= n2) ii = n2 - 2;
    p1[0] = pnt[ii], p1[1] = pnt[ii + 1];
    
    ii = i + 2; if (ii < 0) ii = 0; if (ii >= n2) ii = n2 - 2;
    p2[0] = pnt[ii], p2[1] = pnt[ii + 1];
    
    ii = i + 4; if (ii < 0) ii = 0; if (ii >= n2) ii = n2 - 2;
    p3[0] = pnt[ii], p3[1] = pnt[ii + 1];
    
    // loop all dimensions
    for (i=0;i<2;i++)
    {
        // compute polynomial coeficients
        d1=0.5f*(p2[i]-p0[i]);
        d2=0.5f*(p3[i]-p1[i]);
        a0=p1[i];
        a1=d1;
        a2=(3.0f*(p2[i]-p1[i]))-(2.0f*d1)-d2;
        a3=d1+d2+(2.0f*(-p2[i]+p1[i]));
        // compute point coordinate
        p[i]=a0+(a1*t)+(a2*tt)+(a3*ttt);
    }
    return Vector2(p[0], p[1]);
}

void PiecewiseCubic::Interpolate(std::vector<Vector2> segmentPoints)
{
    points = segmentPoints;
    n = points.size();
    pnt.clear();
    for (int i = 0; i < n; i++)
    {
        pnt.push_back(points[i].x);
        pnt.push_back(points[i].y);
    }
}

std::vector<Vector2> PiecewiseCubic::GetDrawingPoints()
{
    vector<Vector2> drawingPoints;
    if (n < 2) return drawingPoints;
    const int total_steps = (n - 1) * SEGMENTS_PER_CURVE;
    drawingPoints.reserve(total_steps + 1);
    for (int i = 0; i < total_steps; i++)
    {
        drawingPoints.push_back(GetPoint((float)i / (float)SEGMENTS_PER_CURVE));
    }
    drawingPoints.push_back(GetPoint((float)(n - 1)));
    return drawingPoints;
}

vector<Vector2> PiecewiseCubic::applyThickness(vector<Vector2>& points, float thickness)
{
    const size_t count = points.size();
    if (count < 2)
        return {};

    vector<Vector2> seg_normals(count - 1, { 0.f, -1.f });
    Vector2 last_valid = { 0.f, -1.f };
    for (size_t i = 0; i + 1 < count; i++)
    {
        float dx = points[i + 1].x - points[i].x;
        float dy = points[i + 1].y - points[i].y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 1e-3f)
        {
            last_valid = { dy / len, -dx / len };
        }
        seg_normals[i] = last_valid;
    }

    const float half_w = 0.5f * thickness;
    vector<Vector2> result(2 * count);

    for (size_t i = 0; i < count; i++)
    {
        Vector2 offset;
        if (i == 0)
        {
            offset = { seg_normals[0].x * half_w, seg_normals[0].y * half_w };
        } else if (i == count - 1)
        {
            offset = { seg_normals[count - 2].x * half_w, seg_normals[count - 2].y * half_w };
        } else
        {
            Vector2 n_prev = seg_normals[i - 1];
            Vector2 n_next = seg_normals[i];
            Vector2 miter = { n_prev.x + n_next.x, n_prev.y + n_next.y };
            float miter_len = sqrtf(miter.x * miter.x + miter.y * miter.y);
            if (miter_len > 1e-4f)
            {
                miter.x /= miter_len;
                miter.y /= miter_len;
                float scale = min(2.0f, 2.0f / miter_len);
                offset = { miter.x * half_w * scale, miter.y * half_w * scale };
            } else
            {
                offset = { n_prev.x * half_w, n_prev.y * half_w };
            }
        }

        result[2 * i] = { points[i].x + offset.x, points[i].y + offset.y };
        result[2 * i + 1] = { points[i].x - offset.x, points[i].y - offset.y };
    }

    return result;
}

vector<Vector2> PiecewiseCubic::GetDrawingPoints(float thickness)
{
    auto drawingPoints = GetDrawingPoints();
    return applyThickness(drawingPoints, thickness);
}




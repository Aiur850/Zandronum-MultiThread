// Coordinate-only preparation derived from p_sight.cpp (Raven Software).
// Keep the original serial implementation there as the runtime reference.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <limits>
namespace ActorSight {
struct Input {
    int32_t x1, y1, x2, y2, originX, originY;
    int width, height;
    bool operator==(const Input &b) const {
        return x1==b.x1 && y1==b.y1 && x2==b.x2 && y2==b.y2 &&
            originX==b.originX && originY==b.originY && width==b.width && height==b.height;
    }
    bool Safe() const {
        // Check differences in 64 bits, including the original boundary nudge.
        // Absolute-coordinate limits would unnecessarily reject large Doom maps.
        const int64_t unit=65536, mask=128*unit-1;
        const int64_t ax=int64_t(x1)+(((int64_t(x1)-originX)&mask)==0 ? unit : 0);
        const int64_t ay=int64_t(y1)+(((int64_t(y1)-originY)&mask)==0 ? unit : 0);
        const int64_t bound=std::numeric_limits<int32_t>::max();
        for (int64_t v : {ax,ay,int64_t(x2)-ax,int64_t(y2)-ay,
            ax-originX,ay-originY,int64_t(x2)-originX,int64_t(y2)-originY})
            if (v < -bound || v > bound) return false;
        return width>0 && height>0;
    }
};
struct Cell { int x,y; bool operator==(const Cell &b) const { return x==b.x && y==b.y; } };
struct Path {
    int32_t x=0,y=0,dx=0,dy=0;
    bool valid=false;
    unsigned corners=0,anomalies=0;
    std::vector<Cell> cells;
};
inline int32_t Add(int32_t a,int32_t b) { return int32_t(uint32_t(a)+uint32_t(b)); }
inline int32_t Multiply(int32_t a,int32_t b) { return int32_t((int64_t(a)*b)>>16); }
inline int32_t Divide(int32_t a,int32_t b) {
    if ((uint32_t(std::abs(a))>>15)>=uint32_t(std::abs(b)))
        return (a^b)<0 ? std::numeric_limits<int32_t>::min() : std::numeric_limits<int32_t>::max();
    return int32_t((int64_t(a)*65536)/b);
}
inline Path Prepare(const Input &input) {
    Path result;
    if (!input.Safe()) return result;
    using fixed_t=int32_t;
    constexpr int unit=65536,fracBits=16,blockSize=128*unit,blockShift=23,blockToFrac=7;
    fixed_t x1=input.x1,y1=input.y1,x2=input.x2,y2=input.y2;
    const fixed_t bmaporgx=input.originX,bmaporgy=input.originY;
    const int bmapwidth=input.width,bmapheight=input.height;
    fixed_t xt1,yt1,xt2,yt2;
    long long _x1,_y1,_x2,_y2;
    fixed_t xstep,ystep,partialx,partialy,xintercept,yintercept;
    int mapx,mapy,mapxstep,mapystep,count;
    auto visit=[&](int x,int y) { result.cells.push_back({x,y}); return true; };
	if ( ((x1-bmaporgx)&(blockSize-1)) == 0)
		x1 += unit;							// don't side exactly on a line
	if ( ((y1-bmaporgy)&(blockSize-1)) == 0)
		y1 += unit;							// don't side exactly on a line
	result.x = x1;
	result.y = y1;
	result.dx = x2 - x1;
	result.dy = y2 - y1;

	_x1 = (long long)x1 - bmaporgx;
	_y1 = (long long)y1 - bmaporgy;
	x1 -= bmaporgx;
	y1 -= bmaporgy;
	xt1 = int(_x1 >> blockShift);
	yt1 = int(_y1 >> blockShift);

	_x2 = (long long)x2 - bmaporgx;
	_y2 = (long long)y2 - bmaporgy;
	x2 -= bmaporgx;
	y2 -= bmaporgy;
	xt2 = int(_x2 >> blockShift);
	yt2 = int(_y2 >> blockShift);

// points should never be out of bounds, but check once instead of
// each block
	if (xt1<0 || yt1<0 || xt1>=bmapwidth || yt1>=bmapheight
	||  xt2<0 || yt2<0 || xt2>=bmapwidth || yt2>=bmapheight)
		return result;

	if (xt2 > xt1)
	{
		mapxstep = 1;
		partialx = unit - ((x1>>blockToFrac)&(unit-1));
		ystep = Divide (y2-y1,abs(x2-x1));
	}
	else if (xt2 < xt1)
	{
		mapxstep = -1;
		partialx = (x1>>blockToFrac)&(unit-1);
		ystep = Divide (y2-y1,abs(x2-x1));
	}
	else
	{
		mapxstep = 0;
		partialx = unit;
		ystep = 256*unit;
	}
	yintercept = Add(int(_y1>>blockToFrac), Multiply (partialx, ystep));


	if (yt2 > yt1)
	{
		mapystep = 1;
		partialy = unit - ((y1>>blockToFrac)&(unit-1));
		xstep = Divide (x2-x1,abs(y2-y1));
	}
	else if (yt2 < yt1)
	{
		mapystep = -1;
		partialy = (y1>>blockToFrac)&(unit-1);
		xstep = Divide (x2-x1,abs(y2-y1));
	}
	else
	{
		mapystep = 0;
		partialy = unit;
		xstep = 256*unit;
	}
	xintercept = Add(int(_x1>>blockToFrac), Multiply (partialy, xstep));

	// [RH] Fix for traces that pass only through blockmap corners. In that case,
	// xintercept and yintercept can both be set ahead of mapx and mapy, so the
	// for loop would never advance anywhere.

	if (std::abs(int64_t(xstep)) == unit && std::abs(int64_t(ystep)) == unit)
	{
		if (ystep < 0)
		{
			partialx = unit - partialx;
		}
		if (xstep < 0)
		{
			partialy = unit - partialy;
		}
		if (partialx == partialy)
		{
			xintercept = xt1 << fracBits;
			yintercept = yt1 << fracBits;
		}
	}

//
// step through map blocks
// Count is present to prevent a round off error from skipping the break
	mapx = xt1;
	mapy = yt1;

	for (count = 0 ; count < 100 ; count++)
	{
		if (!visit (mapx, mapy))
		{

			return result;	// early out
		}

		if ((mapxstep | mapystep) == 0)
			break;

		switch ((((yintercept >> fracBits) == mapy) << 1) | ((xintercept >> fracBits) == mapx))
		{
		case 0:		// neither xintercept nor yintercept match!
++result.anomalies;
			// Continuing won't make things any better, so we might as well stop right here
			count = 100;
			break;

		case 1:		// xintercept matches
			xintercept = Add(xintercept, xstep);
			mapy += mapystep;
			if (mapy == yt2)
				mapystep = 0;
			break;

		case 2:		// yintercept matches
			yintercept = Add(yintercept, ystep);
			mapx += mapxstep;
			if (mapx == xt2)
				mapxstep = 0;
			break;

		case 3:		// xintercept and yintercept both match
			++result.corners;
			// The trace is exiting a block through its corner. Not only does the block
			// being entered need to be checked (which will happen when this loop
			// continues), but the other two blocks adjacent to the corner also need to
			// be checked.
			if (!visit (mapx + mapxstep, mapy) ||
				!visit (mapx, mapy + mapystep))
			{

				return result;
			}
			xintercept = Add(xintercept, xstep);
			yintercept = Add(yintercept, ystep);
			mapx += mapxstep;
			mapy += mapystep;
			if (mapx == xt2)
				mapxstep = 0;
			if (mapy == yt2)
				mapystep = 0;
			break;
		}
	}

    result.valid=true;
    return result;
}
}

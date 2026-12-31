// The air step as turbo mode runs it: the same equations as Air::update_air, arranged so that the compiler can
// work on several cells at once. Rows are computed as if nothing special was in them; cells next to something that
// blocks air, fans and cells with wind of more than a cell per frame are then done again by updateCell, the
// ordinary code. Results differ from update_air by rounding only (simbench air measures it).
#include "Air.h"
#include "Simulation.h"
#include "SimulationData.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr float DISTANCE = 0.7f; // as advDistanceMult in update_air
// Air slower or thinner than this is still air. Without it, numbers fade into denormals, which are very slow to
// calculate with, in every place a gust has ever reached.
constexpr float STILL = 1e-15f;

inline float Settle(float v)
{
	return std::abs(v) < STILL ? 0.0f : v;
}

// one row blurred sideways with a, b, a; only [1, n - 1)
inline void BlurRow(const float *__restrict from, float *__restrict to, int n, float a, float b)
{
	for (int x = 1; x < n - 1; x++)
		to[x] = a * (from[x - 1] + from[x + 1]) + b * from[x];
}

// the blurred rows above, at and below put together, plus the share of the air carried here by the wind; returns
// whether any cell has wind of more than a cell per frame
inline bool CarryRow(const float *__restrict xAbove, const float *__restrict xAt, const float *__restrict xBelow,
	const float *__restrict yAbove, const float *__restrict yAt, const float *__restrict yBelow,
	const float *__restrict pAbove, const float *__restrict pAt, const float *__restrict pBelow,
	const float *__restrict u0, const float *__restrict u1, const float *__restrict u2,
	const float *__restrict v0, const float *__restrict v1, const float *__restrict v2,
	float *__restrict outX, float *__restrict outY, float *__restrict outP, unsigned int *__restrict far,
	int x0, int x1, float a, float b)
{
	unsigned int any = 0;
	for (int x = x0; x < x1; x++)
	{
		float dx = a * (xAbove[x] + xBelow[x]) + b * xAt[x];
		float dy = a * (yAbove[x] + yBelow[x]) + b * yAt[x];
		float dp = a * (pAbove[x] + pBelow[x]) + b * pAt[x];
		float sx = dx * DISTANCE, sy = dy * DISTANCE;
		float ax = std::abs(sx), ay = std::abs(sy);
		unsigned int isFar = (ax > 1.0f) | (ay > 1.0f);
		any |= isFar;
		far[x] = isFar;
		// the four cells around (x - sx, y - sy), of the nine here: weights for the column before, at, after
		float wl = std::max(sx, 0.0f), wr = std::max(-sx, 0.0f), wm = 1.0f - ax;
		float wu = std::max(sy, 0.0f), wd = std::max(-sy, 0.0f), wc = 1.0f - ay;
		float cx = wu * (wl * u0[x - 1] + wm * u0[x] + wr * u0[x + 1]) +
			wc * (wl * u1[x - 1] + wm * u1[x] + wr * u1[x + 1]) +
			wd * (wl * u2[x - 1] + wm * u2[x] + wr * u2[x + 1]);
		float cy = wu * (wl * v0[x - 1] + wm * v0[x] + wr * v0[x + 1]) +
			wc * (wl * v1[x - 1] + wm * v1[x] + wr * v1[x + 1]) +
			wd * (wl * v2[x - 1] + wm * v2[x] + wr * v2[x + 1]);
		dx = dx * (1.0f - AIR_VADV) + AIR_VADV * cx;
		dy = dy * (1.0f - AIR_VADV) + AIR_VADV * cy;
		outX[x] = Settle(std::min(std::max(dx, MIN_PRESSURE), MAX_PRESSURE));
		outY[x] = Settle(std::min(std::max(dy, MIN_PRESSURE), MAX_PRESSURE));
		outP[x] = Settle(std::min(std::max(dp, MIN_PRESSURE), MAX_PRESSURE));
	}
	return any;
}

inline void PressureRow(float *__restrict p, const float *__restrict u, const float *__restrict vAbove, const float *__restrict v, int n)
{
	for (int x = 1; x < n; x++)
		p[x] = p[x] * AIR_PLOSS + (u[x - 1] - u[x] + vAbove[x] - v[x]) * AIR_TSTEPP;
}

inline void VelocityRow(const float *__restrict p, const float *__restrict pBelow, float *__restrict u, float *__restrict v, int n)
{
	for (int x = 0; x < n - 1; x++)
	{
		u[x] = u[x] * AIR_VLOSS + (p[x] - p[x + 1]) * AIR_TSTEPV;
		v[x] = v[x] * AIR_VLOSS + (p[x] - pBelow[x]) * AIR_TSTEPV;
	}
}
}

void Air::UpdateFast(const std::function<void(int x, int y)> &updateCell)
{
	const int W = XRES / CELL, H = YRES / CELL;
	// where the 3 x 3 cells around (or the cell itself, for a fan) need the ordinary code
	auto &near = fastNear;
	near.assign(size_t(W) * H, 0);
	std::vector<unsigned char> &rowNear = fastRowNear;
	rowNear.assign(H, 0);
	for (int y = 0; y < H; y++)
	{
		const unsigned char *block = bmap_blockair[y], *wall = bmap[y];
		unsigned char any = 0;
		for (int x = 0; x < W; x++)
			any |= block[x] | wall[x];
		if (!any)
			continue;
		for (int x = 0; x < W; x++)
		{
			if (block[x])
				for (int ny = std::max(0, y - 1); ny <= std::min(H - 1, y + 1); ny++)
				{
					rowNear[ny] = 1;
					for (int nx = std::max(0, x - 1); nx <= std::min(W - 1, x + 1); nx++)
						near[ny * W + nx] = 1;
				}
			if (wall[x] == WL_FAN)
				near[y * W + x] = rowNear[y] = 1;
		}
	}

	for (int y = 1; y < H; y++)
		PressureRow(pv[y], vx[y], vy[y - 1], vy[y], W);
	for (int y = 0; y < H - 1; y++)
	{
		VelocityRow(pv[y], pv[y + 1], vx[y], vy[y], W);
		if (!rowNear[y])
			continue;
		for (int x = 0; x < W - 1; x++)
			if (near[y * W + x])
			{
				if (bmap_blockair[y][x] || bmap_blockair[y][x + 1])
					vx[y][x] = 0;
				if (bmap_blockair[y][x] || bmap_blockair[y + 1][x])
					vy[y][x] = 0;
			}
	}

	const float corner = kernel[0], edge = kernel[1], centre = kernel[4];
	// the kernel is a row times a column: (a, b, a) x (a, b, a)
	const float a = std::sqrt(corner), b = std::sqrt(centre);
	(void)edge;
	fastRows.resize(size_t(W) * 9);
	fastFar.assign(W, 0);
	auto blurred = [&](int field, int y) {
		return &fastRows[(field * 3 + (y + 3) % 3) * W];
	};
	auto blur = [&](int y) {
		BlurRow(vx[y], blurred(0, y), W, a, b);
		BlurRow(vy[y], blurred(1, y), W, a, b);
		BlurRow(pv[y], blurred(2, y), W, a, b);
	};
	const int x0 = 3, x1 = W - 4, y0 = 3, y1 = H - 4; // inside, the source cells of a short step are all valid
	blur(y0 - 1);
	blur(y0);
	for (int y = 0; y < H; y++)
	{
		if (y < y0 || y >= y1)
		{
			for (int x = 0; x < W; x++)
				updateCell(x, y);
			continue;
		}
		for (int x = 0; x < x0; x++)
			updateCell(x, y);
		for (int x = x1; x < W; x++)
			updateCell(x, y);
		blur(y + 1);
		bool far = CarryRow(blurred(0, y - 1), blurred(0, y), blurred(0, y + 1), blurred(1, y - 1), blurred(1, y), blurred(1, y + 1),
			blurred(2, y - 1), blurred(2, y), blurred(2, y + 1), vx[y - 1], vx[y], vx[y + 1], vy[y - 1], vy[y], vy[y + 1],
			ovx[y], ovy[y], opv[y], fastFar.data(), x0, x1, a, b);
		if (far || rowNear[y])
			for (int x = x0; x < x1; x++)
				if (fastFar[x] || near[y * W + x])
					updateCell(x, y);
	}
}

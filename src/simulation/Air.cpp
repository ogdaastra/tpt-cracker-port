#include "Air.h"

#include <cmath>
#include <algorithm>

#include "Simulation.h"
#include "ElementClasses.h"
#include "common/tpt-rand.h"
#include "Misc.h"

/*float kernel[9];

float vx[YRES/CELL][XRES/CELL], ovx[YRES/CELL][XRES/CELL];
float vy[YRES/CELL][XRES/CELL], ovy[YRES/CELL][XRES/CELL];
float pv[YRES/CELL][XRES/CELL], opv[YRES/CELL][XRES/CELL];
unsigned char bmap_blockair[YRES/CELL][XRES/CELL];

float cb_vx[YRES/CELL][XRES/CELL];
float cb_vy[YRES/CELL][XRES/CELL];
float cb_pv[YRES/CELL][XRES/CELL];
float cb_hv[YRES/CELL][XRES/CELL];

float fvx[YRES/CELL][XRES/CELL], fvy[YRES/CELL][XRES/CELL];

float hv[YRES/CELL][XRES/CELL], ohv[YRES/CELL][XRES/CELL]; // For Ambient Heat */

void Air::make_kernel(void) //used for velocity
{
	int i, j;
	float s = 0.0f;
	for (j=-1; j<2; j++)
		for (i=-1; i<2; i++)
		{
			kernel[(i+1)+3*(j+1)] = expf(-2.0f*(i*i+j*j));
			s += kernel[(i+1)+3*(j+1)];
		}
	s = 1.0f / s;
	for (j=-1; j<2; j++)
		for (i=-1; i<2; i++)
			kernel[(i+1)+3*(j+1)] *= s;
}

float Air::vorticity(int y, int x) const
{
	if (x > 1 && x < XRES/CELL-2 && y > 1 && y < YRES/CELL-2)
	{
		auto dvydx = (bmap[y][x] || bmap[y][x+1] || bmap[y][x-1]) ? 0.0f : vy[y][x+1] - vy[y][x-1];
		auto dvxdy = (bmap[y][x] || bmap[y+1][x] || bmap[y-1][x]) ? 0.0f : vx[y+1][x] - vx[y-1][x];
		return (dvydx - dvxdy)*0.5f;
	}
	return 0.0f;
}

void Air::Clear()
{
	std::fill(&pv[0][0], &pv[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&vy[0][0], &vy[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&vx[0][0], &vx[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
}

void Air::ClearAirH()
{
	std::fill(&hv[0][0], &hv[0][0]+((XRES/CELL)*(YRES/CELL)), ambientAirTemp);
}

void Air::update_airh(void)
{
	int x, y, i, j;
	float odh, dh, dx, dy, f, tx, ty;
	for (i=0; i<YRES/CELL; i++) //reduces pressure/velocity on the edges every frame
	{
		hv[i][0] = ambientAirTemp;
		hv[i][1] = ambientAirTemp;
		hv[i][XRES/CELL-3] = ambientAirTemp;
		hv[i][XRES/CELL-2] = ambientAirTemp;
		hv[i][XRES/CELL-1] = ambientAirTemp;
	}
	for (i=0; i<XRES/CELL; i++) //reduces pressure/velocity on the edges every frame
	{
		hv[0][i] = ambientAirTemp;
		hv[1][i] = ambientAirTemp;
		hv[YRES/CELL-3][i] = ambientAirTemp;
		hv[YRES/CELL-2][i] = ambientAirTemp;
		hv[YRES/CELL-1][i] = ambientAirTemp;
	}
	for (y=0; y<YRES/CELL; y++) //update velocity and pressure
	{
		for (x=0; x<XRES/CELL; x++)
		{
			// Apply time dilation: (negative = loop every n frames)
			if (sim.anyTimeDilation && sim.time_dilation[y][x] < 0 && sim.timer % (int)abs(sim.time_dilation[y][x]) != 0)
				continue;
			int count = 0;
			air_cell_update_begin:

			dh = 0.0f;
			dx = 0.0f;
			dy = 0.0f;
			for (j=-1; j<2; j++)
			{
				for (i=-1; i<2; i++)
				{
					if (y+j>0 && y+j<YRES/CELL-2 &&
					        x+i>0 && x+i<XRES/CELL-2 &&
					        !(bmap_blockairh[y+j][x+i]&0x8))
						{
						f = kernel[i+1+(j+1)*3];
						dh += hv[y+j][x+i]*f;
						dx += vx[y+j][x+i]*f;
						dy += vy[y+j][x+i]*f;
					}
					else
					{
						f = kernel[i+1+(j+1)*3];
						dh += hv[y][x]*f;
						dx += vx[y][x]*f;
						dy += vy[y][x]*f;
					}
				}
			}
			tx = x - dx*0.7f;
			ty = y - dy*0.7f;
			i = (int)tx;
			j = (int)ty;
			tx -= i;
			ty -= j;
			if (i>=2 && i<XRES/CELL-3 && j>=2 && j<YRES/CELL-3)
			{
				odh = dh;
				dh *= 1.0f - AIR_VADV;
				dh += AIR_VADV*(1.0f-tx)*(1.0f-ty)*((bmap_blockairh[j][i]&0x8) ? odh : hv[j][i]);
				dh += AIR_VADV*tx*(1.0f-ty)*((bmap_blockairh[j][i+1]&0x8) ? odh : hv[j][i+1]);
				dh += AIR_VADV*(1.0f-tx)*ty*((bmap_blockairh[j+1][i]&0x8) ? odh : hv[j+1][i]);
				dh += AIR_VADV*tx*ty*((bmap_blockairh[j+1][i+1]&0x8) ? odh : hv[j+1][i+1]);
			}
			ohv[y][x] = dh;
			if (x>=2 && x<XRES/CELL-2 && y>=2 && y<YRES/CELL-2)
			{
				float convGravX, convGravY;
				sim.GetGravityField(x*CELL, y*CELL, -1.0f, -1.0f, convGravX, convGravY);
				auto weight = ((hv[y][x] - hv[y][x-1]) * convGravX + (hv[y][x] - hv[y-1][x]) * convGravY) / 5000.0f;
				if (weight > 0 && !(bmap_blockairh[y-1][x]&0x8))
				{
					vx[y][x] += weight * convGravX;
					vy[y][x] += weight * convGravY;
				}
			}
			// keep air temperature within the game's limits (upstream feb3f9de); hot air near the edges grew without bound
			dh = restrict_flt(dh, MIN_TEMP, MAX_TEMP);
			ohv[y][x] = dh;

			// Time dilation, positive = run n more times. Ie 1 = run air sim 2 times
			++count;
			if (sim.anyTimeDilation && sim.time_dilation[y][x] > 0 && count <= sim.time_dilation[y][x])
				goto air_cell_update_begin;
		}
	}
	hv.CopyFrom(ohv);
}

void Air::update_air(void)
{
	int i = 0, j = 0;
	const float advDistanceMult = 0.7f;

	if (airMode != 4) { //airMode 4 is no air/pressure update

		for (i=0; i<YRES/CELL; i++) //reduces pressure/velocity on the edges every frame
		{
			pv[i][0] = pv[i][0]*0.8f;
			pv[i][1] = pv[i][1]*0.8f;
			pv[i][2] = pv[i][2]*0.8f;
			pv[i][XRES/CELL-2] = pv[i][XRES/CELL-2]*0.8f;
			pv[i][XRES/CELL-1] = pv[i][XRES/CELL-1]*0.8f;
			vx[i][0] = vx[i][0]*0.9f;
			vx[i][1] = vx[i][1]*0.9f;
			vx[i][XRES/CELL-2] = vx[i][XRES/CELL-2]*0.9f;
			vx[i][XRES/CELL-1] = vx[i][XRES/CELL-1]*0.9f;
			vy[i][0] = vy[i][0]*0.9f;
			vy[i][1] = vy[i][1]*0.9f;
			vy[i][XRES/CELL-2] = vy[i][XRES/CELL-2]*0.9f;
			vy[i][XRES/CELL-1] = vy[i][XRES/CELL-1]*0.9f;
		}
		for (i=0; i<XRES/CELL; i++) //reduces pressure/velocity on the edges every frame
		{
			pv[0][i] = pv[0][i]*0.8f;
			pv[1][i] = pv[1][i]*0.8f;
			pv[2][i] = pv[2][i]*0.8f;
			pv[YRES/CELL-2][i] = pv[YRES/CELL-2][i]*0.8f;
			pv[YRES/CELL-1][i] = pv[YRES/CELL-1][i]*0.8f;
			vx[0][i] = vx[0][i]*0.9f;
			vx[1][i] = vx[1][i]*0.9f;
			vx[YRES/CELL-2][i] = vx[YRES/CELL-2][i]*0.9f;
			vx[YRES/CELL-1][i] = vx[YRES/CELL-1][i]*0.9f;
			vy[0][i] = vy[0][i]*0.9f;
			vy[1][i] = vy[1][i]*0.9f;
			vy[YRES/CELL-2][i] = vy[YRES/CELL-2][i]*0.9f;
			vy[YRES/CELL-1][i] = vy[YRES/CELL-1][i]*0.9f;
		}

		for (j=1; j<YRES/CELL; j++) //clear some velocities near walls
		{
			for (i=1; i<XRES/CELL; i++)
			{
				if (bmap_blockair[j][i])
				{
					vx[j][i] = 0.0f;
					vx[j][i-1] = 0.0f;
					vy[j][i] = 0.0f;
					vy[j-1][i] = 0.0f;
				}
			}
		}

		// row bands, perhaps on several threads (forRows)
		auto rows = [this](int count, const std::function<void(int, int)> &body) {
			if (forRows)
				forRows(count, body);
			else
				body(0, count);
		};

		// turbo mode's version of the passes below (AirFast.cpp); it does the ordinary cells itself
		const bool runFast = fast && !sim.anyTimeDilation && airMode == 0 && !(vorticityCoeff > 0.0f) && XRES/CELL > 16 && YRES/CELL > 16;

		if (!runFast)
		{
		rows(YRES/CELL, [&](int y0, int y1) {
		for (int y=std::max(y0, 1); y<y1; y++) //pressure adjustments from velocity
			for (int x=1; x<XRES/CELL; x++)
			{
				float dp = 0.0f;
				dp += vx[y][x-1] - vx[y][x];
				dp += vy[y-1][x] - vy[y][x];
				pv[y][x] *= AIR_PLOSS;
				pv[y][x] += dp*AIR_TSTEPP;
			}
		});

		rows(YRES/CELL-1, [&](int y0, int y1) {
		for (int y=y0; y<y1; y++) //velocity adjustments from pressure
			for (int x=0; x<XRES/CELL-1; x++)
			{
				float dx, dy;
				dx = dy = 0.0f;
				dx += pv[y][x] - pv[y][x+1];
				dy += pv[y][x] - pv[y+1][x];
				vx[y][x] *= AIR_VLOSS;
				vy[y][x] *= AIR_VLOSS;
				vx[y][x] += dx*AIR_TSTEPV;
				vy[y][x] += dy*AIR_TSTEPV;
				if (bmap_blockair[y][x] || bmap_blockair[y][x+1])
					vx[y][x] = 0;
				if (bmap_blockair[y][x] || bmap_blockair[y+1][x])
					vy[y][x] = 0;
			}
		});
		}

		// one cell of the main pass (same code as before, moved out of the loop so the common case, no time
		// dilation anywhere, is a plain loop the compiler can optimise; time dilation repeats it as before)
		auto updateCell = [&](int x, int y) {
			int i, j, stepLimit, step;
			float dx, dy, dp, f, tx, ty, stepX, stepY;

			dx = 0.0f;
			dy = 0.0f;
			dp = 0.0f;
			for (j=-1; j<2; j++)
				for (i=-1; i<2; i++)
					if (y+j>0 && y+j<YRES/CELL-1 &&
					        x+i>0 && x+i<XRES/CELL-1 &&
					        !bmap_blockair[y+j][x+i])
					{
						f = kernel[i+1+(j+1)*3];
						dx += vx[y+j][x+i]*f;
						dy += vy[y+j][x+i]*f;
						dp += pv[y+j][x+i]*f;
					}
					else
					{
						f = kernel[i+1+(j+1)*3];
						dx += vx[y][x]*f;
						dy += vy[y][x]*f;
						dp += pv[y][x]*f;
					}

			tx = x - dx*advDistanceMult;
			ty = y - dy*advDistanceMult;
			if ((std::abs(dx*advDistanceMult)>1.0f || std::abs(dy*advDistanceMult)>1.0f) && (tx>=2 && tx<XRES/CELL-2 && ty>=2 && ty<YRES/CELL-2))
			{
				// Trying to take velocity from far away, check whether there is an intervening wall. Step from current position to desired source location, looking for walls, with either the x or y step size being 1 cell
				if (std::abs(dx)>std::abs(dy))
				{
					stepX = (dx<0.0f) ? 1.f : -1.f;
					stepY = -dy/fabsf(dx);
					stepLimit = (int)(fabsf(dx*advDistanceMult));
				}
				else
				{
					stepY = (dy<0.0f) ? 1.f : -1.f;
					stepX = -dx/fabsf(dy);
					stepLimit = (int)(fabsf(dy*advDistanceMult));
				}
				tx = float(x);
				ty = float(y);
				for (step=0; step<stepLimit; ++step)
				{
					tx += stepX;
					ty += stepY;
					if (bmap_blockair[(int)(ty+0.5f)][(int)(tx+0.5f)])
					{
						tx -= stepX;
						ty -= stepY;
						break;
					}
				}
				if (step==stepLimit)
				{
					// No wall found
					tx = x - dx*advDistanceMult;
					ty = y - dy*advDistanceMult;
				}
			}
			i = (int)tx;
			j = (int)ty;
			tx -= i;
			ty -= j;
			// upstream 3b19f846: <= read one cell too far and made air appear in the lower right corner
			if (!bmap_blockair[y][x] && i>=2 && i<XRES/CELL-3 &&
			        j>=2 && j<YRES/CELL-3)
			{
				dx *= 1.0f - AIR_VADV;
				dy *= 1.0f - AIR_VADV;

				dx += AIR_VADV*(1.0f-tx)*(1.0f-ty)*vx[j][i];
				dy += AIR_VADV*(1.0f-tx)*(1.0f-ty)*vy[j][i];

				dx += AIR_VADV*tx*(1.0f-ty)*vx[j][i+1];
				dy += AIR_VADV*tx*(1.0f-ty)*vy[j][i+1];

				dx += AIR_VADV*(1.0f-tx)*ty*vx[j+1][i];
				dy += AIR_VADV*(1.0f-tx)*ty*vy[j+1][i];

				dx += AIR_VADV*tx*ty*vx[j+1][i+1];
				dy += AIR_VADV*tx*ty*vy[j+1][i+1];
			}

			// vorticity confinement (upstream b77a1cba, 4d1364b8)
			if (vorticityCoeff > 0.0f && x > 1 && x < XRES/CELL-2 && y > 1 && y < YRES/CELL-2)
			{
				auto dwx = (std::abs(vorticity(y, x+1)) - std::abs(vorticity(y, x-1)))*0.5f;
				auto dwy = (std::abs(vorticity(y+1, x)) - std::abs(vorticity(y-1, x)))*0.5f;
				auto norm = std::hypot(dwx, dwy);
				auto w = vorticity(y, x);
				dx += vorticityCoeff/5.0f * dwy / (norm + 0.001f) * w;
				dy += vorticityCoeff/5.0f * (-dwx) / (norm + 0.001f) * w;
			}

			if (bmap[y][x] == WL_FAN)
			{
				dx += fvx[y][x];
				dy += fvy[y][x];
			}
			// pressure/velocity caps
			if (dp > MAX_PRESSURE) dp = MAX_PRESSURE;
			if (dp < MIN_PRESSURE) dp = MIN_PRESSURE;
			if (dx > MAX_PRESSURE) dx = MAX_PRESSURE;
			if (dx < MIN_PRESSURE) dx = MIN_PRESSURE;
			if (dy > MAX_PRESSURE) dy = MAX_PRESSURE;
			if (dy < MIN_PRESSURE) dy = MIN_PRESSURE;


			switch (airMode)
			{
			default:
			case 0:  //Default
				break;
			case 1:  //0 Pressure
				dp = 0.0f;
				break;
			case 2:  //0 Velocity
				dx = 0.0f;
				dy = 0.0f;
				break;
			case 3: //0 Air
				dx = 0.0f;
				dy = 0.0f;
				dp = 0.0f;
				break;
			case 4: //No Update
				break;
			}

			ovx[y][x] = dx;
			ovy[y][x] = dy;
			opv[y][x] = dp;
		};
		// (each cell reads the old grids and writes only its own place in the new ones)
		if (runFast)
			UpdateFast(updateCell);
		else
		rows(YRES/CELL, [&](int y0, int y1) {
		if (!sim.anyTimeDilation)
		{
			for (int y=y0; y<y1; y++) //update velocity and pressure
				for (int x=0; x<XRES/CELL; x++)
					updateCell(x, y);
		}
		else
		for (int y=y0; y<y1; y++) //update velocity and pressure
			for (int x=0; x<XRES/CELL; x++)
			{
				// Apply time dilation: (negative = loop every n frames)
				if (sim.time_dilation[y][x] < 0 && sim.timer % (int)abs(sim.time_dilation[y][x]) != 0)
					continue;
				// positive = run n more times. Ie 1 = run air sim 2 times
				int count = 0;
				do
				{
					updateCell(x, y);
					++count;
				}
				while (sim.time_dilation[y][x] > 0 && count <= sim.time_dilation[y][x]);
			}
		});
		vx.CopyFrom(ovx);
		vy.CopyFrom(ovy);
		pv.CopyFrom(opv);
	}
}

void Air::Invert()
{
	int nx, ny;
	for (nx = 0; nx<XRES/CELL; nx++)
		for (ny = 0; ny<YRES/CELL; ny++)
		{
			pv[ny][nx] = -pv[ny][nx];
			vx[ny][nx] = -vx[ny][nx];
			vy[ny][nx] = -vy[ny][nx];
		}
}

// called when loading saves / stamps to ensure nothing "leaks" the first frame
void Air::RecalculateBlockAirMaps()
{
	for (int i = 0; i <= sim.parts_lastActiveIndex; i++)
	{
		int type = sim.parts[i].type;
		if (!type)
			continue;
		// Real TTAN would only block if there was enough TTAN
		// but it would be more expensive and complicated to actually check that
		// so just block for a frame, if it wasn't supposed to block it will continue allowing air next frame
		if (type == PT_TTAN)
		{
			int x = ((int)(sim.parts[i].x+0.5f))/CELL, y = ((int)(sim.parts[i].y+0.5f))/CELL;
			if (sim.InBounds(x, y))
			{
				bmap_blockair[y][x] = 1;
				bmap_blockairh[y][x] = 0x8;
			}
		}
		// mostly accurate insulator blocking, besides checking GEL
		else if (sim.IsHeatInsulator(sim.parts[i]) || sim.elements[type].HeatConduct <= (random_gen()%250))
		{
			int x = ((int)(sim.parts[i].x+0.5f))/CELL, y = ((int)(sim.parts[i].y+0.5f))/CELL;
			if (sim.InBounds(x, y) && !(bmap_blockairh[y][x]&0x8))
				bmap_blockairh[y][x]++;
		}
	}
}

Air::Air(Simulation & simulation):
	sim(simulation),
	airMode(0),
	ambientAirTemp(R_TEMP + 273.15f),
	vorticityCoeff(0.0f)
{
	//Simulation should do this.
	make_kernel();
	for (auto *grid : { &vx, &ovx, &vy, &ovy, &pv, &opv, &hv, &ohv })
	{
		grid->Resize(XRES/CELL, YRES/CELL);
	}
	bmap_blockair.Resize(XRES/CELL, YRES/CELL);
	bmap_blockairh.Resize(XRES/CELL, YRES/CELL);
	std::fill(&bmap_blockair[0][0], &bmap_blockair[0][0]+((XRES/CELL)*(YRES/CELL)), 0);
	std::fill(&bmap_blockairh[0][0], &bmap_blockairh[0][0]+((XRES/CELL)*(YRES/CELL)), 0);
	std::fill(&vx[0][0], &vx[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&ovx[0][0], &ovx[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&vy[0][0], &vy[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&ovy[0][0], &ovy[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&hv[0][0], &hv[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&ohv[0][0], &ohv[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&pv[0][0], &pv[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
	std::fill(&opv[0][0], &opv[0][0]+((XRES/CELL)*(YRES/CELL)), 0.0f);
}

#include "Renderer.h"

#include <algorithm>
#include <atomic>
#include <climits>
#ifdef __wasm_simd128__
# include <wasm_simd128.h>
#endif

#include <cmath>
#include <iostream>
#include <iomanip>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Config.h"
#include "Misc.h"

#include "common/tpt-rand.h"
#include "common/tpt-compat.h"

#include "gui/game/RenderPreset.h"

#include "simulation/Simulation.h"
#include "simulation/ElementGraphics.h"
#include "simulation/Air.h"
#include "simulation/Gravity.h"
#include "simulation/magnetics/magnetics.h"
#include "simulation/stress/stress.h"
#include "simulation/ElementClasses.h"
#include "simulation/Sleep.h"

#ifdef LUACONSOLE
#include "lua/LuaScriptInterface.h"
#include "lua/LuaScriptHelper.h"
#include "lua/LuaSmartRef.h"
#endif

#define VIDXRES WINDOWW
#define VIDYRES WINDOWH


void Renderer::RenderBegin()
{
	if(display_mode & DISPLAY_PERS)
	{
		std::copy(persistentVid, persistentVid+(VIDXRES*YRES), vid);
	}
	pixel * oldVid = NULL;
	if(display_mode & DISPLAY_WARP)
	{
		oldVid = vid;
		vid = warpVid;
		std::fill(warpVid, warpVid+(VIDXRES*VIDYRES), 0);
	}

#ifndef FONTEDITOR
	draw_air();
	draw_grav();
	draw_time_dilation();
	draw_magnetic_field();
	draw_electric_field();
	DrawWalls();
	render_parts();
	draw_stress_field();
	
	if(display_mode & DISPLAY_PERS)
	{
		int i,r,g,b;
		for (i = 0; i < VIDXRES*YRES; i++)
		{
			r = PIXR(vid[i]);
			g = PIXG(vid[i]);
			b = PIXB(vid[i]);
			if (r>0)
				r--;
			if (g>0)
				g--;
			if (b>0)
				b--;
			persistentVid[i] = PIXRGB(r,g,b);
		}
	}

	render_fire();
	draw_other();
	draw_grav_zones();
	DrawSigns();
#endif

	if(display_mode & DISPLAY_WARP)
	{
		vid = oldVid;
	}

	FinaliseParts();
}

void Renderer::RenderEnd()
{
	RenderZoom();
}

void Renderer::SetSample(int x, int y)
{
	sampleColor = GetPixel(x, y);
}

void Renderer::clearScreen(float alpha)
{
	g->Clear();
}

void Renderer::FinaliseParts()
{
	if(display_mode & DISPLAY_WARP)
	{
		render_gravlensing(warpVid);
	}
}

void Renderer::RenderZoom()
{
	if(!zoomEnabled)
		return;
	{
		int x, y, i, j;
		pixel pix;
		pixel * img = vid;
		clearrect(zoomWindowPosition.X-1, zoomWindowPosition.Y-1, zoomScopeSize*ZFACTOR+1, zoomScopeSize*ZFACTOR+1);
		drawrect(zoomWindowPosition.X-2, zoomWindowPosition.Y-2, zoomScopeSize*ZFACTOR+3, zoomScopeSize*ZFACTOR+3, 192, 192, 192, 255);
		drawrect(zoomWindowPosition.X-1, zoomWindowPosition.Y-1, zoomScopeSize*ZFACTOR+1, zoomScopeSize*ZFACTOR+1, 0, 0, 0, 255);
		for (j=0; j<zoomScopeSize; j++)
			for (i=0; i<zoomScopeSize; i++)
			{
				pix = img[(j+zoomScopePosition.Y)*(VIDXRES)+(i+zoomScopePosition.X)];
				for (y=0; y<ZFACTOR-1; y++)
					for (x=0; x<ZFACTOR-1; x++)
						img[(j*ZFACTOR+y+zoomWindowPosition.Y)*(VIDXRES)+(i*ZFACTOR+x+zoomWindowPosition.X)] = pix;
			}
		if (zoomEnabled)
		{
			for (j=-1; j<=zoomScopeSize; j++)
			{
				xor_pixel(zoomScopePosition.X+j, zoomScopePosition.Y-1);
				xor_pixel(zoomScopePosition.X+j, zoomScopePosition.Y+zoomScopeSize);
			}
			for (j=0; j<zoomScopeSize; j++)
			{
				xor_pixel(zoomScopePosition.X-1, zoomScopePosition.Y+j);
				xor_pixel(zoomScopePosition.X+zoomScopeSize, zoomScopePosition.Y+j);
			}
		}
	}
}

#ifndef FONTEDITOR
VideoBuffer * Renderer::WallIcon(int wallID, int width, int height)
{
	static std::vector<wall_type> Renderer_wtypes = LoadWalls();
	int i, j;
	int wt = wallID;
	if (wt<0 || wt>=(int)Renderer_wtypes.size())
		return 0;
	wall_type *wtypes = Renderer_wtypes.data();
	pixel pc = wtypes[wt].colour;
	pixel gc = wtypes[wt].eglow;
	VideoBuffer * newTexture = new VideoBuffer(width, height);
	if (wtypes[wt].drawstyle==1)
	{
		for (j=0; j<height; j+=2)
			for (i=(j>>1)&1; i<width; i+=2)
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
	}
	else if (wtypes[wt].drawstyle==2)
	{
		for (j=0; j<height; j+=2)
			for (i=0; i<width; i+=2)
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
	}
	else if (wtypes[wt].drawstyle==3)
	{
		for (j=0; j<height; j++)
			for (i=0; i<width; i++)
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
	}
	else if (wtypes[wt].drawstyle==4)
	{
		for (j=0; j<height; j++)
			for (i=0; i<width; i++)
				if(i%CELL == j%CELL)
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
				else if  (i%CELL == (j%CELL)+1 || (i%CELL == 0 && j%CELL == CELL-1))
					newTexture->SetPixel(i, j, PIXR(gc), PIXG(gc), PIXB(gc), 255);
				else
					newTexture->SetPixel(i, j, 0x20, 0x20, 0x20, 255);
	}

	// special rendering for some walls
	if (wt==WL_EWALL)
	{
		for (j=0; j<height; j++)
		{
			for (i=0; i<(width/4)+j; i++)
			{
				if (!(i&j&1))
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
			for (; i<width; i++)
			{
				if (i&j&1)
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
		}
	}
	else if (wt==WL_WALLELEC)
	{
		for (j=0; j<height; j++)
			for (i=0; i<width; i++)
			{
				if (!(j%2) && !(i%2))
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
				else
					newTexture->SetPixel(i, j, 0x80, 0x80, 0x80, 255);
			}
	}
	else if (wt==WL_EHOLE || wt==WL_STASIS || wt == WL_ZHOLE)
	{
		for (j=0; j<height; j++)
		{
			for (i=0; i<(width/4)+j; i++)
			{
				if (i&j&1)
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
			for (; i<width; i++)
			{
				if (!(i&j&1))
					newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
		}
	}
	else if (wt == WL_ERASE)
	{
		for (j=0; j<height; j+=2)
		{
			for (i=1+(1&(j>>1)); i<width/2; i+=2)
			{
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
		}
		for (j=0; j<height; j++)
		{
			for (i=width/2; i<width; i++)
			{
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
		}
		for (j=3; j<(width-4)/2; j++)
		{
			newTexture->SetPixel(j+6, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(j+7, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+19, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+20, j, 0xFF, 0, 0, 255);
		}
	}
	else if (wt == WL_ERASEALL)
	{
		for (int j = 0; j < height; j++)
		{
			int r = 100, g = 150, b = 50;
			int rd = 1, gd = -1, bd = -1;
			for (int i = 0; i < width; i++)
			{
				r += 15*rd;
				g += 15*gd;
				b += 15*bd;
				if (r > 200) rd = -1;
				if (g > 200) gd = -1;
				if (b > 200) bd = -1;
				if (r < 15) rd = 1;
				if (g < 15) gd = 1;
				if (b < 15) bd = 1;
				int rc = std::min(150, std::max(0, r));
				int gc = std::min(200, std::max(0, g));
				int bc = std::min(200, std::max(0, b));
				newTexture->SetPixel(i, j, rc, gc, bc, 255);
			}
		}
		for (int j = 3; j < (width-4)/2; j++)
		{
			newTexture->SetPixel(j+0, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(j+1, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+13, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+14, j, 0xFF, 0, 0, 255);

			newTexture->SetPixel(j+11, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(j+12, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+24, j, 0xFF, 0, 0, 255);
			newTexture->SetPixel(-j+25, j, 0xFF, 0, 0, 255);
		}
	}
	else if(wt == WL_STREAM)
	{
		for (j=0; j<height; j++)
		{
			for (i=0; i<width; i++)
			{
				pc =  i==0||i==width-1||j==0||j==height-1 ? PIXPACK(0xA0A0A0) : PIXPACK(0x000000);
				newTexture->SetPixel(i, j, PIXR(pc), PIXG(pc), PIXB(pc), 255);
			}
		}
		newTexture->AddCharacter(4, 2, 0xE00D, 255, 255, 255, 255);
		for (i=width/3; i<width; i++)
		{
			newTexture->SetPixel(i, 7+(int)(3.9f*cos(i*0.3f)), 255, 255, 255, 255);
		}
	}
	return newTexture;
}
#endif

void Renderer::DrawBlob(int x, int y, unsigned char cr, unsigned char cg, unsigned char cb)
{
	blendpixel(x+1, y, cr, cg, cb, 112);
	blendpixel(x-1, y, cr, cg, cb, 112);
	blendpixel(x, y+1, cr, cg, cb, 112);
	blendpixel(x, y-1, cr, cg, cb, 112);

	blendpixel(x+1, y-1, cr, cg, cb, 64);
	blendpixel(x-1, y-1, cr, cg, cb, 64);
	blendpixel(x+1, y+1, cr, cg, cb, 64);
	blendpixel(x-1, y+1, cr, cg, cb, 64);
}

void Renderer::DrawWalls()
{
	for (int y = 0; y < YRES/CELL; y++)
		for (int x =0; x < XRES/CELL; x++)
			if (sim->bmap[y][x])
			{
				unsigned char wt = sim->bmap[y][x];
				if (wt >= UI_WALLCOUNT)
					continue;
				unsigned char powered = sim->emap[y][x];
				pixel pc = PIXPACK(sim->wtypes[wt].colour);
				pixel gc = PIXPACK(sim->wtypes[wt].eglow);

				if (findingElement)
				{
					pc = PIXRGB(PIXR(pc)/10,PIXG(pc)/10,PIXB(pc)/10);
					gc = PIXRGB(PIXR(gc)/10,PIXG(gc)/10,PIXB(gc)/10);
				}

				switch (sim->wtypes[wt].drawstyle)
				{
				case 0:
					if (wt == WL_EWALL || wt == WL_STASIS || wt == WL_ZHOLE)
					{
						bool reverse = wt == WL_STASIS;
						if ((powered > 0) ^ reverse)
						{
							for (int j = 0; j < CELL; j++)
								for (int i =0; i < CELL; i++)
									if (i&j&1)
										vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
						}
						else
						{
							for (int j = 0; j < CELL; j++)
								for (int i = 0; i < CELL; i++)
									if (!(i&j&1))
										vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
						}
					}
					else if (wt == WL_WALLELEC)
					{
						for (int j = 0; j < CELL; j++)
							for (int i = 0; i < CELL; i++)
							{
								if (!((y*CELL+j)%2) && !((x*CELL+i)%2))
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
								else
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x808080);
							}
					}
					else if (wt == WL_EHOLE)
					{
						if (powered)
						{
							for (int j = 0; j < CELL; j++)
								for (int i = 0; i < CELL; i++)
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x242424);
							for (int j = 0; j < CELL; j += 2)
								for (int i = 0; i < CELL; i += 2)
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x000000);
						}
						else
						{
							for (int j = 0; j < CELL; j += 2)
								for (int i =0; i < CELL; i += 2)
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x242424);
						}
					}
					else if (wt == WL_STREAM)
					{
						float xf = x*CELL + CELL*0.5f;
						float yf = y*CELL + CELL*0.5f;
						int oldX = (int)(xf+0.5f), oldY = (int)(yf+0.5f);
						int newX, newY;
						float xVel = sim->vx[y][x]*0.125f, yVel = sim->vy[y][x]*0.125f;
						// there is no velocity here, draw a streamline and continue
						if (!xVel && !yVel)
						{
							drawtext(x*CELL, y*CELL-2, 0xE00D, 255, 255, 255, 128);
							addpixel(oldX, oldY, 255, 255, 255, 255);
							continue;
						}
						bool changed = false;
						for (int t = 0; t < 1024; t++)
						{
							newX = (int)(xf+0.5f);
							newY = (int)(yf+0.5f);
							if (newX != oldX || newY != oldY)
							{
								changed = true;
								oldX = newX;
								oldY = newY;
							}
							if (changed && (newX<0 || newX>=XRES || newY<0 || newY>=YRES))
								break;
							addpixel(newX, newY, 255, 255, 255, 64);
							// cache velocity and other checks so we aren't running them constantly
							if (changed)
							{
								int wallX = newX/CELL;
								int wallY = newY/CELL;
								xVel = sim->vx[wallY][wallX]*0.125f;
								yVel = sim->vy[wallY][wallX]*0.125f;
								if (wallX != x && wallY != y && sim->bmap[wallY][wallX] == WL_STREAM)
									break;
							}
							xf += xVel;
							yf += yVel;
						}
						drawtext(x*CELL, y*CELL-2, 0xE00D, 255, 255, 255, 128);
					}
					break;
				case 1:
					for (int j = 0; j < CELL; j += 2)
						for (int i = (j>>1)&1; i < CELL; i += 2)
							vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
					break;
				case 2:
					for (int j = 0; j < CELL; j += 2)
						for (int i = 0; i < CELL; i += 2)
							vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
					break;
				case 3:
					for (int j = 0; j < CELL; j++)
						for (int i = 0; i < CELL; i++)
							vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
					break;
				case 4:
					for (int j = 0; j < CELL; j++)
						for (int i = 0; i < CELL; i++)
							if (i == j)
								vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = pc;
							else if (i == j+1 || (i == 0 && j == CELL-1))
								vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = gc;
							else
								vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x202020);
					break;
				}

				// when in blob view, draw some blobs...
				if (render_mode & PMODE_BLOB)
				{
					switch (sim->wtypes[wt].drawstyle)
					{
					case 0:
						if (wt == WL_EWALL || wt == WL_STASIS || wt == WL_ZHOLE)
						{
							bool reverse = wt == WL_STASIS;
							if ((powered>0) ^ reverse)
							{
								for (int j = 0; j < CELL; j++)
									for (int i =0; i < CELL; i++)
										if (i&j&1)
											drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
							}
							else
							{
								for (int j = 0; j < CELL; j++)
									for (int i = 0; i < CELL; i++)
										if (!(i&j&1))
											drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
							}
						}
						else if (wt == WL_WALLELEC)
						{
							for (int j = 0; j < CELL; j++)
								for (int i =0; i < CELL; i++)
								{
									if (!((y*CELL+j)%2) && !((x*CELL+i)%2))
										drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
									else
										drawblob((x*CELL+i), (y*CELL+j), 0x80, 0x80, 0x80);
								}
						}
						else if (wt == WL_EHOLE)
						{
							if (powered)
							{
								for (int j = 0; j < CELL; j++)
									for (int i = 0; i < CELL; i++)
										drawblob((x*CELL+i), (y*CELL+j), 0x24, 0x24, 0x24);
								for (int j = 0; j < CELL; j += 2)
									for (int i = 0; i < CELL; i += 2)
										// looks bad if drawing black blobs
										vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x000000);
							}
							else
							{
								for (int j = 0; j < CELL; j += 2)
									for (int i = 0; i < CELL; i += 2)
										drawblob((x*CELL+i), (y*CELL+j), 0x24, 0x24, 0x24);
							}
						}
						break;
					case 1:
						for (int j = 0; j < CELL; j += 2)
							for (int i = (j>>1)&1; i < CELL; i += 2)
								drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
						break;
					case 2:
						for (int j = 0; j < CELL; j += 2)
							for (int i = 0; i < CELL; i+=2)
								drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
						break;
					case 3:
						for (int j = 0; j < CELL; j++)
							for (int i = 0; i < CELL; i++)
								drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
						break;
					case 4:
						for (int j = 0; j < CELL; j++)
							for (int i = 0; i < CELL; i++)
								if (i == j)
									drawblob((x*CELL+i), (y*CELL+j), PIXR(pc), PIXG(pc), PIXB(pc));
								else if (i == j+1 || (i == 0 && j == CELL-1))
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = gc;
								else
									// looks bad if drawing black blobs
									vid[(y*CELL+j)*(VIDXRES)+(x*CELL+i)] = PIXPACK(0x202020);
						break;
					}
				}

				if (sim->wtypes[wt].eglow && powered)
				{
					// glow if electrified
					pixel glow = sim->wtypes[wt].eglow;
					int alpha = 255;
					int cr = (alpha*PIXR(glow) + (255-alpha)*fire_r[y/CELL][x/CELL]) >> 8;
					int cg = (alpha*PIXG(glow) + (255-alpha)*fire_g[y/CELL][x/CELL]) >> 8;
					int cb = (alpha*PIXB(glow) + (255-alpha)*fire_b[y/CELL][x/CELL]) >> 8;

					if (cr > 255)
						cr = 255;
					if (cg > 255)
						cg = 255;
					if (cb > 255)
						cb = 255;
					fire_r[y][x] = cr;
					fire_g[y][x] = cg;
					fire_b[y][x] = cb;
				}
			}
}

#ifndef FONTEDITOR
void Renderer::DrawSigns()
{
	int x, y, w, h;
	std::vector<sign> signs = sim->signs;
	for (auto &currentSign : signs)
	{
		if (currentSign.text.length())
		{
			String text = currentSign.getDisplayText(sim, x, y, w, h);
			clearrect(x, y, w+1, h);
			drawrect(x, y, w+1, h, 192, 192, 192, 255);
			drawtext(x+3, y+4, text, 255, 255, 255, 255);

			if (currentSign.ju != sign::None)
			{
				int x = currentSign.x;
				int y = currentSign.y;
				int dx = 1 - currentSign.ju;
				int dy = (currentSign.y > 18) ? -1 : 1;
				for (int j = 0; j < 4; j++)
				{
					blendpixel(x, y, 192, 192, 192, 255);
					x += dx;
					y += dy;
				}
			}
		}
	}
}
#endif

void Renderer::render_gravlensing(pixel * source)
{
	int nx, ny, rx, ry, gx, gy, bx, by, co;
	int r, g, b;
	pixel t;
	pixel *src = source;
	pixel *dst = vid;
	if (!dst)
		return;
	// row by row (the buffers are stored that way; column by column missed the cache on every pixel)
	for(ny = 0; ny < YRES; ny++)
	{
		pixel *drow = dst + ny*(VIDXRES);
		for(nx = 0; nx < XRES; nx++)
		{
			co = (ny/CELL)*(XRES/CELL)+(nx/CELL);
			if (sim->gravx[co] == 0.0f && sim->gravy[co] == 0.0f)
			{
				// no field here: every channel samples the same pixel (what the general case computes)
				pixel s = src[ny*(VIDXRES)+nx];
				t = drow[nx];
				r = PIXR(s) + PIXR(t);
				g = PIXG(s) + PIXG(t);
				b = PIXB(s) + PIXB(t);
				drow[nx] = PIXRGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
				continue;
			}
			rx = (int)(nx-sim->gravx[co]*0.75f+0.5f);
			ry = (int)(ny-sim->gravy[co]*0.75f+0.5f);
			gx = (int)(nx-sim->gravx[co]*0.875f+0.5f);
			gy = (int)(ny-sim->gravy[co]*0.875f+0.5f);
			bx = (int)(nx-sim->gravx[co]+0.5f);
			by = (int)(ny-sim->gravy[co]+0.5f);
			if(rx >= 0 && rx < XRES && ry >= 0 && ry < YRES && gx >= 0 && gx < XRES && gy >= 0 && gy < YRES && bx >= 0 && bx < XRES && by >= 0 && by < YRES)
			{
				t = drow[nx];
				r = PIXR(src[ry*(VIDXRES)+rx]) + PIXR(t);
				g = PIXG(src[gy*(VIDXRES)+gx]) + PIXG(t);
				b = PIXB(src[by*(VIDXRES)+bx]) + PIXB(t);
				if (r>255)
					r = 255;
				if (g>255)
					g = 255;
				if (b>255)
					b = 255;
				drow[nx] = PIXRGB(r,g,b);
			}
		}
	}
}

void Renderer::render_fire()
{
	if(!(render_mode & FIREMODE))
		return;
	int i,j,x,y,r,g,b;
	// the glow of each fire cell is a 3x3-cell patch, clipped once per cell and blended straight into vid
	// (the same arithmetic as addpixel)
	int alpha[CELL*3][CELL*3];
	for (y=0; y<CELL*3; y++)
		for (x=0; x<CELL*3; x++)
			alpha[y][x] = findingElement ? int(fire_alpha[y][x]) / 2 : int(fire_alpha[y][x]);
	// Rows with no fire in them or next to them stay empty (nothing to draw, nothing spreads in): skip them.
	// The blur below works in place, so the row above is checked after its update, as the loop sees it.
	bool rowFire[YRES_MAX/CELL];
	for (j=0; j<YRES/CELL; j++)
	{
		rowFire[j] = false;
		for (i=0; i<XRES/CELL && !rowFire[j]; i++)
			rowFire[j] = fire_r[j][i] || fire_g[j][i] || fire_b[j][i];
	}
	// The glow is drawn first, each band of rows of pixels on its own (and at the same time in turbo mode), cells in
	// the same order for every pixel; then it spreads
	auto drawRows = [&](int from, int to) {
		for (int j = std::max(0, from/CELL - 1); j < YRES/CELL && j*CELL - CELL < to; j++)
		{
			if (!rowFire[j])
				continue;
			int y0 = std::max({ -CELL, -j*CELL, from - j*CELL }), y1 = std::min({ 2*CELL, VIDYRES - j*CELL, to - j*CELL });
			for (int i = 0; i < XRES/CELL; i++)
			{
				const int r = fire_r[j][i], g = fire_g[j][i], b = fire_b[j][i];
				if (!(r || g || b))
					continue;
				const int x0 = std::max(-CELL, -i*CELL), n = std::min(2*CELL, VIDXRES - i*CELL) - x0;
				for (int y = y0; y < y1; y++)
				{
					pixel *__restrict row = vid + (j*CELL+y)*VIDXRES + i*CELL + x0;
					const int *__restrict arow = alpha[y+CELL] + CELL + x0;
					for (int x = 0; x < n; x++)
					{
						int a = arow[x];
						pixel t = row[x];
						int nr = (a*r + 255*PIXR(t)) >> 8;
						int ng = (a*g + 255*PIXG(t)) >> 8;
						int nb = (a*b + 255*PIXB(t)) >> 8;
						row[x] = PIXRGB(nr > 255 ? 255 : nr, ng > 255 ? 255 : ng, nb > 255 ? 255 : nb);
					}
				}
			}
		}
	};
	const int glowRows = std::min(VIDYRES, YRES + CELL);
	if (sim && sim->turboThreads > 1)
		sim->TurboRows(glowRows, drawRows);
	else
		drawRows(0, glowRows);
	for (j=0; j<YRES/CELL; j++)
	{
		if (!rowFire[j] && (j == 0 || !rowFire[j-1]) && (j+1 >= YRES/CELL || !rowFire[j+1]))
			continue;
		bool anyFire = false;
		for (i=0; i<XRES/CELL; i++)
		{
			r = fire_r[j][i];
			g = fire_g[j][i];
			b = fire_b[j][i];
			r *= 8;
			g *= 8;
			b *= 8;
			for (y=-1; y<2; y++)
				for (x=-1; x<2; x++)
					if ((x || y) && i+x>=0 && j+y>=0 && i+x<XRES/CELL && j+y<YRES/CELL)
					{
						r += fire_r[j+y][i+x];
						g += fire_g[j+y][i+x];
						b += fire_b[j+y][i+x];
					}
			r /= 16;
			g /= 16;
			b /= 16;
			fire_r[j][i] = r>4 ? r-4 : 0;
			fire_g[j][i] = g>4 ? g-4 : 0;
			fire_b[j][i] = b>4 ? b-4 : 0;
			anyFire = anyFire || fire_r[j][i] || fire_g[j][i] || fire_b[j][i];
		}
		rowFire[j] = anyFire;
	}
}

float temp[CELL*3][CELL*3];
float fire_alphaf[CELL*3][CELL*3];
float glow_alphaf[11][11];
float blur_alphaf[7][7];
void Renderer::prepare_alpha(int size, float intensity)
{
	//TODO: implement size
	int x,y,i,j;
	float multiplier = 255.0f*intensity;

	memset(temp, 0, sizeof(temp));
	for (x=0; x<CELL; x++)
		for (y=0; y<CELL; y++)
			for (i=-CELL; i<CELL; i++)
				for (j=-CELL; j<CELL; j++)
					temp[y+CELL+j][x+CELL+i] += expf(-0.1f*(i*i+j*j));
	for (x=0; x<CELL*3; x++)
		for (y=0; y<CELL*3; y++)
			fire_alpha[y][x] = (int)(multiplier*temp[y][x]/(CELL*CELL));

}

#ifndef FONTEDITOR
namespace
{
	// The pixels PMODE_GLOW and PMODE_BLUR draw around a particle, in the order the original nested loops
	// drew them (the blends do not commute), so render_parts can walk a list instead of testing the shape
	// and the screen bounds for every pixel.
	struct PatternOp
	{
		int dx, dy, offset, a; // a: index into the pattern's alphas
	};

	const int BlurAlpha[3] = { 30, 20, 10 };

	const std::vector<PatternOp> &BlurOps()
	{
		static const std::vector<PatternOp> ops = [] {
			std::vector<PatternOp> v;
			for (int x = -3; x < 4; x++)
				for (int y = -3; y < 4; y++)
				{
					if (std::abs(x)+std::abs(y) < 2 && !(std::abs(x) == 2 || std::abs(y) == 2))
						v.push_back({ x, y, y*(VIDXRES)+x, 0 });
					if (std::abs(x)+std::abs(y) <= 3 && std::abs(x)+std::abs(y))
						v.push_back({ x, y, y*(VIDXRES)+x, 1 });
					if (std::abs(x)+std::abs(y) == 2)
						v.push_back({ x, y, y*(VIDXRES)+x, 2 });
				}
			return v;
		}();
		return ops;
	}

	// alphas: 0 = 192*cola/255 (centre), 1 = 96*cola/255 (next to it), 2 = 5*cola/255 (the rest)
	const std::vector<PatternOp> &GlowOps()
	{
		static const std::vector<PatternOp> ops = [] {
			std::vector<PatternOp> v;
			auto add = [&v](int x, int y, int a) { v.push_back({ x, y, y*(VIDXRES)+x, a }); };
			add(0, 0, 0);
			add(1, 0, 1);
			add(-1, 0, 1);
			add(0, 1, 1);
			add(0, -1, 1);
			for (int x = 1; x < 6; x++)
			{
				add(0, -x, 2);
				add(0, x, 2);
				add(-x, 0, 2);
				add(x, 0, 2);
				for (int y = 1; y < 6; y++)
				{
					if (x + y > 7)
						continue;
					add(x, -y, 2);
					add(-x, y, 2);
					add(x, y, 2);
					add(-x, -y, 2);
				}
			}
			return v;
		}();
		return ops;
	}

	const int BlobAlpha[2] = { 223, 112 };

	// blendpixel of one colour at a few fixed alphas (none of them 255), without the bounds check
	class FixedBlend
	{
#if defined(__wasm_simd128__) && !defined(PIX16) && !defined(PIX32BGRA)
		// the three channels at once, in 16-bit lanes (a*colour + (255-a)*old is at most 255*255); the
		// pixel's bytes in memory are b, g, r and a fourth that PIXRGB leaves 0, as the zero lane of keep does
		v128_t add[3], keep[3];

	public:
		template<int N>
		FixedBlend(const int (&alphas)[N], int r, int g, int b)
		{
			static_assert(N <= 3, "FixedBlend holds three alphas");
			for (int k = 0; k < N; k++)
			{
				int a = alphas[k];
				add[k] = wasm_u16x8_make(a*b, a*g, a*r, 0, 0, 0, 0, 0);
				keep[k] = wasm_u16x8_make(255 - a, 255 - a, 255 - a, 0, 0, 0, 0, 0);
			}
		}

		void operator ()(pixel *p, int k) const
		{
			v128_t t = wasm_u16x8_extend_low_u8x16(wasm_v128_load32_zero(p));
			v128_t sum = wasm_u16x8_shr(wasm_i16x8_add(wasm_i16x8_mul(t, keep[k]), add[k]), 8);
			wasm_v128_store32_lane(p, wasm_u8x16_narrow_i16x8(sum, sum), 0);
		}
#else
		int ar[3], ag[3], ab[3], keep[3];

	public:
		template<int N>
		FixedBlend(const int (&alphas)[N], int r, int g, int b)
		{
			static_assert(N <= 3, "FixedBlend holds three alphas");
			for (int k = 0; k < N; k++)
			{
				ar[k] = alphas[k]*r;
				ag[k] = alphas[k]*g;
				ab[k] = alphas[k]*b;
				keep[k] = 255 - alphas[k];
			}
		}

		void operator ()(pixel *p, int k) const
		{
			pixel t = *p;
			*p = PIXRGB((ar[k] + keep[k]*PIXR(t)) >> 8, (ag[k] + keep[k]*PIXG(t)) >> 8, (ab[k] + keep[k]*PIXB(t)) >> 8);
		}
#endif
	};

	// addpixel without the bounds check
	inline void AddTo(pixel *p, int r, int g, int b, int a)
	{
		pixel t = *p;
		r = (a*r + 255*PIXR(t)) >> 8;
		g = (a*g + 255*PIXG(t)) >> 8;
		b = (a*b + 255*PIXB(t)) >> 8;
		*p = PIXRGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
	}
}

// Draws the particles asleep whose colour is known from their picture, and lists the ones left to draw one by one
// in `drawn`. Returns false when every particle has to be drawn (nothing sleeps, or not in this display mode).
bool Renderer::DrawSleepers()
{
	auto *st = sim->sleep;
	if (!st || !sim->sleepPicture || !st->valid || !st->settledView || (colour_mode & COLOUR_BASC) || findingElement)
		return false;
	const int words = st->rowWords;
	const size_t size = size_t(words) * YRES;
	const unsigned int with[6] = { render_mode, colour_mode, display_mode, unsigned(decorations_enable), unsigned(blackDecorations), sim->sleepRules };
	auto *cache = reinterpret_cast<const unsigned char *>(graphicscache);
	const size_t cacheSize = sizeof(gcache_item) * PT_NUM;
	if (painted.size() != size || paintedCache.size() != cacheSize)
	{
		painted.assign(size, 0);
		sleepPicture.assign(size_t(XRES) * YRES, 0);
		paintedCache.assign(cache, cache + cacheSize);
		drawn.assign(NPART / 64 + 1, 0);
	}
	if (memcmp(with, paintedWith, sizeof(with)) || memcmp(cache, paintedCache.data(), cacheSize))
	{
		std::fill(painted.begin(), painted.end(), 0);
		std::copy(with, with + 6, paintedWith);
		std::copy(cache, cache + cacheSize, paintedCache.begin());
	}
	const bool tempColours = colour_mode & (COLOUR_HEAT | COLOUR_GRAD);
	bool anyLight = false;
	for (int t : st->energyTypes)
		anyLight = anyLight || sim->elementCount[t] != 0;
	const int lastWord = sim->parts_lastActiveIndex >> 6;
	std::copy(st->awake.begin(), st->awake.begin() + lastWord + 1, drawn.begin());
	auto add = [&](uint64_t bits, int x, const int *sleepers) {
		for (; bits; bits &= bits - 1)
		{
			int i = sleepers[x + __builtin_ctzll(bits)];
			drawn[i >> 6] |= uint64_t(1) << (i & 63);
		}
	};
	for (int y = 0; y < YRES; y++)
	{
		const int *sleepers = &st->sleeper[y * XRES];
		const int *light = sim->photons[y];
		const pixel *from = &sleepPicture[y * XRES];
		pixel *to = vid + y * VIDXRES;
		for (int w = 0; w < words; w++)
		{
			const size_t at = size_t(y) * words + w;
			uint64_t asleep = st->asleep[at];
			if (!asleep)
				continue;
			painted[at] &= ~(st->fresh[at] | st->changed[at] | (st->heated[at] & (tempColours ? ~uint64_t(0) : st->tempShows[at])));
			st->fresh[at] = 0;
			uint64_t known = asleep & painted[at];
			int x0 = w * 64;
			if (asleep != known)
				add(asleep & ~known, x0, sleepers);
			if (!known)
				continue;
			if (anyLight)
			{
				// a pixel with light on it shows the light, not the particle
				for (uint64_t bits = known; bits; bits &= bits - 1)
				{
					int b = __builtin_ctzll(bits);
					if (light[x0 + b])
						known &= ~(uint64_t(1) << b);
				}
			}
			if (known == ~uint64_t(0))
				std::copy(from + x0, from + x0 + 64, to + x0);
			else
				for (uint64_t bits = known; bits; bits &= bits - 1)
				{
					int b = __builtin_ctzll(bits);
					to[x0 + b] = from[x0 + b];
				}
		}
	}
	return true;
}

namespace
{
	// Elements whose graphics function was read and found to look at nothing but the particle (LAVA, ICEI and SNOW:
	// unless what they are made of has one of its own), to change nothing, and to use only plain pixels, blobs, blur
	// and glow. Those without a function of their own are fine too.
	const char *const bandGraphics[] = {
		"DEFAULT_PT_FIRE", "DEFAULT_PT_PLSM", "DEFAULT_PT_HFLM", "DEFAULT_PT_SMKE", "DEFAULT_PT_LAVA", "DEFAULT_PT_ICEI", "DEFAULT_PT_SNOW",
		"DEFAULT_PT_SPRK", "DEFAULT_PT_WOOD", "DEFAULT_PT_BRCK", "DEFAULT_PT_COPR", "DEFAULT_PT_ACID", "DEFAULT_PT_DEUT", "DEFAULT_PT_HSWC",
		"DEFAULT_PT_COAL", "DEFAULT_PT_BCOL", "DEFAULT_PT_PLNT", "DEFAULT_PT_QRTZ", "DEFAULT_PT_PQRT", "DEFAULT_PT_SOIL", "DEFAULT_PT_CLST",
		"DEFAULT_PT_PCLN", "DEFAULT_PT_PUMP", "DEFAULT_PT_SWCH", "DEFAULT_PT_ROCK", "DEFAULT_PT_NEUT", "DEFAULT_PT_PHOT", "DEFAULT_PT_ELEC",
	};
	constexpr int BAND_ROWS = 8 * CELL; // the cells of the fire maps belong to one band each
	constexpr int BAND_REACH = 5; // of the glow
	constexpr int BAND_PIECES = 8;
	constexpr int BAND_MIN = 4000; // particles that make it worth the while
}

// render_parts on all threads (turbo mode). Returns false when this frame can't be split up (nothing drawn yet).
bool Renderer::DrawInBands(bool sleepers)
{
	if (sim->turboThreads <= 1 || findingElement)
		return false;
	auto &builtin = GetElements();
	static std::vector<char> allowed;
	if (allowed.empty())
	{
		allowed.assign(PT_NUM, 0);
		for (int t = 1; t < PT_NUM; t++)
			for (auto *id : bandGraphics)
				if (builtin[t].Identifier == id)
					allowed[t] = 1;
	}
	// by element: how far it may spread, -1 for those that can't be drawn in bands
	std::vector<int> reach(PT_NUM, -1);
	for (int t = 1; t < PT_NUM; t++)
	{
		auto &e = sim->elements[t];
		if (e.Graphics && e.Graphics != &Element::defaultGraphics && !(e.Graphics == builtin[t].Graphics && allowed[t]))
			continue;
		reach[t] = BAND_REACH;
		if (graphicscache[t].isready && !(render_mode & PMODE_BLOB) && !colour_mode)
		{
			// what DrawParticles makes of its mode
			unsigned int mode = graphicscache[t].pixel_mode;
			if ((mode & FIRE_ADD) && !(render_mode & FIRE_ADD))
				mode |= PMODE_GLOW;
			if ((mode & FIRE_BLEND) && !(render_mode & FIRE_BLEND))
				mode |= PMODE_BLUR;
			if (!(mode & render_mode & (PMODE_GLOW | PMODE_BLUR | PMODE_BLOB)))
				reach[t] = 0;
		}
	}
	const int last = sim->parts_lastActiveIndex, bands = (YRES + BAND_ROWS - 1) / BAND_ROWS;
	if (sleepers)
	{
		int toDraw = 0;
		for (int w = 0; w <= last >> 6; w++)
			toDraw += __builtin_popcountll(drawn[w]);
		if (toDraw < BAND_MIN)
			return false;
	}
	else if (sim->NUM_PARTS < BAND_MIN)
		return false;

	// which particles each band needs, in index order
	bandLists.resize(size_t(bands) * BAND_PIECES);
	std::atomic<bool> suitable{ true };
	sim->TurboRows(BAND_PIECES, [&](int from, int to) {
		for (int piece = from; piece < to; piece++)
		{
			auto *lists = &bandLists[size_t(piece) * bands];
			for (int band = 0; band < bands; band++)
				lists[band].clear();
			const int words = (last >> 6) + 1;
			for (int w = int(int64_t(words) * piece / BAND_PIECES); w < int(int64_t(words) * (piece + 1) / BAND_PIECES); w++)
				for (uint64_t bits = sleepers ? drawn[w] : ~uint64_t(0); bits; bits &= bits - 1)
				{
					int i = w * 64 + __builtin_ctzll(bits);
					if (i > last)
						break;
					auto &p = sim->parts[i];
					int t = p.type;
					if (t <= 0 || t >= PT_NUM)
						continue;
					int nx = (int)(p.x + 0.5f), ny = (int)(p.y + 0.5f);
					if (nx < 0 || ny < 0 || nx >= XRES || ny >= YRES)
						continue;
					if (reach[t] < 0)
					{
						suitable = false;
						return;
					}
					if ((t == PT_LAVA || t == PT_ICEI || t == PT_SNOW) && p.ctype > 0 && p.ctype < PT_NUM &&
						(sim->elements[p.ctype].MoltenGraphics || sim->elements[p.ctype].FrozenGraphics))
					{
						suitable = false;
						return;
					}
					int first = std::max(0, ny - reach[t]) / BAND_ROWS, end = std::min(YRES - 1, ny + reach[t]) / BAND_ROWS;
					for (int band = first; band <= end; band++)
						lists[band].push_back(i);
				}
		}
	});
	if (!suitable)
		return false;
	GlowOps(); // (made when first used)
	BlurOps();
	bandCacheable.assign(bands, {});
	sim->TurboRows(bands, [&](int from, int to) {
		for (int band = from; band < to; band++)
		{
			auto &cacheable = bandCacheable[band];
			cacheable.assign(PT_NUM, -1);
			int top = band ? band * BAND_ROWS : INT_MIN, bottom = band + 1 < bands ? (band + 1) * BAND_ROWS : INT_MAX;
			for (int piece = 0; piece < BAND_PIECES; piece++)
			{
				auto &list = bandLists[size_t(piece) * bands + band];
				DrawParticles<true>(sleepers, list.data(), int(list.size()), top, bottom, &cacheable);
			}
		}
	});
	// elements that turned out to look the same always
	for (auto &cacheable : bandCacheable)
		for (int t = 0; t < PT_NUM; t++)
			if (cacheable[t] >= 0 && !graphicscache[t].isready)
				CacheGraphics(t, cacheable[t]);
	return true;
}

// Fills graphicscache for an element whose graphics function said that it always gives the same
void Renderer::CacheGraphics(int t, int i)
{
	auto &e = sim->elements[t];
	auto &p = sim->parts[i];
	gcache_item c;
	c.pixel_mode = PMODE_FLAT;
	c.cola = 255;
	c.colr = PIXR(e.Colour);
	c.colg = PIXG(e.Colour);
	c.colb = PIXB(e.Colour);
	c.firea = c.firer = c.fireg = c.fireb = 0;
	if (e.Graphics)
		e.Graphics(this, &p, (int)(p.x + 0.5f), (int)(p.y + 0.5f), &c.pixel_mode, &c.cola, &c.colr, &c.colg, &c.colb, &c.firea, &c.firer, &c.fireg, &c.fireb);
	c.isready = 1;
	graphicscache[t] = c;
}

void Renderer::render_parts()
{
	int nx, ny;
	if(!sim)
		return;
	if (gridSize)//draws the grid
	{
		for (ny=0; ny<YRES; ny++)
			for (nx=0; nx<XRES; nx++)
			{
				if (ny%(4*gridSize) == 0)
					blendpixel(nx, ny, 100, 100, 100, 80);
				if (nx%(4*gridSize) == 0 && ny%(4*gridSize) != 0)
					blendpixel(nx, ny, 100, 100, 100, 80);
			}
	}
	foundElements = 0;
	const bool sleepers = DrawSleepers();
	if (!DrawInBands(sleepers))
		DrawParticles<false>(sleepers);
}

// Draws the particles one by one, in index order. Band: only the ones listed (elements of bandGraphics), and only
// what lands on the rows from top to bottom; several bands at the same time make the same picture.
template<bool Band>
void Renderer::DrawParticles(const bool sleepers, const int *list, int count, const int top, const int bottom, std::vector<int> *cacheable)
{
	int deca, decr, decg, decb, cola, colr, colg, colb, firea, firer, fireg, fireb, pixel_mode, q, i, t, nx, ny, x;
	int orbd[4] = {0, 0, 0, 0}, orbl[4] = {0, 0, 0, 0};
	float gradv, flicker;
	Particle *parts = sim->parts;
	Element *elements = sim->elements.data();
	auto inBand = [top, bottom](int y0, int y1) {
		return !Band || (y0 >= top && y1 < bottom);
	};
	for(int k = 0; Band ? k < count : k<=sim->parts_lastActiveIndex; k++) {
		if (!Band && sleepers)
		{
			// on to the next one that isn't in the picture yet
			uint64_t bits = drawn[k >> 6] >> (k & 63);
			if (!bits)
			{
				k |= 63;
				continue;
			}
			k += __builtin_ctzll(bits);
			if (k > sim->parts_lastActiveIndex)
				break;
		}
		i = Band ? list[k] : k;
		if (sim->parts[i].type && sim->parts[i].type >= 0 && sim->parts[i].type < PT_NUM) {
			t = sim->parts[i].type;

			nx = (int)(sim->parts[i].x+0.5f);
			ny = (int)(sim->parts[i].y+0.5f);

			if(nx >= XRES || nx < 0 || ny >= YRES || ny < 0)
				continue;
			if(TYP(sim->photons[ny][nx]) && !(sim->elements[t].Properties & TYPE_ENERGY) && t!=PT_STKM && t!=PT_STKM2 && t!=PT_FIGH)
				continue;
			// the other bands near it draw what it spreads there
			const bool mine = inBand(ny, ny);
			bool ready = graphicscache[t].isready;

			//Defaults
			pixel_mode = 0 | PMODE_FLAT;
			cola = 255;
			colr = PIXR(elements[t].Colour);
			colg = PIXG(elements[t].Colour);
			colb = PIXB(elements[t].Colour);
			firer = fireg = fireb = firea = 0;

			deca = (sim->parts[i].dcolour>>24)&0xFF;
			decr = (sim->parts[i].dcolour>>16)&0xFF;
			decg = (sim->parts[i].dcolour>>8)&0xFF;
			decb = (sim->parts[i].dcolour)&0xFF;

			if(decorations_enable && blackDecorations)
			{
				if(deca < 250 || decr > 5 || decg > 5 || decb > 5)
					deca = 0;
				else
				{
					deca = 255;
					decr = decg = decb = 0;
				}
			}

			{
				if (ready)
				{
					pixel_mode = graphicscache[t].pixel_mode;
					cola = graphicscache[t].cola;
					colr = graphicscache[t].colr;
					colg = graphicscache[t].colg;
					colb = graphicscache[t].colb;
					firea = graphicscache[t].firea;
					firer = graphicscache[t].firer;
					fireg = graphicscache[t].fireg;
					fireb = graphicscache[t].fireb;
				}
				else if(!(colour_mode & COLOUR_BASC))
				{
					if (!elements[t].Graphics || (*(elements[t].Graphics))(this, &(sim->parts[i]), nx, ny, &pixel_mode, &cola, &colr, &colg, &colb, &firea, &firer, &fireg, &fireb)) //That's a lot of args, a struct might be better
					{
						ready = true;
						if constexpr (Band)
							(*cacheable)[t] = i;
						else
						{
						graphicscache[t].isready = 1;
						graphicscache[t].pixel_mode = pixel_mode;
						graphicscache[t].cola = cola;
						graphicscache[t].colr = colr;
						graphicscache[t].colg = colg;
						graphicscache[t].colb = colb;
						graphicscache[t].firea = firea;
						graphicscache[t].firer = firer;
						graphicscache[t].fireg = fireg;
						graphicscache[t].fireb = fireb;
						}
					}
				}
				if((elements[t].Properties & PROP_HOT_GLOW) && sim->parts[i].temp>(elements[t].HighTemperature-800.0f))
				{
					gradv = 3.1415/(2*elements[t].HighTemperature-(elements[t].HighTemperature-800.0f));
					auto caddress = int((sim->parts[i].temp>elements[t].HighTemperature)?elements[t].HighTemperature-(elements[t].HighTemperature-800.0f):sim->parts[i].temp-(elements[t].HighTemperature-800.0f));
					colr += int(sin(gradv*caddress) * 226);
					colg += int(sin(gradv*caddress*4.55 +3.14) * 34);
					colb += int(sin(gradv*caddress*2.22 +3.14) * 64);
				}

				if((pixel_mode & FIRE_ADD) && !(render_mode & FIRE_ADD))
					pixel_mode |= PMODE_GLOW;
				if((pixel_mode & FIRE_BLEND) && !(render_mode & FIRE_BLEND))
					pixel_mode |= PMODE_BLUR;
				if((pixel_mode & PMODE_BLUR) && !(render_mode & PMODE_BLUR))
					pixel_mode |= PMODE_FLAT;
				if((pixel_mode & PMODE_GLOW) && !(render_mode & PMODE_GLOW))
					pixel_mode |= PMODE_BLEND;
				if (render_mode & PMODE_BLOB)
					pixel_mode |= PMODE_BLOB;

				pixel_mode &= render_mode;

				//Alter colour based on display mode
				if(colour_mode & COLOUR_HEAT)
				{
					constexpr float min_temp = MIN_TEMP;
					constexpr float max_temp = MAX_TEMP;
					firea = 255;
					auto color = heatTableAt(int((sim->parts[i].temp - min_temp) / (max_temp - min_temp) * 1024));
					firer = colr = PIXR(color);
					fireg = colg = PIXG(color);
					fireb = colb = PIXB(color);
					cola = 255;
					if(pixel_mode & (FIREMODE | PMODE_GLOW))
						pixel_mode = (pixel_mode & ~(FIREMODE|PMODE_GLOW)) | PMODE_BLUR;
					else if ((pixel_mode & (PMODE_BLEND | PMODE_ADD)) == (PMODE_BLEND | PMODE_ADD))
						pixel_mode = (pixel_mode & ~(PMODE_BLEND|PMODE_ADD)) | PMODE_FLAT;
					else if (!pixel_mode)
						pixel_mode |= PMODE_FLAT;
				}
				else if(colour_mode & COLOUR_LIFE)
				{
					gradv = 0.4f;
					if (!(sim->parts[i].life<5))
						q = int(sqrt((float)sim->parts[i].life));
					else
						q = sim->parts[i].life;
					colr = colg = colb = int(sin(gradv*q) * 100 + 128);
					cola = 255;
					if(pixel_mode & (FIREMODE | PMODE_GLOW))
						pixel_mode = (pixel_mode & ~(FIREMODE|PMODE_GLOW)) | PMODE_BLUR;
					else if ((pixel_mode & (PMODE_BLEND | PMODE_ADD)) == (PMODE_BLEND | PMODE_ADD))
						pixel_mode = (pixel_mode & ~(PMODE_BLEND|PMODE_ADD)) | PMODE_FLAT;
					else if (!pixel_mode)
						pixel_mode |= PMODE_FLAT;
				}
				else if(colour_mode & COLOUR_BASC)
				{
					colr = PIXR(elements[t].Colour);
					colg = PIXG(elements[t].Colour);
					colb = PIXB(elements[t].Colour);
					pixel_mode = PMODE_FLAT;
				}

				//Apply decoration colour
				if(!(colour_mode & ~COLOUR_GRAD) && decorations_enable && deca)
				{
					deca++;
					if(!(pixel_mode & NO_DECO))
					{
						colr = (deca*decr + (256-deca)*colr) >> 8;
						colg = (deca*decg + (256-deca)*colg) >> 8;
						colb = (deca*decb + (256-deca)*colb) >> 8;
					}

					if(pixel_mode & DECO_FIRE)
					{
						firer = (deca*decr + (256-deca)*firer) >> 8;
						fireg = (deca*decg + (256-deca)*fireg) >> 8;
						fireb = (deca*decb + (256-deca)*fireb) >> 8;
					}
				}

				if (colour_mode & COLOUR_GRAD)
				{
					auto frequency = 0.05f;
					auto q = int(sim->parts[i].temp-40);
					colr = int(sin(frequency*q) * 16 + colr);
					colg = int(sin(frequency*q) * 16 + colg);
					colb = int(sin(frequency*q) * 16 + colb);
					if(pixel_mode & (FIREMODE | PMODE_GLOW)) pixel_mode = (pixel_mode & ~(FIREMODE|PMODE_GLOW)) | PMODE_BLUR;
				}

				//All colours are now set, check ranges
				if(colr>255) colr = 255;
				else if(colr<0) colr = 0;
				if(colg>255) colg = 255;
				else if(colg<0) colg = 0;
				if(colb>255) colb = 255;
				else if(colb<0) colb = 0;
				if(cola>255) cola = 255;
				else if(cola<0) cola = 0;

				if(firer>255) firer = 255;
				else if(firer<0) firer = 0;
				if(fireg>255) fireg = 255;
				else if(fireg<0) fireg = 0;
				if(fireb>255) fireb = 255;
				else if(fireb<0) fireb = 0;
				if(firea>255) firea = 255;
				else if(firea<0) firea = 0;

				if (findingElement)
				{
					if (TYP(findingElement) == parts[i].type &&
							(parts[i].type != PT_LIFE || (ID(findingElement) == parts[i].ctype)))
					{
						colr = firer = 255;
						colg = fireg = colb = fireb = 0;
						foundElements++;
					}
					else
					{
						colr /= 10;
						colg /= 10;
						colb /= 10;
						firer /= 5;
						fireg /= 5;
						fireb /= 5;
					}
				}

				// a particle asleep that is a plain pixel goes into the picture (the ones whose colour depends on
				// more than themselves aren't ready in graphicscache)
				if (mine && sleepers && pixel_mode == PMODE_FLAT && (ready || sim->sleep->types[t].ownColour))
				{
					size_t at = size_t(ny) * sim->sleep->rowWords + (nx >> 6);
					uint64_t bit = uint64_t(1) << (nx & 63);
					if ((sim->sleep->asleep[at] & ~sim->sleep->changed[at] & bit) && sim->sleep->sleeper[ny * XRES + nx] == i)
					{
						sleepPicture[ny * XRES + nx] = PIXRGB(colr, colg, colb);
						painted[at] |= bit;
					}
				}

				if (!mine && !(pixel_mode & (PMODE_BLOB | PMODE_GLOW | PMODE_BLUR)))
					continue;
				//Pixel rendering
				if (!Band && (pixel_mode & EFFECT_LINES))
				{
					if (t==PT_SOAP)
					{
						if ((parts[i].ctype&3) == 3 && parts[i].tmp >= 0 && parts[i].tmp < NPART)
							draw_line(nx, ny, (int)(parts[parts[i].tmp].x+0.5f), (int)(parts[parts[i].tmp].y+0.5f), colr, colg, colb, cola);
					}
				}
				if(!Band && (pixel_mode & PSPEC_STICKMAN))
				{
					int legr, legg, legb;
					playerst *cplayer;
					if(t==PT_STKM)
						cplayer = &sim->player;
					else if(t==PT_STKM2)
						cplayer = &sim->player2;
					else if (t==PT_FIGH && sim->parts[i].tmp >= 0 && sim->parts[i].tmp < MAX_FIGHTERS)
						cplayer = &sim->fighters[(unsigned char)sim->parts[i].tmp];
					else
						continue;

					if (mousePos.X>(nx-3) && mousePos.X<(nx+3) && mousePos.Y<(ny+3) && mousePos.Y>(ny-3)) //If mouse is in the head
					{
						String hp = String::Build(Format::Width(sim->parts[i].life, 3));
						drawtext(mousePos.X-8-2*(sim->parts[i].life<100)-2*(sim->parts[i].life<10), mousePos.Y-12, hp, 255, 255, 255, 255);
					}

					if (findingElement == t)
					{
						colr = 255;
						colg = colb = 0;
					}
					else if (colour_mode != COLOUR_HEAT)
					{
						if (cplayer->fan)
						{
							colr = PIXR(0x8080FF);
							colg = PIXG(0x8080FF);
							colb = PIXB(0x8080FF);
						}
						else if (cplayer->elem < PT_NUM && cplayer->elem > 0)
						{
							colr = PIXR(elements[cplayer->elem].Colour);
							colg = PIXG(elements[cplayer->elem].Colour);
							colb = PIXB(elements[cplayer->elem].Colour);
						}
						else
						{
							colr = 0x80;
							colg = 0x80;
							colb = 0xFF;
						}
					}

					if (findingElement && findingElement == t)
					{
						legr = 255;
						legg = legb = 0;
					}
					else if (colour_mode==COLOUR_HEAT)
					{
						legr = colr;
						legg = colg;
						legb = colb;
					}
					else if (t==PT_STKM2)
					{
						legr = 100;
						legg = 100;
						legb = 255;
					}
					else
					{
						legr = 255;
						legg = 255;
						legb = 255;
					}

					if (findingElement && findingElement != t)
					{
						colr /= 10;
						colg /= 10;
						colb /= 10;
						legr /= 10;
						legg /= 10;
						legb /= 10;
					}

					//head
					if(t==PT_FIGH)
					{
						draw_line(nx, ny+2, nx+2, ny, colr, colg, colb, 255);
						draw_line(nx+2, ny, nx, ny-2, colr, colg, colb, 255);
						draw_line(nx, ny-2, nx-2, ny, colr, colg, colb, 255);
						draw_line(nx-2, ny, nx, ny+2, colr, colg, colb, 255);
					}
					else
					{
						draw_line(nx-2, ny+2, nx+2, ny+2, colr, colg, colb, 255);
						draw_line(nx-2, ny-2, nx+2, ny-2, colr, colg, colb, 255);
						draw_line(nx-2, ny-2, nx-2, ny+2, colr, colg, colb, 255);
						draw_line(nx+2, ny-2, nx+2, ny+2, colr, colg, colb, 255);
					}
					//legs
					draw_line(nx, ny+3, int(cplayer->legs[0]), int(cplayer->legs[1]), legr, legg, legb, 255);
					draw_line(int(cplayer->legs[0]), int(cplayer->legs[1]), int(cplayer->legs[4]), int(cplayer->legs[5]), legr, legg, legb, 255);
					draw_line(nx, ny+3, int(cplayer->legs[8]), int(cplayer->legs[9]), legr, legg, legb, 255);
					draw_line(int(cplayer->legs[8]), int(cplayer->legs[9]), int(cplayer->legs[12]), int(cplayer->legs[13]), legr, legg, legb, 255);
					if (cplayer->rocketBoots)
					{
						for (int leg=0; leg<2; leg++)
						{
							int nx = int(cplayer->legs[leg*8+4]), ny = int(cplayer->legs[leg*8+5]);
							int colr = 255, colg = 0, colb = 255;
							if (((int)(cplayer->comm)&0x04) == 0x04 || (((int)(cplayer->comm)&0x01) == 0x01 && leg==0) || (((int)(cplayer->comm)&0x02) == 0x02 && leg==1))
								blendpixel(nx, ny, 0, 255, 0, 255);
							else
								blendpixel(nx, ny, 255, 0, 0, 255);
							blendpixel(nx+1, ny, colr, colg, colb, 223);
							blendpixel(nx-1, ny, colr, colg, colb, 223);
							blendpixel(nx, ny+1, colr, colg, colb, 223);
							blendpixel(nx, ny-1, colr, colg, colb, 223);

							blendpixel(nx+1, ny-1, colr, colg, colb, 112);
							blendpixel(nx-1, ny-1, colr, colg, colb, 112);
							blendpixel(nx+1, ny+1, colr, colg, colb, 112);
							blendpixel(nx-1, ny+1, colr, colg, colb, 112);
						}
					}
				}
				if(mine && (pixel_mode & PMODE_FLAT))
				{
					vid[ny*(VIDXRES)+nx] = PIXRGB(colr,colg,colb);
				}
				if(mine && (pixel_mode & PMODE_BLEND))
				{
					blendpixel(nx, ny, colr, colg, colb, cola);
				}
				if(mine && (pixel_mode & PMODE_ADD))
				{
					addpixel(nx, ny, colr, colg, colb, cola);
				}
				if(pixel_mode & PMODE_BLOB)
				{
					if (mine)
						vid[ny*(VIDXRES)+nx] = PIXRGB(colr,colg,colb);

					if (Band && !inBand(ny - 1, ny + 1))
					{
						for (int dy = -1; dy <= 1; dy++)
							for (int dx = -1; dx <= 1; dx++)
								if ((dx || dy) && inBand(ny + dy, ny + dy))
									blendpixel(nx + dx, ny + dy, colr, colg, colb, dx && dy ? 112 : 223);
					}
					else if (nx >= 1 && ny >= 1)
					{
						pixel *centre = vid + ny*(VIDXRES) + nx;
						FixedBlend blend(BlobAlpha, colr, colg, colb);
						blend(centre + 1, 0);
						blend(centre - 1, 0);
						blend(centre + VIDXRES, 0);
						blend(centre - VIDXRES, 0);

						blend(centre + 1 - VIDXRES, 1);
						blend(centre - 1 - VIDXRES, 1);
						blend(centre + 1 + VIDXRES, 1);
						blend(centre - 1 + VIDXRES, 1);
					}
					else
					{
						blendpixel(nx+1, ny, colr, colg, colb, 223);
						blendpixel(nx-1, ny, colr, colg, colb, 223);
						blendpixel(nx, ny+1, colr, colg, colb, 223);
						blendpixel(nx, ny-1, colr, colg, colb, 223);

						blendpixel(nx+1, ny-1, colr, colg, colb, 112);
						blendpixel(nx-1, ny-1, colr, colg, colb, 112);
						blendpixel(nx+1, ny+1, colr, colg, colb, 112);
						blendpixel(nx-1, ny+1, colr, colg, colb, 112);
					}
				}
				if(pixel_mode & PMODE_GLOW)
				{
					int cola1 = (5*cola)/255;
					const int alphas[3] = { (192*cola)/255, (96*cola)/255, cola1 };
					// the glow reaches 5 pixels; particles are left of XRES and above YRES, so only the
					// left and top edges need the clipped path
					if (Band && !inBand(ny - 5, ny + 5))
					{
						for (auto &op : GlowOps())
							if (inBand(ny + op.dy, ny + op.dy))
								addpixel(nx+op.dx, ny+op.dy, colr, colg, colb, alphas[op.a]);
					}
					else if (nx >= 5 && ny >= 5)
					{
						pixel *centre = vid + ny*(VIDXRES) + nx;
						for (auto &op : GlowOps())
							AddTo(centre + op.offset, colr, colg, colb, alphas[op.a]);
					}
					else
						for (auto &op : GlowOps())
							addpixel(nx+op.dx, ny+op.dy, colr, colg, colb, alphas[op.a]);
				}
				if(pixel_mode & PMODE_BLUR)
				{
					if (Band && !inBand(ny - 3, ny + 3))
					{
						for (auto &op : BlurOps())
							if (inBand(ny + op.dy, ny + op.dy))
								blendpixel(nx+op.dx, ny+op.dy, colr, colg, colb, BlurAlpha[op.a]);
					}
					else if (nx >= 3 && ny >= 3)
					{
						pixel *centre = vid + ny*(VIDXRES) + nx;
						FixedBlend blend(BlurAlpha, colr, colg, colb);
						for (auto &op : BlurOps())
							blend(centre + op.offset, op.a);
					}
					else
						for (auto &op : BlurOps())
							blendpixel(nx+op.dx, ny+op.dy, colr, colg, colb, BlurAlpha[op.a]);
				}
				if(!Band && (pixel_mode & PMODE_SPARK))
				{
					flicker = float(random_gen()%20);
					gradv = 4*sim->parts[i].life + flicker;
					for (x = 0; gradv>0.5; x++) {
						addpixel(nx+x, ny, colr, colg, colb, int(gradv));
						addpixel(nx-x, ny, colr, colg, colb, int(gradv));

						addpixel(nx, ny+x, colr, colg, colb, int(gradv));
						addpixel(nx, ny-x, colr, colg, colb, int(gradv));
						gradv = gradv/1.5f;
					}
				}
				if(!Band && (pixel_mode & PMODE_FLARE))
				{
					flicker = float(random_gen()%20);
					gradv = flicker + fabs(parts[i].vx)*17 + fabs(sim->parts[i].vy)*17;
					blendpixel(nx, ny, colr, colg, colb, int((gradv*4)>255?255:(gradv*4)) );
					blendpixel(nx+1, ny, colr, colg, colb,int( (gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx-1, ny, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx, ny+1, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx, ny-1, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					if (gradv>255) gradv=255;
					blendpixel(nx+1, ny-1, colr, colg, colb, int(gradv));
					blendpixel(nx-1, ny-1, colr, colg, colb, int(gradv));
					blendpixel(nx+1, ny+1, colr, colg, colb, int(gradv));
					blendpixel(nx-1, ny+1, colr, colg, colb, int(gradv));
					for (x = 1; gradv>0.5; x++) {
						addpixel(nx+x, ny, colr, colg, colb, int(gradv));
						addpixel(nx-x, ny, colr, colg, colb, int(gradv));
						addpixel(nx, ny+x, colr, colg, colb, int(gradv));
						addpixel(nx, ny-x, colr, colg, colb, int(gradv));
						gradv = gradv/1.2f;
					}
				}
				if(!Band && (pixel_mode & PMODE_LFLARE))
				{
					flicker = float(random_gen()%20);
					gradv = flicker + fabs(parts[i].vx)*17 + fabs(parts[i].vy)*17;
					blendpixel(nx, ny, colr, colg, colb, int((gradv*4)>255?255:(gradv*4)) );
					blendpixel(nx+1, ny, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx-1, ny, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx, ny+1, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					blendpixel(nx, ny-1, colr, colg, colb, int((gradv*2)>255?255:(gradv*2)) );
					if (gradv>255) gradv=255;
					blendpixel(nx+1, ny-1, colr, colg, colb, int(gradv));
					blendpixel(nx-1, ny-1, colr, colg, colb, int(gradv));
					blendpixel(nx+1, ny+1, colr, colg, colb, int(gradv));
					blendpixel(nx-1, ny+1, colr, colg, colb, int(gradv));
					for (x = 1; gradv>0.5; x++) {
						addpixel(nx+x, ny, colr, colg, colb, int(gradv));
						addpixel(nx-x, ny, colr, colg, colb, int(gradv));
						addpixel(nx, ny+x, colr, colg, colb, int(gradv));
						addpixel(nx, ny-x, colr, colg, colb, int(gradv));
						gradv = gradv/1.01f;
					}
				}
				if (!Band && (pixel_mode & EFFECT_GRAVIN))
				{
					int nxo = 0;
					int nyo = 0;
					int r;
					float drad = 0.0f;
					float ddist = 0.0f;
					sim->orbitalparts_get(parts[i].life, parts[i].ctype, orbd, orbl);
					for (r = 0; r < 4; r++) {
						ddist = ((float)orbd[r])/16.0f;
						drad = (M_PI * ((float)orbl[r]) / 180.0f)*1.41f;
						nxo = (int)(ddist*cos(drad));
						nyo = (int)(ddist*sin(drad));
						if (ny+nyo>0 && ny+nyo<YRES && nx+nxo>0 && nx+nxo<XRES && TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_PRTI
								&& TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_CBMB && TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_TIME)
							addpixel(nx+nxo, ny+nyo, colr, colg, colb, 255-orbd[r]);
					}
				}
				if (!Band && (pixel_mode & EFFECT_GRAVOUT))
				{
					int nxo = 0;
					int nyo = 0;
					int r;
					float drad = 0.0f;
					float ddist = 0.0f;
					sim->orbitalparts_get(parts[i].life, parts[i].ctype, orbd, orbl);
					for (r = 0; r < 4; r++) {
						ddist = ((float)orbd[r])/16.0f;
						drad = (M_PI * ((float)orbl[r]) / 180.0f)*1.41f;
						nxo = (int)(ddist*cos(drad));
						nyo = (int)(ddist*sin(drad));
						if (ny+nyo>0 && ny+nyo<YRES && nx+nxo>0 && nx+nxo<XRES && TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_PRTO
								&& TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_CBMB && TYP(sim->pmap[ny+nyo][nx+nxo]) != PT_TIME)
							addpixel(nx+nxo, ny+nyo, colr, colg, colb, 255-orbd[r]);
					}
				}
				if (!Band && (pixel_mode & EFFECT_DBGLINES) && !(display_mode&DISPLAY_PERS))
				{
					// draw lines connecting wifi/portal channels
					if (mousePos.X == nx && mousePos.Y == ny && i == ID(sim->pmap[ny][nx]) && debugLines)
					{
						int type = parts[i].type, tmp = sim->faraday_map[ny / CELL][nx / CELL] * CHANNELS + (int)((parts[i].temp-73.15f)/100+1), othertmp;
						if (type == PT_PRTI)
							type = PT_PRTO;
						else if (type == PT_PRTO)
							type = PT_PRTI;
						for (int z = 0; z <= sim->parts_lastActiveIndex; z++)
						{
							if (parts[z].type == type)
							{
								othertmp = sim->faraday_map[(int)(parts[z].y+0.5f) / CELL][(int)(parts[z].x+0.5f) / CELL] * CHANNELS + (int)((parts[z].temp-73.15f)/100+1);
								if (tmp == othertmp)
									xor_line(nx,ny,(int)(parts[z].x+0.5f),(int)(parts[z].y+0.5f));
							}
						}
					}
				}
				//Fire effects
				if (!mine)
					continue;
				if(firea && (pixel_mode & FIRE_BLEND))
				{
					firea /= 2;
					fire_r[ny/CELL][nx/CELL] = (firea*firer + (255-firea)*fire_r[ny/CELL][nx/CELL]) >> 8;
					fire_g[ny/CELL][nx/CELL] = (firea*fireg + (255-firea)*fire_g[ny/CELL][nx/CELL]) >> 8;
					fire_b[ny/CELL][nx/CELL] = (firea*fireb + (255-firea)*fire_b[ny/CELL][nx/CELL]) >> 8;
				}
				if(firea && (pixel_mode & FIRE_ADD))
				{
					firea /= 8;
					firer = ((firea*firer) >> 8) + fire_r[ny/CELL][nx/CELL];
					fireg = ((firea*fireg) >> 8) + fire_g[ny/CELL][nx/CELL];
					fireb = ((firea*fireb) >> 8) + fire_b[ny/CELL][nx/CELL];

					if(firer>255)
						firer = 255;
					if(fireg>255)
						fireg = 255;
					if(fireb>255)
						fireb = 255;

					fire_r[ny/CELL][nx/CELL] = firer;
					fire_g[ny/CELL][nx/CELL] = fireg;
					fire_b[ny/CELL][nx/CELL] = fireb;
				}
				if(firea && (pixel_mode & FIRE_SPARK))
				{
					firea /= 4;
					fire_r[ny/CELL][nx/CELL] = (firea*firer + (255-firea)*fire_r[ny/CELL][nx/CELL]) >> 8;
					fire_g[ny/CELL][nx/CELL] = (firea*fireg + (255-firea)*fire_g[ny/CELL][nx/CELL]) >> 8;
					fire_b[ny/CELL][nx/CELL] = (firea*fireb + (255-firea)*fire_b[ny/CELL][nx/CELL]) >> 8;
				}
			}
		}
	}
}

void Renderer::draw_other() // EMP effect
{
	int i, j;
	int emp_decor = sim->emp_decor;
	if (emp_decor>40) emp_decor = 40;
	if (emp_decor<0) emp_decor = 0;
	if (!(render_mode & EFFECT)) // not in nothing mode
		return;
	if (emp_decor>0)
	{
		int r=int(emp_decor*2.5), g=int(100+emp_decor*1.5), b=255;
		int a=int((1.0*emp_decor/110)*255);
		if (r>255) r=255;
		if (g>255) g=255;
		if (b>255) g=255;
		if (a>255) a=255;
		for (j=0; j<YRES; j++)
			for (i=0; i<XRES; i++)
			{
				blendpixel(i, j, r, g, b, a);
			}
	}
}
#endif

void Renderer::draw_grav()
{
	int x, y, i, ca;
	float nx, ny, dist;

	if(!gravityFieldEnabled)
		return;

	for (y=0; y<YRES/CELL; y++)
	{
		for (x=0; x<XRES/CELL; x++)
		{
			ca = y*(XRES/CELL)+x;
			if(fabsf(sim->gravx[ca]) <= 0.001f && fabsf(sim->gravy[ca]) <= 0.001f)
				continue;
			nx = float(x*CELL);
			ny = float(y*CELL);
			dist = fabsf(sim->gravy[ca])+fabsf(sim->gravx[ca]);
			for(i = 0; i < 4; i++)
			{
				nx -= sim->gravx[ca]*0.5f;
				ny -= sim->gravy[ca]*0.5f;
				addpixel((int)(nx+0.5f), (int)(ny+0.5f), 255, 255, 255, (int)(dist*20.0f));
			}
		}
	}
}

void Renderer::draw_time_dilation() {
	if (!timeDilationFieldEnabled || !sim->anyTimeDilation)
		return;
	
	int x, y, i, j, r, g, b;
	float strength;
	for (y = 0; y < YRES / CELL; y++) {
		for (x = 0; x < XRES / CELL; x++) {
			if (!sim->time_dilation[y][x])
				continue;
			strength = sim->time_dilation[y][x];
			strength = strength < 0.0f ?
				clamp_flt(-strength, 0.0f, -sim->MIN_TIME_DILATION) :
				clamp_flt(strength, 0.0f, sim->MAX_TIME_DILATION);

			// Slow is green, speedup is magenta
			if (sim->time_dilation[y][x] < 0) {
				r = 73, g = 216, b = 151; // Green
			} else {
				r = 182, g = 39, b = 104; // Magenta
			}

			for (j = 0; j < CELL; j++) // Draws the colors
				for (i = 0; i < CELL; i++) {
					if (!sim->pmap[y * CELL + j][x * CELL + i]) {
						float m = 0.5f + 0.5f * (1 - (abs(CELL / 2 - j) + abs(CELL / 2 - i)) / (float)CELL);
						addpixel(x * CELL + i, y * CELL + j, r, g, b, (int)(m * strength * 0.9f));
					}
				}
		}
	}
}

void Renderer::draw_magnetic_field() {
	if (!magneticFieldEnabled || !sim->emfield->isEnabled)
		return;
	
	int x, y, i, j, r, g, b;
	float strength;
	for (y = 0; y < YRES / EMCELL; y++) {
		for (x = 0; x < XRES / EMCELL; x++) {
			if (!sim->emfield->magnetic[sim->emfield->XY(x, y)])
				continue;

			strength = sim->emfield->magnetic[sim->emfield->XY(x, y)];
			strength = strength < 0.0f ?
				-clamp_flt(-strength, 0.0f, 256.0f) :
				clamp_flt(strength, 0.0f, 256.0f);

			// Gold is positive, blue is negative
			if (strength > 0) { r = 255, g = 165, b = 10; } // Gold
			else              { r = 0, g = 70, b = 250;   } // Blue

			for (j = 0; j < EMCELL; j++) // Draws the colors
				for (i = 0; i < EMCELL; i++) {
					if (!sim->pmap[y * EMCELL + j][x * EMCELL + i]) {
						// float m = 0.5f + 0.5f * (1 - (abs(EMCELL / 2 - j) + abs(EMCELL / 2 - i)) / (float)EMCELL);
						addpixel(x * EMCELL + i, y * EMCELL + j, r, g, b, abs(strength)); // (int)(m * strength * 0.9f));
					}
				}
		}
	}
}

void Renderer::draw_electric_field() {
	if (!electricFieldEnabled || !sim->emfield->isEnabled)
		return;
	
	int x, y, i, j, r, g, b;
	float strength;
	for (y = 0; y < YRES / EMCELL; y++) {
		for (x = 0; x < XRES / EMCELL; x++) {
			if (!sim->emfield->electric[sim->emfield->XY(x, y)])
				continue;

			strength = sim->emfield->electric[sim->emfield->XY(x, y)];

			// Slow is green, speedup is magenta
			if (strength < 0) {
				r = 182, g = 39, b = 104; // Magenta
			} else {
				r = 73, g = 216, b = 151; // Green
			}

			strength = strength < 0.0f ?
				clamp_flt(-strength, 0.0f, 512.0f) :
				clamp_flt(strength, 0.0f, 512.0f);

			for (j = 0; j < EMCELL; j++) // Draws the colors
				for (i = 0; i < EMCELL; i++) {
					// if (!sim->pmap[y * EMCELL + j][x * EMCELL + i]) {
						float m = 0.5f + 0.5f * (1 - (abs(EMCELL / 2 - j) + abs(EMCELL / 2 - i)) / (float)EMCELL);
						int s = (int)abs(m * strength * 0.9f);
						if (s > 255) s = 255;
						addpixel(x * EMCELL + i, y * EMCELL + j, r, g, b, s);
					// }
				}
		}
	}
}

void Renderer::draw_stress_field() {
	if (!stressFieldEnabled || !sim->stressField->enabled)
		return;
	
	for (int y = 0; y < YRES; y++)
	for (int x = 0; x < XRES; x++) {
		if (!sim->stressField->stress_map[y][x])
			continue;
		
		const float max_stress = sim->stressField->max_stress;
		if (sim->stressField->stress_map[y][x] < max_stress / 2) { // Green to yellow
			drawrect(x, y, 1, 1,
				clamp_flt(sim->stressField->stress_map[y][x], 0.0f, max_stress / 2), 255,
				0, 200);
		}
		else { // Yellow to red
			drawrect(x, y, 1, 1, 
				255, 255 - clamp_flt(sim->stressField->stress_map[y][x] - max_stress / 2, 0.0f, max_stress / 2),
				0, 200);
		}
	}
}


int HeatToColour(float temp)
{
	constexpr float min_temp = MIN_TEMP;
	constexpr float max_temp = MAX_TEMP;
	auto color = Renderer::heatTableAt(int((temp - min_temp) / (max_temp - min_temp) * 1024));
	return PIXRGB((int)(PIXR(color)*0.7f), (int)(PIXG(color)*0.7f), (int)(PIXB(color)*0.7f));
}

void Renderer::draw_air()
{
	if(!sim->aheat_enable && (display_mode & DISPLAY_AIRH))
		return;
	if(!(display_mode & DISPLAY_AIR))
		return;
	int x, y, i, j;
	GridView<float> pv = sim->air->pv;
	GridView<float> hv = sim->air->hv;
	GridView<float> vx = sim->air->vx;
	GridView<float> vy = sim->air->vy;
	pixel c = 0;
	for (y=0; y<YRES/CELL; y++)
		for (x=0; x<XRES/CELL; x++)
		{
			if (display_mode & DISPLAY_AIRP)
			{
				if (pv[y][x] > 0.0f)
					c  = PIXRGB(clamp_flt(pv[y][x], 0.0f, 8.0f), 0, 0);//positive pressure is red!
				else
					c  = PIXRGB(0, 0, clamp_flt(-pv[y][x], 0.0f, 8.0f));//negative pressure is blue!
			}
			else if (display_mode & DISPLAY_AIRV)
			{
				c  = PIXRGB(clamp_flt(fabsf(vx[y][x]), 0.0f, 8.0f),//vx adds red
					clamp_flt(pv[y][x], 0.0f, 8.0f),//pressure adds green
					clamp_flt(fabsf(vy[y][x]), 0.0f, 8.0f));//vy adds blue
			}
			else if (display_mode & DISPLAY_AIRH)
			{
				c = HeatToColour(hv[y][x]);
				//c  = PIXRGB(clamp_flt(fabsf(vx[y][x]), 0.0f, 8.0f),//vx adds red
				//	clamp_flt(hv[y][x], 0.0f, 1600.0f),//heat adds green
				//	clamp_flt(fabsf(vy[y][x]), 0.0f, 8.0f));//vy adds blue
			}
			else if (display_mode & DISPLAY_AIRC)
			{
				int r;
				int g;
				int b;
				// velocity adds grey
				r = clamp_flt(fabsf(vx[y][x]), 0.0f, 24.0f) + clamp_flt(fabsf(vy[y][x]), 0.0f, 20.0f);
				g = clamp_flt(fabsf(vx[y][x]), 0.0f, 20.0f) + clamp_flt(fabsf(vy[y][x]), 0.0f, 24.0f);
				b = clamp_flt(fabsf(vx[y][x]), 0.0f, 24.0f) + clamp_flt(fabsf(vy[y][x]), 0.0f, 20.0f);
				if (pv[y][x] > 0.0f)
				{
					r += clamp_flt(pv[y][x], 0.0f, 16.0f);//pressure adds red!
					if (r>255)
						r=255;
					if (g>255)
						g=255;
					if (b>255)
						b=255;
					c  = PIXRGB(r, g, b);
				}
				else
				{
					b += clamp_flt(-pv[y][x], 0.0f, 16.0f);//pressure adds blue!
					if (r>255)
						r=255;
					if (g>255)
						g=255;
					if (b>255)
						b=255;
					c  = PIXRGB(r, g, b);
				}
			}
			if (findingElement)
				c = PIXRGB(PIXR(c)/10,PIXG(c)/10,PIXB(c)/10);
			for (j=0; j<CELL; j++)//draws the colors
				for (i=0; i<CELL; i++)
					vid[(x*CELL+i) + (y*CELL+j)*(VIDXRES)] = c;
		}
}

void Renderer::draw_grav_zones()
{
	if(!gravityZonesEnabled)
		return;

	int x, y, i, j;
	for (y=0; y<YRES/CELL; y++)
	{
		for (x=0; x<XRES/CELL; x++)
		{
			if(sim->grav->gravmask[y*(XRES/CELL)+x])
			{
				for (j=0; j<CELL; j++)//draws the colors
					for (i=0; i<CELL; i++)
						if(i == j)
							blendpixel(x*CELL+i, y*CELL+j, 255, 200, 0, 120);
						else
							blendpixel(x*CELL+i, y*CELL+j, 32, 32, 32, 120);
			}
		}
	}
}

void Renderer::drawblob(int x, int y, unsigned char cr, unsigned char cg, unsigned char cb)
{
	blendpixel(x+1, y, cr, cg, cb, 112);
	blendpixel(x-1, y, cr, cg, cb, 112);
	blendpixel(x, y+1, cr, cg, cb, 112);
	blendpixel(x, y-1, cr, cg, cb, 112);

	blendpixel(x+1, y-1, cr, cg, cb, 64);
	blendpixel(x-1, y-1, cr, cg, cb, 64);
	blendpixel(x+1, y+1, cr, cg, cb, 64);
	blendpixel(x-1, y+1, cr, cg, cb, 64);
}

pixel Renderer::GetPixel(int x, int y)
{
	if (x<0 || y<0 || x>=VIDXRES || y>=VIDYRES)
		return 0;
	return vid[(y*VIDXRES)+x];
}

std::vector<pixel> Renderer::flameTable;
std::vector<pixel> Renderer::plasmaTable;
std::vector<pixel> Renderer::heatTable;
std::vector<pixel> Renderer::clfmTable;
std::vector<pixel> Renderer::firwTable;
static bool tablesPopulated = false;
static std::mutex tablesPopulatedMx;
void Renderer::PopulateTables()
{
	std::lock_guard g(tablesPopulatedMx);
	if (!tablesPopulated)
	{
		tablesPopulated = true;
		flameTable = Graphics::Gradient({
			{ 0x000000, 0.00f },
			{ 0x60300F, 0.50f },
			{ 0xDFBF6F, 0.90f },
			{ 0xAF9F0F, 1.00f },
		}, 200);
		plasmaTable = Graphics::Gradient({
			{ 0x000000, 0.00f },
			{ 0x301040, 0.25f },
			{ 0x301060, 0.50f },
			{ 0xAFFFFF, 0.90f },
			{ 0xAFFFFF, 1.00f },
		}, 200);
		heatTable = Graphics::Gradient({
			{ 0x2B00FF, 0.00f },
			{ 0x003CFF, 0.01f },
			{ 0x00C0FF, 0.05f },
			{ 0x00FFEB, 0.08f },
			{ 0x00FF14, 0.19f },
			{ 0x4BFF00, 0.25f },
			{ 0xC8FF00, 0.37f },
			{ 0xFFDC00, 0.45f },
			{ 0xFF0000, 0.71f },
			{ 0xFF00DC, 1.00f },
		}, 1024);
		clfmTable = Graphics::Gradient({
			{ 0x000000, 0.00f },
			{ 0x0A0917, 0.10f },
			{ 0x19163C, 0.20f },
			{ 0x28285E, 0.30f },
			{ 0x343E77, 0.40f },
			{ 0x49769A, 0.60f },
			{ 0x57A0B4, 0.80f },
			{ 0x5EC4C6, 1.00f },
		}, 200);
		firwTable = Graphics::Gradient({
			{ 0xFF00FF, 0.00f },
			{ 0x0000FF, 0.20f },
			{ 0x00FFFF, 0.40f },
			{ 0x00FF00, 0.60f },
			{ 0xFFFF00, 0.80f },
			{ 0xFF0000, 1.00f },
		}, 200);
	}
}

Renderer::Renderer(Graphics * g, Simulation * sim):
	sim(NULL),
	g(NULL),
	render_mode(0),
	colour_mode(0),
	display_mode(0),
	gravityZonesEnabled(false),
	gravityFieldEnabled(false),
	timeDilationFieldEnabled(false),
	magneticFieldEnabled(false),
	electricFieldEnabled(false),
	stressFieldEnabled(false),
	decorations_enable(1),
	blackDecorations(false),
	debugLines(false),
	sampleColor(0xFFFFFFFF),
	findingElement(0),
    foundElements(0),
	mousePos(0, 0),
	zoomWindowPosition(0, 0),
	zoomScopePosition(0, 0),
	zoomScopeSize(32),
	zoomEnabled(false),
	ZFACTOR(8),
	gridSize(0)
{
	PopulateTables();

	this->g = g;
	this->sim = sim;
	this->sim->ren = this;
	vid = g->vid;
	persistentVid = new pixel[VIDXRES*YRES];
	warpVid = new pixel[VIDXRES*VIDYRES];

	fire_r.Resize(XRES/CELL, YRES/CELL);
	fire_g.Resize(XRES/CELL, YRES/CELL);
	fire_b.Resize(XRES/CELL, YRES/CELL);

	//Set defauly display modes
	ResetModes();

	//Render mode presets. Possibly load from config in future?
	renderModePresets.push_back({
		"Alternative Velocity Display",
		{ RENDER_EFFE, RENDER_BASC },
		{ DISPLAY_AIRC },
		0
	});
	renderModePresets.push_back({
		"Velocity Display",
		{ RENDER_EFFE, RENDER_BASC },
		{ DISPLAY_AIRV },
		0
	});
	renderModePresets.push_back({
		"Pressure Display",
		{ RENDER_EFFE, RENDER_BASC },
		{ DISPLAY_AIRP },
		0
	});
	renderModePresets.push_back({
		"Persistent Display",
		{ RENDER_EFFE, RENDER_BASC },
		{ DISPLAY_PERS },
		0
	});
	renderModePresets.push_back({
		"Fire Display",
		{ RENDER_FIRE, RENDER_SPRK, RENDER_EFFE, RENDER_BASC },
		{ },
		0
	});
	renderModePresets.push_back({
		"Blob Display",
		{ RENDER_FIRE, RENDER_SPRK, RENDER_EFFE, RENDER_BLOB },
		{ },
		0
	});
	renderModePresets.push_back({
		"Heat Display",
		{ RENDER_BASC },
		{ DISPLAY_AIRH },
		COLOUR_HEAT
	});
	renderModePresets.push_back({
		"Fancy Display",
		{ RENDER_FIRE, RENDER_SPRK, RENDER_GLOW, RENDER_BLUR, RENDER_EFFE, RENDER_BASC },
		{ DISPLAY_WARP },
		0
	});
	renderModePresets.push_back({
		"Nothing Display",
		{ RENDER_BASC },
		{ },
		0
	});
	renderModePresets.push_back({
		"Heat Gradient Display",
		{ RENDER_BASC },
		{ },
		COLOUR_GRAD
	});
	renderModePresets.push_back({
		"Life Gradient Display",
		{ RENDER_BASC },
		{ },
		COLOUR_LIFE
	});

	//Prepare the graphics cache
	graphicscache = new gcache_item[PT_NUM];
	std::fill(&graphicscache[0], &graphicscache[0] + PT_NUM, gcache_item());

	prepare_alpha(CELL, 1.0f);
}

void Renderer::CompileRenderMode()
{
	int old_render_mode = render_mode;
	render_mode = 0;
	for (size_t i = 0; i < render_modes.size(); i++)
		render_mode |= render_modes[i];

	//If firemode is removed, clear the fire display
	if(!(render_mode & FIREMODE) && (old_render_mode & FIREMODE))
	{
		ClearAccumulation();
	}
}

void Renderer::ClearAccumulation()
{
	std::fill(&fire_r[0][0], &fire_r[0][0] + (YRES/CELL)*(XRES/CELL), 0);
	std::fill(&fire_g[0][0], &fire_g[0][0] + (YRES/CELL)*(XRES/CELL), 0);
	std::fill(&fire_b[0][0], &fire_b[0][0] + (YRES/CELL)*(XRES/CELL), 0);
	std::fill(persistentVid, persistentVid+(VIDXRES*YRES), 0);
}

void Renderer::AddRenderMode(unsigned int mode)
{
	for (size_t i = 0; i < render_modes.size(); i++)
	{
		if(render_modes[i] == mode)
		{
			return;
		}
	}
	render_modes.push_back(mode);
	CompileRenderMode();
}

void Renderer::RemoveRenderMode(unsigned int mode)
{
	for (size_t i = 0; i < render_modes.size(); i++)
	{
		if(render_modes[i] == mode)
		{
			render_modes.erase(render_modes.begin() + i);
			i = 0;
		}
	}
	CompileRenderMode();
}

void Renderer::SetRenderMode(std::vector<unsigned int> render)
{
	render_modes = render;
	CompileRenderMode();
}

std::vector<unsigned int> Renderer::GetRenderMode()
{
	return render_modes;
}

void Renderer::CompileDisplayMode()
{
	int old_display_mode = display_mode;
	display_mode = 0;
	for (size_t i = 0; i < display_modes.size(); i++)
		display_mode |= display_modes[i];
	if (!(display_mode & DISPLAY_PERS) && (old_display_mode & DISPLAY_PERS))
	{
		ClearAccumulation();
	}
}

void Renderer::AddDisplayMode(unsigned int mode)
{
	for (size_t i = 0; i < display_modes.size(); i++)
	{
		if (display_modes[i] == mode)
		{
			return;
		}
		if (display_modes[i] & DISPLAY_AIR)
		{
			display_modes.erase(display_modes.begin()+i);
		}
	}
	display_modes.push_back(mode);
	CompileDisplayMode();
}

void Renderer::RemoveDisplayMode(unsigned int mode)
{
	for (size_t i = 0; i < display_modes.size(); i++)
	{
		if (display_modes[i] == mode)
		{
			display_modes.erase(display_modes.begin() + i);
			i = 0;
		}
	}
	CompileDisplayMode();
}

void Renderer::SetDisplayMode(std::vector<unsigned int> display)
{
	display_modes = display;
	CompileDisplayMode();
}

std::vector<unsigned int> Renderer::GetDisplayMode()
{
	return display_modes;
}

void Renderer::SetColourMode(unsigned int mode)
{
	colour_mode = mode;
}

unsigned int Renderer::GetColourMode()
{
	return colour_mode;
}

void Renderer::ResetModes()
{
	SetRenderMode({ RENDER_BASC, RENDER_FIRE, RENDER_SPRK, RENDER_EFFE });
	SetDisplayMode({ });
	SetColourMode(COLOUR_DEFAULT);
}

// A small world (SIMSCALE > 1) is drawn at its own size in the top left; this enlarges it in place to fill the
// simulation area on screen, each pixel a SIMSCALE x SIMSCALE square. Last row and column first, so nothing is
// overwritten before it is read (row y reads row y / SIMSCALE <= y).
void Renderer::ScaleToScreen()
{
	if (SIMSCALE == 1)
		return;
	for (int y = SCREENH - 1; y >= 0; y--)
	{
		const pixel *src = vid + (y / SIMSCALE) * VIDXRES;
		pixel *dst = vid + y * VIDXRES;
		for (int x = SCREENW - 1; x >= 0; x--)
			dst[x] = src[x / SIMSCALE];
	}
}

void Renderer::KeepSimFrame()
{
	if (!keepSimFrame)
		return;
	simFrame.resize(size_t(SCREENW) * SCREENH);
	for (int y = 0; y < SCREENH; y++)
		std::copy(vid + y * VIDXRES, vid + y * VIDXRES + SCREENW, simFrame.begin() + size_t(y) * SCREENW);
}

VideoBuffer Renderer::DumpFrame()
{
	VideoBuffer newBuffer(XRES, YRES);
	for(int y = 0; y < YRES; y++)
	{
		std::copy(vid+(y*WINDOWW), vid+(y*WINDOWW)+XRES, newBuffer.Buffer+(y*XRES));
	}
	return newBuffer;
}

Renderer::~Renderer()
{
	delete[] persistentVid;
	delete[] warpVid;
	delete[] graphicscache;
}

#define PIXELMETHODS_CLASS Renderer

#include "RasterDrawMethods.inl"

#undef PIXELMETHODS_CLASS

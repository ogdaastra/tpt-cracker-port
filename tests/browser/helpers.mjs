// Helpers for driving the real game through its own UI: mouse and keyboard on the canvas, and
// the game's Lua for reading game state back.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect } from '@playwright/test';
import { pageClock } from './clock.mjs';

export const GAME_W = 646; // WINDOWW = XRES + BARSIZE + EXTRABARSIZE
export const GAME_H = 424; // WINDOWH = YRES + MENUSIZE
export const DATA_DIR = '/libsdl/The Powder Toy';
// Page to open relative to the base URL; index.html when testing a file:// copy of the site.
export const START = process.env.TPT_START_PATH || './';
export const ARTIFACTS = path.resolve(path.dirname(fileURLToPath(import.meta.url)), process.env.TPT_ARTIFACT_DIR || '../../artifacts/browser');
fs.mkdirSync(ARTIFACTS, { recursive: true });

// Console messages that are understood and harmless; anything else at error level fails the load test.
export const EXPLAINED_MESSAGES = [
	// SDL's WebGL renderer sets the swap interval through emscripten_set_main_loop_timing, which only
	// applies to emscripten_set_main_loop; the game runs its own loop (JSPI), so this is a no-op.
	/emscripten_set_main_loop_timing: Cannot set timing mode for main loop since a main loop does not exist/,
	// Printed by the multiplayer script: no raw TCP in browsers.
	/TPTMP v[\d.]+: Cannot load: no TCP socket support in this build/,
	// Chromium/SwiftShader driver notes when the test reads back the WebGL canvas for screenshots.
	/GL Driver Message .*GPU stall due to ReadPixels/,
];

export function isExplained(text) {
	return EXPLAINED_MESSAGES.some((re) => re.test(text));
}

// Attach collectors before navigation. Returns arrays that keep filling while the page lives.
export function collect(page, { expectedFailure = null } = {}) {
	const out = { console: [], pageErrors: [], failedRequests: [], badResponses: [], requests: [] };
	page.on('console', (m) => out.console.push({ type: m.type(), text: m.text() }));
	page.on('pageerror', (e) => out.pageErrors.push(String(e && e.stack || e)));
	page.on('requestfailed', (r) => {
		const failure = `${r.url()} ${r.failure() && r.failure().errorText}`;
		if (!expectedFailure || !expectedFailure.test(failure)) out.failedRequests.push(failure);
	});
	page.on('response', (r) => {
		out.requests.push({ url: r.url(), status: r.status(), type: r.headers()['content-type'] || '' });
		if (r.status() >= 400) out.badResponses.push(`${r.status()} ${r.url()}`);
	});
	return out;
}

const clocked = new WeakSet();
export async function openGame(page, { dismissIntro = true, query = '' } = {}) {
	if (!clocked.has(page)) {
		clocked.add(page);
		await page.addInitScript(pageClock);
	}
	// query: extra address parameters, e.g. 'world=308x192x2' (World size)
	await page.goto(query ? `${START}${START.includes('?') ? '&' : '?'}${query}` : START);
	// 'running' is set when the game has presented its first frame (SDL input listeners exist by then)
	await page.waitForFunction(() => window.tptPage && ((window.tptPage.state === 'running' && window.tptPage.module) || window.tptPage.state === 'failed'), null, { timeout: 60_000 });
	const state = await page.evaluate(() => window.tptPage.state);
	if (state !== 'running') {
		const failure = await page.evaluate(() => window.tptPage.failure);
		throw new Error('game failed to start: ' + JSON.stringify(failure));
	}
	await waitFrames(page, 30);
	if (dismissIntro) {
		await page.keyboard.press('Shift'); // "Press any key" intro of the mod
		await waitFrames(page, 60); // the intro text fades out over 50 frames
	}
}

// Lets ms pass in the game and the page without sleeping through them (clock.mjs). For waits on the game's frames
// and the page's timers; use page.waitForTimeout for what happens outside them (IndexedDB, audio, video).
export async function waitGame(page, ms) {
	if (!await page.evaluate((t) => window.tptSkip && window.tptSkip(t).then(() => true), ms)) await page.waitForTimeout(ms + 50);
}

// The game runs at its 60 fps cap. One frame more, because the first may already be under way.
export async function waitFrames(page, n) {
	await waitGame(page, Math.ceil((n + 1) * 1000 / 60));
}

// Emscripten measures the mouse in whole CSS pixels from the canvas edge rounded down
// (targetX = clientX - (rect.left | 0)), then SDL scales that by game size / CSS size. Aim at a whole CSS
// pixel measured the same way, checked to land in the wanted game pixel: aiming at the pixel's centre on a
// canvas at a fractional position (73.797 px with CI's fonts) tipped clicks into the next pixel.
function aim(n, edge, size, gameSize) {
	const toGame = (t) => Math.trunc(t * gameSize / size);
	const want = Math.floor(n);
	let t = Math.round((want + 0.5) * size / gameSize);
	if (toGame(t) > want) t--;
	else if (toGame(t) < want) t++;
	return Math.trunc(edge) + t;
}

// The centre of simulation pixel (x, y) on the page in any world size: the world is drawn at its pixel size
// (window.tptPage.world.scale) from the canvas's top left, so it is screen pixel x * scale + scale / 2.
export async function worldPoint(page, x, y) {
	const box = await page.locator('#canvas').boundingBox();
	const { scale, cw, ch } = await page.evaluate(() => ({ scale: window.tptPage.world.scale, cw: document.querySelector('#canvas').width, ch: document.querySelector('#canvas').height }));
	const half = Math.floor(scale / 2);
	return { x: aim(x * scale + half, box.x, box.width, cw), y: aim(y * scale + half, box.y, box.height, ch) };
}

// Canvas pixel (x, y) on the page, for any canvas size (gamePoint assumes the classic 646x424)
export async function screenPoint(page, x, y) {
	const box = await page.locator('#canvas').boundingBox();
	const [cw, ch] = await page.evaluate(() => [document.querySelector('#canvas').width, document.querySelector('#canvas').height]);
	return { x: aim(x, box.x, box.width, cw), y: aim(y, box.y, box.height, ch) };
}

export async function gamePoint(page, x, y) {
	const box = await page.locator('#canvas').boundingBox();
	return { x: aim(x, box.x, box.width, GAME_W), y: aim(y, box.y, box.height, GAME_H) };
}

export async function click(page, x, y, button = 'left') {
	const p = await gamePoint(page, x, y);
	await page.mouse.move(p.x, p.y);
	await waitFrames(page, 2);
	await page.mouse.down({ button });
	await waitFrames(page, 3);
	await page.mouse.up({ button });
	await waitFrames(page, 3);
}

export async function drag(page, points, button = 'left') {
	let p = await gamePoint(page, points[0][0], points[0][1]);
	await page.mouse.move(p.x, p.y);
	await waitFrames(page, 2);
	await page.mouse.down({ button });
	for (const [x, y] of points.slice(1)) {
		p = await gamePoint(page, x, y);
		await page.mouse.move(p.x, p.y, { steps: 4 });
		await waitFrames(page, 1);
	}
	await page.mouse.up({ button });
	await waitFrames(page, 3);
}

// Types a line into the in-game Lua console. The console's input box only accepts characters while the line still fits its pixel width
// (src/gui/interface/Textbox.cpp), so every typed line must stay short.
const MAX_CONSOLE_LINE = 90;

export async function consoleRun(page, line) {
	if (line.length > MAX_CONSOLE_LINE) throw new Error(`console line too long (${line.length}): ${line}`);
	await page.keyboard.press('Backquote');
	await waitFrames(page, 8);
	await page.keyboard.type(line, { delay: 0 });
	await page.keyboard.press('Enter');
	await waitFrames(page, 4);
	await page.keyboard.press('Escape'); // close the console
	await waitFrames(page, 6);
}

async function readFsText(page, file) {
	return page.evaluate((f) => {
		try {
			return new TextDecoder().decode(window.tptPage.module.FS.readFile(f));
		} catch (e) {
			return null;
		}
	}, file);
}

// Runs Lua in the game loop (tpt_lua_command) and returns what the chunk returns as a string; Lua errors are thrown
// with their message. The code goes through a file, so it can be long and hold any characters.
let luaRuns = 0;
export async function luaFile(page, code, timeoutMs = 20_000) {
	const n = ++luaRuns;
	const src = `/tmp/lf${n}.lua`, out = `/tmp/lf${n}.out`;
	const wrapped = `local ok, r = pcall(function()\n${code}\nend)\n` +
		`local f = io.open("${out}", "w") f:write((ok and "OK " or "ERR ") .. tostring(r)) f:close()\n`;
	await page.evaluate(([p, c]) => {
		const m = window.tptPage.module;
		m.FS.writeFile(p, c);
		m.ccall('tpt_lua_command', null, ['string'], [`dofile("${p}")`]);
	}, [src, wrapped]);
	let result = null;
	const deadline = Date.now() + timeoutMs;
	while (Date.now() < deadline) {
		result = await readFsText(page, out);
		if (result) break;
		await page.waitForTimeout(5);
	}
	if (!result) throw new Error(`Lua produced no result: ${code}`);
	if (!result.startsWith('OK ')) throw new Error(`Lua error in ${code}: ${result}`);
	return result.slice(3);
}

// The value of a Lua expression as a string.
export const lua = (page, expression) => luaFile(page, `return ${expression}`);

// Pixel statistics of the canvas as composited on screen (works for the WebGL canvas).
export async function canvasStats(page) {
	const png = await page.locator('#canvas').screenshot();
	return page.evaluate(async (b64) => {
		const blob = await (await fetch('data:image/png;base64,' + b64)).blob();
		const bmp = await createImageBitmap(blob);
		const c = new OffscreenCanvas(bmp.width, bmp.height);
		const ctx = c.getContext('2d');
		ctx.drawImage(bmp, 0, 0);
		const d = ctx.getImageData(0, 0, bmp.width, bmp.height).data;
		let lit = 0;
		let hash = 0;
		for (let i = 0; i < d.length; i += 4) {
			const v = d[i] + d[i + 1] + d[i + 2];
			if (v > 30) lit++;
			hash = (hash * 31 + v) | 0;
		}
		return { width: bmp.width, height: bmp.height, lit, total: d.length / 4, hash };
	}, png.toString('base64'));
}

export async function saveScreenshot(page, name) {
	const file = path.join(ARTIFACTS, `${name}.png`);
	// Chromium can't capture a page it hasn't drawn yet ("Unable to capture screenshot", seen once in CI right
	// after a page showed its failure message): wait for two drawn frames, and give it one more try. The
	// screenshot is a record for people, not something a test checks.
	await page.evaluate(() => new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve))));
	try {
		await page.screenshot({ path: file });
	} catch (e) {
		if (!String(e).includes('Unable to capture screenshot')) throw e;
		await page.waitForTimeout(250);
		await page.screenshot({ path: file });
	}
	return file;
}

// Called after each test (afterEach, not afterAll: Playwright keeps the tests of a file with an afterAll hook together
// in a few workers). The tests of one spec file run in several workers, so results are added to what is there.
export function writeArtifact(name, data) {
	const file = path.join(ARTIFACTS, name);
	const lock = `${file}.lock`;
	const giveUp = Date.now() + 2000; // left behind by a killed run
	for (;;) {
		try {
			fs.mkdirSync(lock);
			break;
		} catch (e) {
			if (e.code !== 'EEXIST') throw e;
			if (Date.now() > giveUp) break;
			Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 5);
		}
	}
	try {
		if (typeof data !== 'string' && fs.existsSync(file) && fs.statSync(file).mtimeMs > Number(process.env.TPT_RUN_STARTED)) {
			const merge = (a, b) => (a && b && typeof a === 'object' && typeof b === 'object' && !Array.isArray(b)
				? Object.fromEntries([...new Set([...Object.keys(a), ...Object.keys(b)])].map((k) => [k, k in b ? merge(a[k], b[k]) : a[k]])) : b);
			data = merge(JSON.parse(fs.readFileSync(file, 'utf8')), data);
		}
		fs.writeFileSync(file, typeof data === 'string' ? data : JSON.stringify(data, null, 2));
	} finally {
		fs.rmSync(lock, { recursive: true, force: true });
	}
}

export async function expectNoUnexplainedErrors(log) {
	const errors = log.console.filter((m) => m.type === 'error' && !isExplained(m.text)).map((m) => m.text);
	expect.soft(log.pageErrors, 'uncaught page errors').toEqual([]);
	expect.soft(errors, 'unexplained console errors').toEqual([]);
	expect.soft(log.failedRequests, 'failed requests').toEqual([]);
	expect.soft(log.badResponses, 'HTTP error responses').toEqual([]);
}

// Lua that writes every particle's properties (floats with 9 significant digits, enough for an exact float32) and
// the air grids to path, one line each: comparing two of these tells whether two simulation states are the same
// (same as docs/handoff/tools/samecheck.mjs).
// In a coroutine without the game's hook: on a busy computer this takes over 3 seconds, and the hook would then stop
// it with the "Script not responding" question, which nobody answers.
export function particleStateLua(path) {
	return `
	local co = coroutine.create(function()
	local get, floor, format, concat = sim.partProperty, math.floor, string.format, table.concat
	local fields = {}
	for _, p in ipairs({ "type", "ctype", "life", "tmp", "tmp2", "x", "y", "vx", "vy", "temp", "flags", "dcolour" }) do
		fields[#fields + 1] = sim["FIELD_" .. p:upper()] or p
	end
	for _, extra in ipairs({ "tmp3", "tmp4", "pavg0", "pavg1" }) do
		if pcall(get, 0, extra) then fields[#fields + 1] = sim["FIELD_" .. extra:upper()] or extra end
	end
	local out, row, n = {}, {}, #fields
	for i in sim.parts() do
		for k = 1, n do
			local v = get(i, fields[k])
			row[k] = floor(v) == v and v < 1e14 and v > -1e14 and v or format("%.9g", v)
		end
		out[#out + 1] = i .. " " .. concat(row, " ", 1, n)
	end
	for y = 0, 95 do
		local row = { "air", y }
		for x = 0, 152 do
			row[#row + 1] = string.format("%.9g %.9g %.9g", sim.pressure(x, y), sim.velocityX(x, y), sim.velocityY(x, y))
		end
		out[#out + 1] = table.concat(row, " ")
	end
	local f = io.open("${path}", "w") f:write(table.concat(out, "\\n")) f:close()
	end)
	debug.sethook(co)
	assert(coroutine.resume(co))`;
}

export const loopLua = lua;

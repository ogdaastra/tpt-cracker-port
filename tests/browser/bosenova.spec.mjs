// The bosenova as a player does it: a room-warm EMGT with PSCN at its side, BOSE poured on top, and some time later
// one SPRK on the PSCN. Nearly all of the condensate has to go, not just what touches the magnet and the spark.
import { test, expect } from '@playwright/test';
import * as h from './helpers.mjs';

const results = {};
test.afterEach(() => h.writeArtifact('bosenova.json', results));

const SETUP = `
	sim.clearSim()
	sim.createBox(290, 150, 293, 193, elem.DEFAULT_PT_DMND)
	sim.createBox(337, 150, 340, 203, elem.DEFAULT_PT_DMND)
	sim.createBox(280, 204, 340, 206, elem.DEFAULT_PT_DMND)
	sim.createBox(294, 194, 336, 203, elem.DEFAULT_PT_MGNT)
	sim.createBox(280, 194, 293, 203, elem.DEFAULT_PT_PSCN)
	for x = 300, 330 do for y = 170, 185 do sim.partCreate(-1, x, y, elem.DEFAULT_PT_BOSE) end end
	return 0`;
const COUNT = `
	local bose, embers = 0, 0
	for i in sim.parts() do
		local t = sim.partProperty(i, "type")
		if t == elem.DEFAULT_PT_BOSE then bose = bose + 1 elseif t == elem.DEFAULT_PT_EMBR then embers = embers + 1 end
	end
	return bose .. "," .. embers`;
const count = async (page) => {
	const [bose, embers] = (await h.luaFile(page, COUNT)).split(',').map(Number);
	return { bose, embers };
};

for (const turbo of [0, 1]) {
	test(`bosenova: one spark sets off the whole condensate, seconds after pouring it on a warm magnet (turbo ${turbo})`, async ({ page }) => {
		await h.openGame(page);
		await page.evaluate((n) => window.tptPage.module.ccall('tpt_turbo', 'number', ['number'], [n]), turbo);
		await h.lua(page, 'tpt.set_pause(0) or 0');
		await h.luaFile(page, SETUP);
		await h.waitGame(page, 10_000);
		const before = await count(page);
		expect(before.bose, 'still a condensate after 10 s on the warm magnet').toBeGreaterThan(496 * 0.8);
		expect(before.bose, 'but it is warming up').toBeLessThan(496);
		expect(before.embers, 'nothing goes off by itself').toBe(0);

		await h.lua(page, 'sim.partCreate(-1, 285, 198, elem.DEFAULT_PT_SPRK)');
		let embers = 0, after;
		for (let k = 0; k < 15; k++) {
			await h.waitFrames(page, 4);
			after = await count(page);
			embers = Math.max(embers, after.embers);
		}
		results[`turbo${turbo}`] = { before, after, embers };
		expect(embers, 'glowing embers').toBeGreaterThan(20);
		expect(after.bose, 'nearly all of it burst').toBeLessThan(before.bose * 0.2);
	});
}

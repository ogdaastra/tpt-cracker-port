// The electromagnet (EMGT): what it pulls, pushes and heats, and that it doesn't melt itself on AC.
import { test, expect } from '@playwright/test';
import * as h from './helpers.mjs';

const results = {};
test.afterEach(() => h.writeArtifact('emgt.json', results));

// A bar of EMGT fed by a battery through the given conductors, metal powder 20 pixels below and a METL plate above
const build = (conductors) => `
	sim.clearSim()
	sim.gravityMode(1)
	for x = 300, 319 do
		for y = 200, 201 do sim.partCreate(-1, x, y, elem.DEFAULT_PT_MGNT) end
		sim.partCreate(-1, x, 220, elem.DEFAULT_PT_BRMT)
		sim.partCreate(-1, x, 180, elem.DEFAULT_PT_METL)
	end
	for n, t in ipairs({${conductors.map((c) => `elem.DEFAULT_PT_${c}`).join(', ')}}) do
		sim.partCreate(-1, 320, 199 + n, t)
		sim.partCreate(-1, 322, 199 + n, elem.DEFAULT_PT_BTRY)
	end
	return 0`;
const MEASURE = `
	local magnets, hottest, powder, powderY, plate = 0, 0, 0, 0, 0
	for i in sim.parts() do
		local t, temp = sim.partProperty(i, "type"), sim.partProperty(i, "temp")
		if t == elem.DEFAULT_PT_MGNT then magnets = magnets + 1 hottest = math.max(hottest, temp) end
		if t == elem.DEFAULT_PT_BRMT then powder = powder + 1 powderY = powderY + sim.partProperty(i, "y") end
		local x, y = sim.partPosition(i)
		if y < 190 then plate = math.max(plate, temp) end
	end
	return magnets .. "," .. hottest .. "," .. (powder > 0 and powderY / powder or -1) .. "," .. plate`;

async function measure(page, conductors, frames) {
	await h.luaFile(page, build(conductors));
	await h.waitFrames(page, frames);
	const [magnets, hottest, powderY, plate] = (await h.luaFile(page, MEASURE)).split(',').map(Number);
	return { magnets, hottest, powderY, plate };
}

test('EMGT pulls with PSCN, pushes with NSCN, and on both heats metal without melting', async ({ page }) => {
	test.setTimeout(120_000);
	const log = h.collect(page);
	await h.openGame(page);
	await h.lua(page, 'tpt.set_pause(0) or 0');
	// its reach grows by about a pixel in 5 frames
	const pulls = await measure(page, ['PSCN'], 120);
	const pushes = await measure(page, ['NSCN'], 120);
	const ac = await measure(page, ['PSCN', 'NSCN'], 240); // it used to be lava after about 85 frames
	Object.assign(results, { pulls, pushes, ac });
	expect(pulls.powderY, 'metal powder pulled up from 220').toBeLessThan(215);
	expect(pushes.powderY, 'metal powder pushed down from 220').toBeGreaterThan(225);
	expect(ac.magnets, 'EMGT left on AC').toBe(40);
	expect(ac.hottest, 'EMGT on AC gets hot').toBeGreaterThan(600);
	expect(ac.hottest, 'but no hotter than about 400C').toBeLessThan(690);
	expect(ac.plate, 'METL nearby heated and sparked').toBeGreaterThan(400);
	expect(log.pageErrors).toEqual([]);
});

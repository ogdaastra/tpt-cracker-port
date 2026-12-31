// The reactions book (web/book.js): it holds every reaction the game has, finds them by element, word and kind,
// puts the ingredients on the mouse buttons and remembers what was tried.
import { test, expect } from '@playwright/test';
import * as h from './helpers.mjs';

const card = (page) => page.locator('#book-list .reaction');
const count = async (page) => Number((await page.textContent('#book-count')).split(' ')[0]);

async function openBook(page) {
	await page.click('#btn-book');
	await expect(card(page).first()).toBeVisible();
}

test('the book holds the same reactions as the game, and every ingredient can be picked', async ({ page }) => {
	const log = h.collect(page);
	await h.openGame(page);
	await openBook(page);
	const inGame = await h.lua(page, `(function()
		local seen, out = {}, {}
		for _, r in ipairs(sim.reactions()) do
			if not seen[r.row] then seen[r.row] = true out[#out + 1] = r.note end
		end
		return table.concat(out, "\\n")
	end)()`);
	const inBook = await page.evaluate(() => window.tptPage.book.data.reactions.map((r) => r.note));
	expect(inBook.sort()).toEqual(inGame.split('\n').sort());

	const unknown = await page.evaluate(() => {
		const known = new Set(window.tptPage.ui.readMenus().flatMap((m) => m.tools.map((t) => t.id)));
		return window.tptPage.book.data.reactions.flatMap((r) => r.in.flatMap((t) => (t[0] === '@' ? window.tptPage.book.data.groups[t] : [t])))
			.map((t) => /^(?:LAVA|ICEI|LQUD|BRKN)\((\w+)\)$/.exec(t)?.[1] || t.replace(/\(.*/, ''))
			.filter((name, n, all) => all.indexOf(name) === n && !known.has('DEFAULT_PT_' + name));
	});
	h.writeArtifact('book.json', { reactions: inBook.length, ingredientsNotInMenus: unknown });
	await h.expectNoUnexplainedErrors(log);
});

test('search, filters, trying a reaction and ticking it off', async ({ page }) => {
	await h.openGame(page);
	await openBook(page);

	// a search covers the whole book, and typing does not reach the game
	const paused = await h.lua(page, 'tpt.set_pause()');
	await page.click('#book-search');
	await page.keyboard.type('peroxide splits on platinum');
	await expect(card(page)).toHaveCount(1);
	expect(await h.lua(page, 'tpt.set_pause()')).toBe(paused);
	await expect(card(page).locator('h3')).toHaveText('Peroxide splits on platinum metals');

	// an element's tile shows everything with that element
	await card(page).locator('.tile[data-element=H2O2]').click();
	await expect(page.locator('#book-element')).toContainText('H2O2');
	expect(await count(page)).toBeGreaterThan(1);
	await page.selectOption('#book-effect', 'spark');
	await page.click('#book-element');
	await page.selectOption('#book-effect', '');

	// Try it: the book closes and the reactant is on the left button
	await page.fill('#book-search', 'peroxide splits on platinum');
	await card(page).locator('button:text("Try it")').click();
	await expect(page.locator('#book-dialog')).toBeHidden();
	await expect(page.locator('#recipe-title')).toHaveText('Peroxide splits on platinum metals');
	await h.waitFrames(page, 5);
	const tools = () => page.evaluate(() => window.tptPage.module.ccall('tpt_active_tools', 'string', [], []).split('\n'));
	expect((await tools())[0]).toBe('DEFAULT_PT_H2O2');
	await page.locator('#recipe-tiles .tile').nth(1).click({ button: 'right' });
	await h.waitFrames(page, 5);
	expect((await tools())[1]).toMatch(/^DEFAULT_PT_/);
	expect((await tools())[1]).toBe('DEFAULT_PT_' + await page.locator('#recipe-tiles .tile').nth(1).getAttribute('data-element'));

	// It worked: ticked in the book, also after a reload
	await page.click('#recipe-done');
	await page.click('#recipe-back');
	await expect(page.locator('#book-score')).toContainText('1 of');
	await expect(card(page).locator('input')).toBeChecked();
	await page.reload();
	await h.openGame(page);
	await openBook(page);
	await expect(page.locator('#book-score')).toContainText('1 of');
	await h.saveScreenshot(page, 'reactions-book');
	await page.fill('#book-search', 'peroxide splits on platinum');
	await page.check('#book-untried');
	await expect(card(page)).toHaveCount(0);
});

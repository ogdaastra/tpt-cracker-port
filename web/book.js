// The reactions book: every reaction of the chemistry packs, to browse, search and try.
// Its data (reactions.js) is written from the packs by `chemgen.py book` whenever the site is assembled, so the
// book always holds what this build of the game does. The best ones are picked in packs/highlights.txt.
'use strict';

(() => {
	const $ = (id) => document.getElementById(id);
	const page = window.tptPage;
	const dialog = $('book-dialog');
	const list = $('book-list');
	const search = $('book-search');
	const bar = $('recipe-bar');
	const TRIED_KEY = 'tptBookTried';
	const PAGE = 40; // reactions added to the list at a time

	const PACKS = {
		inorganic: 'Metals and acids',
		organic: 'Carbon and life',
		nuclear: 'Nuclear and extreme',
		minerals: 'Rocks, air and light',
		core: 'Basics',
	};
	const makes = (r, ...kinds) => r.out.some((p) => kinds.includes(split(nameOf(p)).kind));
	const EFFECTS = {
		bang: ['Goes bang', (r) => Number(r.if.press) >= 5],
		fire: ['Burns', (r) => r.if.flame || makes(r, 'FIRE', 'PLSM')],
		light: ['Gives off light', (r) => makes(r, 'PHOT')],
		colour: ['Changes colour', (r) => r.if.tint || r.if.tint1 || r.if.tint2 || r.if.tint3],
		cold: ['Gets colder', (r) => Number(r.if.heat) < 0],
		spark: ['Needs a spark', (r) => r.if.spark],
		squeeze: ['Needs high pressure', (r) => r.if.P && Number(r.if.P.split('..')[0]) >= 5],
		radiation: ['Needs radiation', (r) => r.if.hit && r.if.hit !== 'PHOT' && r.if.hit !== 'UVRD'],
	};
	const STATES = { LAVA: 'molten', ICEI: 'frozen', LQUD: 'liquid', BRKN: 'broken' };
	const LIGHT = { uv: '#8a4dff', violet: '#a050ff', blue: '#4f7bff', green: '#35d04c', yellow: '#ffe14a', red: '#ff4a3d', any: '#ffffff' };

	const book = { chapter: 'best', shown: 0, matches: [], data: null, current: null };
	page.book = book;
	let elements = new Map(); // PT_ name -> { name, desc, color, id }
	let tried = new Set();
	try {
		tried = new Set(JSON.parse(page.ui.storageGet(TRIED_KEY)) || []);
	} catch (e) {
		// unreadable: start again
	}

	function el(tag, className, ...children) {
		const e = document.createElement(tag);
		if (className) {
			e.className = className;
		}
		e.append(...children);
		return e;
	}

	function button(text, className, onClick) {
		const b = el('button', className, text);
		b.type = 'button';
		b.addEventListener('click', onClick);
		return b;
	}

	// ---- reading the data

	const nameOf = (product) => (Array.isArray(product) ? product[0] : product);

	// 'LAVA(IRON)' -> { kind: 'LAVA', of: 'IRON' }
	function split(token) {
		const m = /^(\w+)(?:\((\w+)\))?$/.exec(token);
		return m ? { kind: m[1], of: m[2] || null } : { kind: token, of: null };
	}

	const members = (token) => (token[0] === '@' ? book.data.groups[token] || [] : [token]);

	function element(kind) {
		return elements.get(kind) || { name: kind, desc: '', color: '#777777', id: null };
	}

	// a short id that stays the same when other reactions come and go
	function keyOf(text) {
		let h = 5381;
		for (let i = 0; i < text.length; i++) {
			h = (h * 33 ^ text.charCodeAt(i)) >>> 0;
		}
		return h.toString(36);
	}

	function prepare(r, index) {
		const at = r.note.indexOf(': ');
		const title = at > 0 && at < 90 ? r.note.slice(0, at) : r.note;
		r.index = index;
		[r.best, r.place] = r.best || [];
		r.title = /^[a-z]{2}/.test(title) ? title[0].toUpperCase() + title.slice(1) : title;
		r.text = title === r.note ? '' : r.note.slice(at + 2);
		r.text = /^[a-z]{2}/.test(r.text) ? r.text[0].toUpperCase() + r.text.slice(1) : r.text;
		r.key = keyOf(`${r.in.join('+')}>${r.note}`);
		// every element it involves, by both its names
		const kinds = new Set();
		for (const token of [...r.in, ...r.out.map(nameOf), ...(r.if.cat || []).flat(), ...(r.if.hit ? [r.if.hit] : [])]) {
			for (const m of members(token)) {
				const { kind, of } = split(m);
				kinds.add(kind);
				if (of && kind !== 'PHOT') {
					kinds.add(of);
				}
			}
		}
		kinds.delete('none');
		r.kinds = kinds;
		r.names = new Set([...kinds].flatMap((k) => [k.toLowerCase(), element(k).name.toLowerCase()]));
		r.words = r.note.toLowerCase();
	}

	function load() {
		if (book.data) {
			return Promise.resolve();
		}
		return new Promise((resolve, reject) => {
			const script = document.createElement('script');
			script.src = 'reactions.js';
			script.onload = () => {
				script.remove();
				book.data = window.tptReactions;
				for (const menu of page.ui.readMenus()) {
					for (const tool of menu.tools) {
						if (tool.id.startsWith('DEFAULT_PT_')) {
							elements.set(tool.id.slice(11), { ...tool, menu: menu.name });
						}
					}
				}
				book.data.reactions.forEach(prepare);
				resolve();
			};
			script.onerror = () => {
				script.remove();
				reject(new Error('reactions.js did not load'));
			};
			document.head.append(script);
		});
	}

	// ---- element tiles, drawn like the buttons in the game's own menus

	function textOn(color) {
		const n = parseInt(color.slice(1), 16);
		return (n >> 16 & 255) * 0.299 + (n >> 8 & 255) * 0.587 + (n & 255) * 0.114 > 130 ? '#000' : '#fff';
	}

	function tile(token, { tint = null, note = '', count = 1, chance = 100, onClick = null } = {}) {
		const all = members(token);
		const { kind, of } = split(all[0] || token);
		const shown = STATES[kind] && of ? of : kind;
		const info = element(shown);
		let label = info.name;
		let color = tint || info.color;
		let state = STATES[kind] && of ? STATES[kind] : '';
		let title = `${info.name}: ${info.desc}${info.menu ? `\nIn the menu ${info.menu}` : ''}`;
		if (kind === 'PHOT') {
			label = of && of !== 'any' ? `${of} light` : 'light';
			color = LIGHT[of || 'any'];
		} else if (of && !state) {
			label = `${info.name} (${element(of).name})`;
		}
		if (all.length > 1) {
			state = '';
			label = `${info.name} +${all.length - 1}`;
			title = 'Any of ' + all.map((m) => {
				const s = split(m);
				return (STATES[s.kind] && s.of ? `${STATES[s.kind]} ${element(s.of).name}` : element(s.kind).name);
			}).join(', ');
		}
		const b = button('', 'tile', () => (onClick ? onClick(shown) : showElement(shown)));
		const face = el('span', 'tile-face', ...(state ? [el('i', '', state), ' '] : []), label);
		face.style.background = color;
		face.style.color = textOn(color);
		b.append(face);
		const under = [count > 1 ? `×${count}` : '', chance < 100 ? `${chance}%` : '', note].filter(Boolean).join(' ');
		if (under) {
			b.append(el('small', '', under));
		}
		b.title = title;
		b.dataset.element = shown;
		return b;
	}

	const plus = (text) => el('span', 'formula-sign', text);

	function formula(r) {
		const row = el('div', 'formula');
		r.in.forEach((token, n) => row.append(...(n ? [plus('+')] : []), tile(token)));
		if (r.if.hit) {
			row.append(plus('+'), tile(r.if.hit));
		} else if (r.if.light) {
			row.append(plus('+'), tile(`PHOT(${r.if.light.split('|')[0]})`));
		}
		row.append(plus('→'));
		const stays = (token, n) => n < r.in.length && r.in[n] === token;
		const changed = r.out.some((p, n) => nameOf(p) !== 'none' && !stays(nameOf(p), n));
		let any = false;
		r.out.forEach((product, n) => {
			const [token, chance = 100, count = 1] = Array.isArray(product) ? product : [product];
			if (token === 'none') {
				return;
			}
			const same = stays(token, n);
			const t = tile(token, { chance, count, tint: r.if[`tint${n + 1}`] || (!same || !changed ? r.if.tint : null) || null });
			t.classList.toggle('stays', same && !r.if[`tint${n + 1}`] && changed);
			row.append(...(any ? [plus('+')] : []), t);
			any = true;
		});
		if (!any) {
			row.append(el('span', 'hint', 'nothing left'));
		}
		return row;
	}

	// ---- conditions in plain words

	function range(text, format, above, below) {
		const [lo, hi] = text.split('..');
		return lo && hi ? `${format(lo)} to ${format(hi)}` : lo ? `${above} ${format(lo)}` : `${below} ${format(hi)}`;
	}

	const degrees = (text) => (text ? parseFloat(text) - (text.endsWith('K') ? 273.15 : 0) : null);
	const celsius = (text) => `${Math.round(degrees(text))} °C`;

	// parts of "Needs …": [text, tokens, text after them]
	function needs(r) {
		const c = r.if;
		const parts = [];
		if (c.T) {
			parts.push([range(c.T, celsius, degrees(c.T.split('..')[0]) > 60 ? 'heat above' : 'temperatures above', 'temperatures below')]);
		}
		if (c.P) {
			parts.push([range(c.P, (p) => p, 'pressure above', 'pressure below')]);
		}
		if (c.spark) {
			parts.push(['a spark']);
		}
		if (c.hit && c.v) { // the particle itself is in the formula
			parts.push(['', [c.hit], c.v ? ` ${c.v.startsWith('..') || c.v.endsWith('..') ? '' : 'at speed '}${range(c.v, (v) => v, 'faster than', 'slower than')}` : '']);
		}
		if (c.light) {
			parts.push([c.light === 'any' ? 'any light' : `${c.light.split('|').join(' or ').replace('uv', 'ultraviolet')} light`]);
		}
		for (const cat of c.cat || []) {
			parts.push(['contact with ', cat]);
		}
		return parts;
	}

	function needsLine(r) {
		const p = el('p', 'needs');
		const parts = needs(r);
		parts.forEach(([text, tokens, after = ''], n) => {
			p.append(n ? ', ' : 'Needs ', text);
			if (tokens) {
				tokens.forEach((t, i) => p.append(...(i ? [' or '] : []), tile(t)));
			}
			p.append(after);
		});
		const rate = parseFloat(r.if.rate || '5%') * (String(r.if.rate || '%').endsWith('%') ? 1 : 100);
		if (rate < 0.5) {
			p.append(`${parts.length ? '. ' : ''}Slow: give it time.`);
		}
		return p;
	}

	// ---- the list

	function save() {
		page.ui.storageSet(TRIED_KEY, JSON.stringify([...tried]));
	}

	function setTried(r, on) {
		tried[on ? 'add' : 'delete'](r.key);
		save();
		renderChapters();
	}

	function card(r) {
		const li = el('li', 'reaction');
		li.dataset.key = r.key;
		const box = el('input');
		box.type = 'checkbox';
		box.checked = tried.has(r.key);
		box.addEventListener('change', () => {
			setTried(r, box.checked);
			li.classList.toggle('tried', box.checked);
		});
		li.classList.toggle('tried', box.checked);
		li.append(
			el('h3', '', r.title),
			formula(r),
			needsLine(r),
			...(r.text ? [el('p', 'reaction-text', r.text)] : []),
			el('div', 'reaction-actions', button('Try it', 'primary', () => tryIt(r)), el('label', '', box, ' Tried')),
		);
		return li;
	}

	function matching() {
		const words = search.value.trim().toLowerCase().split(/\s+/).filter(Boolean);
		const effect = EFFECTS[$('book-effect').value];
		const untried = $('book-untried').checked;
		const searching = words.length > 0 || book.element;
		const found = book.data.reactions.filter((r) => {
			// a search looks through the whole book, whatever the chapter
			if (!searching && (book.chapter === 'best' ? r.best === undefined : book.chapter[0] === '#'
				? r.best !== Number(book.chapter.slice(1)) : r.pack !== book.chapter)) {
				return false;
			}
			return (!book.element || r.kinds.has(book.element)) && (!effect || effect[1](r)) && (!untried || !tried.has(r.key)) &&
				words.every((w) => r.names.has(w) || r.words.includes(w));
		});
		if (words.length) {
			// elements called exactly this first, then titles, then the rest
			const rank = (r) => (words.every((w) => r.names.has(w)) ? 0 : words.every((w) => r.title.toLowerCase().includes(w)) ? 1 : 2);
			found.sort((a, b) => rank(a) - rank(b) || (a.best === undefined) - (b.best === undefined) || a.index - b.index);
		} else if (!searching && r0(book.chapter)) {
			found.sort((a, b) => a.place - b.place);
		} else {
			found.sort((a, b) => (a.best === undefined) - (b.best === undefined) || a.index - b.index);
		}
		return found;
	}
	const r0 = (chapter) => chapter === 'best' || chapter[0] === '#';

	function more() {
		const next = book.matches.slice(book.shown, book.shown + PAGE);
		const headings = book.chapter === 'best' && !search.value.trim() && !book.element;
		next.forEach((r, n) => {
			const before = book.matches[book.shown + n - 1];
			if (headings && (!before || before.best !== r.best)) {
				list.append(el('li', 'section', el('h3', '', book.data.sections[r.best])));
			}
			list.append(card(r));
		});
		book.shown += next.length;
	}

	function render() {
		const q = search.value.trim();
		book.matches = matching();
		book.shown = 0;
		list.textContent = '';
		more();
		list.scrollTop = 0;
		const n = book.matches.length;
		$('book-count').textContent = `${n} ${n === 1 ? 'reaction' : 'reactions'}` +
			(q || book.element ? ' in the whole book' : '');
		const about = $('book-about');
		about.hidden = !book.element;
		about.textContent = book.element ? element(book.element).desc : '';
		const pill = $('book-element');
		pill.hidden = !book.element;
		pill.textContent = book.element ? `With ${element(book.element).name} ✕` : '';
		if (!n) {
			list.append(el('li', 'no-match', $('book-untried').checked && !q && !book.element
				? 'You have tried everything here.' : 'Nothing matches. Try an element name such as WATR, or fewer filters.'));
		}
		renderChapters();
	}

	function renderChapters() {
		const nav = $('book-chapters');
		const { reactions, sections } = book.data;
		const searching = search.value.trim() || book.element;
		const chapter = (id, name, rows, className = '') => {
			const done = rows.filter((r) => tried.has(r.key)).length;
			const b = button('', className, () => {
				book.chapter = id;
				book.element = null;
				search.value = '';
				render();
			});
			b.append(el('span', '', name), el('small', '', done ? `${done}/${rows.length}` : String(rows.length)));
			b.classList.toggle('on', !searching && book.chapter === id);
			b.dataset.chapter = id;
			return b;
		};
		const best = reactions.filter((r) => r.best !== undefined);
		nav.replaceChildren(
			...(best.length ? [chapter('best', 'The best ones', best)] : []),
			...sections.map((name, n) => chapter(`#${n}`, name, best.filter((r) => r.best === n), 'sub')),
			...Object.entries(PACKS).map(([id, name]) => [id, name, reactions.filter((r) => r.pack === id)])
				.filter(([, , rows]) => rows.length).map((c) => chapter(...c)),
		);
		$('book-score').textContent = `${reactions.filter((r) => tried.has(r.key)).length} of ${reactions.length} tried`;
	}

	function showElement(kind) {
		book.element = kind;
		search.value = '';
		render();
	}

	// ---- trying one: the book closes, the ingredients wait in a bar above the game

	function pick(kind, side) {
		const { id } = element(kind);
		if (id) {
			page.ui.selectTool(id, side);
		}
	}

	function tryIt(r) {
		book.current = r;
		dialog.close();
		const tiles = $('recipe-tiles');
		tiles.textContent = '';
		const add = (token, note) => {
			const t = tile(token, { note, onClick: (kind) => pick(kind, 0) });
			if (!element(t.dataset.element).id && !t.dataset.tool) {
				t.disabled = true;
			}
			t.title = `Click: left mouse button. Right-click: right mouse button.\n${t.title}`;
			t.addEventListener('contextmenu', (e) => {
				e.preventDefault();
				pick(t.dataset.element, 1);
			});
			tiles.append(t);
			return t.dataset.element;
		};
		// a tool of the game that brings about a condition
		const tool = (id, label) => {
			const t = button('', 'tile', () => page.ui.selectTool(id, 0));
			t.append(el('span', 'tile-face tool-face', label));
			t.addEventListener('contextmenu', (e) => {
				e.preventDefault();
				page.ui.selectTool(id, 1);
			});
			tiles.append(t);
		};
		const [first, second] = r.in.map((token) => add(token));
		for (const cat of r.if.cat || []) {
			add(cat[0]);
		}
		if (r.if.spark) {
			add('SPRK');
		}
		if (r.if.hit || r.if.light) {
			add(r.if.hit || 'PHOT');
		}
		const room = 22;
		const [tLow, tHigh] = (r.if.T || '..').split('..').map(degrees);
		const molten = r.in.some((t) => members(t)[0] && split(members(t)[0]).kind === 'LAVA');
		if (molten || (tLow !== null && tLow > room)) {
			tool('DEFAULT_TOOL_HEAT', 'Heat');
		}
		if (tHigh !== null && tHigh < room) {
			tool('DEFAULT_TOOL_COOL', 'Cool');
		}
		const [pLow, pHigh] = (r.if.P || '..').split('..');
		if (pLow && Number(pLow) >= 0) {
			tool('DEFAULT_TOOL_AIR', 'Pressure');
		}
		if (pHigh && Number(pHigh) <= 0) {
			tool('DEFAULT_TOOL_VAC', 'Vacuum');
		}
		pick(first, 0);
		if (second) {
			pick(second, 1);
		}
		$('recipe-title').textContent = r.title;
		const prepareFirst = [];
		const how = needs(r).map(([text, tokens, after = '']) => text + (tokens ? tokens.map((t) => {
			const s = split(members(t)[0] || t);
			return element(s.kind).name;
		}).join(' or ') : '') + after);
		const FIRST = { LAVA: 'Melt', ICEI: 'Freeze', LQUD: 'Cool' };
		for (const token of r.in) {
			const { kind, of } = split(members(token)[0] || token);
			if (FIRST[kind] && of) {
				prepareFirst.push(`${FIRST[kind]} the ${element(of).name} first.`);
			}
		}
		const hands = [[first, 'Left'], [second, 'Right']].filter(([kind]) => kind).map(([kind, side]) => (element(kind).id
			? `${side} button draws ${element(kind).name}.` : `${element(kind).name} is in no menu: another reaction has to make it.`));
		$('recipe-how').textContent = hands.join(' ') + (how.length ? ` Needs ${how.join(', ')}.` : '') + prepareFirst.map((t) => ` ${t}`).join('');
		$('recipe-done').disabled = tried.has(r.key);
		$('recipe-done').textContent = tried.has(r.key) ? 'Tried' : 'It worked';
		bar.hidden = false;
		page.ui.fit();
	}

	function closeBar() {
		bar.hidden = true;
		book.current = null;
		page.ui.fit();
		page.ui.refocus();
	}

	bar.addEventListener('click', () => page.ui.refocus());
	$('recipe-done').addEventListener('click', () => {
		tried.add(book.current.key);
		save();
		$('recipe-done').disabled = true;
		$('recipe-done').textContent = 'Tried';
	});
	$('recipe-close').addEventListener('click', closeBar);
	$('recipe-back').addEventListener('click', () => open());

	// ---- opening and filters

	function open() {
		const b = $('btn-book');
		b.disabled = true;
		load().then(() => {
			if (!book.data.reactions.some((r) => r.best !== undefined) && book.chapter === 'best') {
				book.chapter = 'core';
			}
			if (!book.matches.length || !list.children.length) {
				render();
			} else {
				refresh();
			}
			dialog.showModal();
		}, (e) => {
			console.warn('reactions book:', e);
			list.replaceChildren(el('li', 'no-match', 'The reactions could not be loaded. Check your connection, then open the book again.'));
			dialog.showModal();
		}).finally(() => { b.disabled = false; });
	}

	// back in the same place, with the ticks made in the meantime
	function refresh() {
		for (const li of list.querySelectorAll('.reaction')) {
			const on = tried.has(li.dataset.key);
			li.classList.toggle('tried', on);
			li.querySelector('input').checked = on;
		}
		renderChapters();
	}

	$('book-effect').append(...Object.entries(EFFECTS).map(([id, [name]]) => new Option(name, id)));
	$('btn-book').addEventListener('click', open);
	search.addEventListener('input', () => {
		book.element = null;
		render();
	});
	search.addEventListener('keydown', (e) => {
		if (e.key === 'Enter') {
			e.preventDefault(); // or the form would close the book
		}
	});
	$('book-effect').addEventListener('change', render);
	$('book-untried').addEventListener('change', render);
	$('book-element').addEventListener('click', () => showElement(null));
	$('book-random').addEventListener('click', () => {
		const left = book.data.reactions.filter((r) => !tried.has(r.key));
		const from = left.length ? left : book.data.reactions;
		const r = from[Math.floor(Math.random() * from.length)];
		book.matches = [r];
		book.shown = 0;
		list.textContent = '';
		more();
		$('book-count').textContent = left.length ? 'One you haven\'t tried' : 'One you have tried';
	});
	list.addEventListener('scroll', () => {
		if (list.scrollTop + list.clientHeight > list.scrollHeight - 600) {
			more();
		}
	});
	dialog.addEventListener('close', () => page.ui.refocus());
	// typing here must not reach the game, whose SDL key listeners are on the window
	for (const type of ['keydown', 'keyup', 'keypress']) {
		dialog.addEventListener(type, (e) => e.stopPropagation());
	}
})();

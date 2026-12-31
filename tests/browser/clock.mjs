// Lets the game run ahead of the wall clock while a test waits. The game's loop does a few milliseconds of work and
// sleeps on a timer until its next 1/60 s, so nearly all of a test used to be sleep. This script (added to the page
// before anything else loads) puts a clock in front of performance.now(), Date.now() and the timers. Normally it shows real
// time. While tptSkip(ms) runs it stands still and jumps from one timer to the next until ms have passed on it, so
// the game gets exactly 60 frames for each of its seconds, however fast or busy the computer is. Speeds and costs
// must therefore be measured outside tptSkip, over real time.
export function pageClock() {
	const realNow = performance.now.bind(performance);
	const realSetTimeout = window.setTimeout.bind(window);
	const realClearTimeout = window.clearTimeout.bind(window);
	const timers = new Map(); // id -> { due, every, callback, args, real }
	let nextId = 1;
	let ahead = 0; // how far this clock is ahead of the real one, ms
	let still = null; // the time while the clock stands still (between two jumps)
	const now = () => (still === null ? realNow() + ahead : still);
	const setStill = (time) => {
		if (time === null && still !== null) ahead = still - realNow();
		still = time;
	};
	performance.now = now;
	const dateOffset = Date.now() - realNow();
	Date.now = () => Math.round(now() + dateOffset); // the game's own clock (SDL_GetTicks)

	const arm = (id, t) => {
		realClearTimeout(t.real);
		t.real = realSetTimeout(() => fire(id), Math.max(0, t.due - now()));
	};
	function fire(id) {
		const t = timers.get(id);
		if (!t) return;
		realClearTimeout(t.real);
		if (t.every === null) {
			timers.delete(id);
		} else {
			t.due = Math.max(t.due + t.every, now());
			arm(id, t);
		}
		t.callback.apply(window, t.args);
	}
	const add = (callback, ms, args, repeat) => {
		const id = nextId++;
		const wait = Math.max(0, Number(ms) || 0);
		if (typeof callback !== 'function') callback = new Function(String(callback));
		const t = { due: now() + wait, every: repeat ? Math.max(1, wait) : null, callback, args, real: 0 };
		timers.set(id, t);
		arm(id, t);
		return id;
	};
	const remove = (id) => {
		const t = timers.get(id);
		if (t) realClearTimeout(t.real);
		timers.delete(id);
	};
	window.setTimeout = (callback, ms, ...args) => add(callback, ms, args, false);
	window.setInterval = (callback, ms, ...args) => add(callback, ms, args, true);
	window.clearTimeout = remove;
	window.clearInterval = remove;

	// The game uploads and draws its whole picture every frame. The ones passed over in a skip are never seen, and
	// without a graphics card they are most of a frame's cost, so only the last few of a skip reach the canvas.
	for (const name of ['texSubImage2D', 'clear', 'drawArrays']) {
		const draw = WebGLRenderingContext.prototype[name];
		WebGLRenderingContext.prototype[name] = function (...args) {
			if (still === null || goals.every((g) => g.at - still < 60)) draw.apply(this, args);
		};
	}

	// A message gives the browser its turn (input, drawing) between two timers without the 4 ms a timer costs.
	const channel = new MessageChannel();
	let goals = [];
	const step = () => {
		goals = goals.filter((g) => {
			if (g.at > now()) return true;
			g.resolve();
			return false;
		});
		if (!goals.length) {
			setStill(null);
			for (const [id, t] of timers) arm(id, t); // their real timers were set for the old distance
			return;
		}
		let first = null;
		for (const [id, t] of timers) if (first === null || t.due < timers.get(first).due) first = id;
		const goal = Math.min(...goals.map((g) => g.at));
		// Jump only while the game is asleep: its next frame is a one-shot timer at most 1/30 s away. With no speed
		// limit it never sleeps, and time passes as it does.
		const naps = [...timers.values()].filter((t) => t.every === null).map((t) => t.due - now());
		if (naps.some((ms) => ms > 0 && ms < 34)) setStill(Math.max(now(), Math.min(goal, timers.get(first).due)));
		else if (!naps.some((ms) => ms <= 0)) setStill(null);
		try {
			if (first !== null && timers.get(first).due <= now()) fire(first);
		} finally {
			channel.port2.postMessage(0);
		}
	};
	channel.port1.onmessage = step;
	window.tptSkip = (ms) => new Promise((resolve) => {
		goals.push({ at: now() + ms, resolve });
		if (goals.length === 1) channel.port2.postMessage(0);
	});
}

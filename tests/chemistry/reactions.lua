-- Tries every reaction of the chemistry packs in the running game (run.sh starts it; docs/CHEMISTRY.md, Testing).
-- Each reaction gets a walled box with its reactants and catalysts mixed up, at a temperature and pressure that suit
-- it, and passes when each of its products has been seen in the box.
local ONLY = os.getenv("ONLY") or "" -- only reactions whose pack or formula contains this
local FRAMES = tonumber(os.getenv("FRAMES") or 1500)
local OUT = os.getenv("OUT") or "chemistry.txt"

local BOX, INNER = 20, 12 -- pixels: a wall all around, 4 px thick, inside
local COLS, ROWS = math.floor((sim.XRES - 8) / BOX), math.floor((sim.YRES - 8) / BOX)

local wanted, rare = {}, 0 -- rare: a chance per frame too small to wait for
for _, r in ipairs(sim.reactions()) do
	if (" " .. r.pack .. " " .. r.formula):find(ONLY, 1, true) then
		if r.chance < 1e-5 then rare = rare + 1 else wanted[#wanted + 1] = r end
	end
end

local function between(lo, hi, usual, margin)
	if lo > -1e8 and hi < 1e8 then return (lo + hi) / 2 end
	if lo > -1e8 then return math.max(usual, lo + margin) end
	if hi < 1e8 then return math.min(usual, hi - margin) end
	return usual
end

local function name(s)
	if s.type < 0 then return "same" end
	local n = elem.property(s.type, "Name")
	return s.ctype ~= 0 and s.type ~= elem.DEFAULT_PT_PHOT and n .. "(" .. elem.property(s.ctype, "Name") .. ")" or n
end

local function matches(p, s)
	return sim.partProperty(p, "type") == s.type and
		(s.ctype == 0 or s.type == elem.DEFAULT_PT_PHOT or sim.partProperty(p, "ctype") == s.ctype)
end

local ROUNDS = 3 -- what isn't seen gets this many turns: chance plays a part
local total, round, again = #wanted, 1, {}
local boxes, batch, frame, failed, passed = {}, 0, 0, {}, 0
local report

local function put(x, y, s, temp)
	local p = sim.partCreate(-1, x, y, s.type)
	if p < 0 then return end
	if s.ctype ~= 0 then sim.partProperty(p, "ctype", s.ctype) end
	sim.partProperty(p, "temp", temp)
	return p
end

-- The temperature at which the reactants are what they are: molten things hot, liquid gases cold
local function usualTemp(r)
	local temp = 295.15
	for _, s in pairs(r.reactants) do
		local own = elem.property(s.type, "Temperature")
		if s.type == elem.DEFAULT_PT_LAVA and s.ctype ~= 0 then
			local melts = elem.property(s.ctype, "HighTemperature")
			own = melts < 9999 and melts + 100 or own
		elseif s.type == elem.DEFAULT_PT_LQUD and s.ctype ~= 0 then
			own = elem.property(s.ctype, "LowTemperature") - 5
		elseif s.type == elem.DEFAULT_PT_ICEI then
			own = s.ctype ~= 0 and elem.property(s.ctype, "LowTemperature") - 20 or 253
		end
		if math.abs(own - 295.15) > math.abs(temp - 295.15) then temp = own end
	end
	return temp
end

local function start(b)
	local r = b.reaction
	local usual = usualTemp(r)
	-- fresh tries go to other temperatures: just inside the limit, then room temperature
	b.try = (b.try or 0) + 1
	if b.try % 3 == 2 then usual = r.minTemp > 0 and r.minTemp + 3 or r.maxTemp < 1e8 and r.maxTemp * 0.98 or 295.15 end
	if b.try % 3 == 0 then usual = 295.15 end
	b.temp = math.max(0, math.min(9999, between(r.minTemp < 0 and -1e9 or r.minTemp, r.maxTemp, usual, b.try % 3 == 2 and 3 or math.max(5, r.minTemp * 0.03))))
	if r.minTemp < 0 and r.maxTemp < 1e8 then b.temp = math.max(r.maxTemp * 0.5, math.min(usual, r.maxTemp - 5)) end
	b.pressure = math.max(-256, math.min(256, between(r.minPressure, r.maxPressure, 0, 1)))
	local mix = {}
	local kinds = {}
	for _, s in pairs(r.reactants) do kinds[#kinds + 1] = s; kinds[#kinds + 1] = s end
	if r.catalysts[1] then kinds[#kinds + 1] = r.catalysts[1] end
	if r.catalysts2[1] then kinds[#kinds + 1] = r.catalysts2[1] end
	if r.spark == 1 then kinds[#kinds + 1] = { type = elem.DEFAULT_PT_GOLD, ctype = 0, metal = true } end
	for y = 0, INNER - 1 do
		for x = 0, INNER - 1 do
			if math.random() < 0.8 then
				put(b.x + x, b.y + y, kinds[math.random(#kinds)], b.temp)
			end
		end
	end
	-- what there is more of afterwards, and what there is less of (a reactant written in another place is neither)
	local change, species = {}, {}
	local function add(s, n)
		local key = s.type * 65536 + (s.type == elem.DEFAULT_PT_PHOT and 0 or s.ctype)
		species[key], change[key] = s, (change[key] or 0) + n
	end
	for n, s in pairs(r.reactants) do
		if not (r.products[n] and r.products[n].type < 0) then add(s, -1) end
	end
	for _, s in pairs(r.products) do
		if s.type > 0 then add(s, 1) end
	end
	for _, s in pairs(r.extra) do add(s, 1) end
	if r.flame ~= 0 then add({ type = elem.DEFAULT_PT_FIRE, ctype = 0 }, 1) end
	b.expect, b.lost = {}, nil
	for key, n in pairs(change) do
		if n > 0 then b.expect[#b.expect + 1] = species[key] end
		if n < 0 then b.lost = species[key] end
	end
	-- X%50 for a reactant that stays: some of it has to go
	b.uses, b.had = nil, nil
	for n, s in pairs(r.reactants) do
		if r.products[n] and r.products[n].type < 0 and r.yields[n] < 100 then b.uses = s end
	end
	table.sort(b.expect, function(p, q) return p.type * 65536 + p.ctype < q.type * 65536 + q.ctype end)
	-- nothing new to look for: something is used up, or only changes colour or temperature
	b.count = #b.expect == 0
	b.goal = r.setTemp > 0 and math.abs(r.setTemp - b.temp) / 2 or 0.5
	b.seen = b.seen or {}
	b.before, b.first = nil, nil
end

local function look(b)
	local r = b.reaction
	local left, tinted, off, now, have = 0, false, false, {}, 0
	for y = b.y - 1, b.y + INNER do
		for x = b.x - 1, b.x + INNER do
			for _, p in ipairs({ sim.partID(x, y) or false, sim.photons(x, y) or false }) do
				p = p and tonumber(p)
				if p and sim.partExists(p) then
					for n, s in ipairs(b.expect) do
						if matches(p, s) then now[n] = (now[n] or 0) + 1 end
					end
					if b.uses and matches(p, b.uses) then have = have + 1 end
					if b.count then
						if b.lost and matches(p, b.lost) then left = left + 1 end
						if r.tint ~= 0 and sim.partProperty(p, "dcolour") % 2 ^ 32 == r.tint then tinted = true end
						if math.abs(sim.partProperty(p, "temp") - b.temp) > b.goal then off = true end
						if r.zap == 1 and sim.partProperty(p, "type") == elem.DEFAULT_PT_SPRK then off = true end
					end
				end
			end
		end
	end
	b.had = b.had or have
	b.used = b.used or not b.uses or have < b.had
	if b.count then
		b.first = b.first or left
		if r.pressure ~= 0 then
			for y = 0, INNER / 4 - 1 do
				for x = 0, INNER / 4 - 1 do
					if math.abs(sim.pressure(b.x / 4 + x, b.y / 4 + y) - b.pressure) > math.abs(r.pressure) / 8 then off = true end
				end
			end
		end
		return b.used and (tinted or off or left < b.first)
	end
	-- a product that was there from the start (as a catalyst, say) has to become more
	b.before = b.before or now
	for n in ipairs(b.expect) do
		b.seen[n] = b.seen[n] or (now[n] or 0) > (b.before[n] or 0)
	end
	for n in ipairs(b.expect) do
		if not b.seen[n] then return false end
	end
	return b.used
end

local function keep(b) -- the conditions, held steady
	local r = b.reaction
	sim.pressure(b.x / 4 - 1, b.y / 4 - 1, INNER / 4 + 2, INNER / 4 + 2, b.pressure)
	for y = b.y, b.y + INNER - 1 do
		for x = b.x, b.x + INNER - 1 do
			local p = sim.partID(x, y)
			if p then sim.partProperty(p, "temp", b.temp) end
		end
	end
	if r.hit ~= 0 then
		for n = 1, 6 do
			local p = sim.partCreate(-3, b.x + math.random(0, INNER - 1), b.y + math.random(0, INNER - 1), r.hit)
			if p >= 0 then
				local angle, speed = math.random() * 6.28, between(r.minSpeed < 0 and -1e9 or r.minSpeed, r.maxSpeed, 2, 0.5)
				sim.partProperty(p, "vx", speed * math.cos(angle))
				sim.partProperty(p, "vy", speed * math.sin(angle))
				sim.partProperty(p, "temp", b.temp)
				if r.light ~= 0 then sim.partProperty(p, "ctype", r.light) end
			end
		end
	end
	if r.spark == 1 then
		for n = 1, 12 do
			sim.partCreate(-1, b.x + math.random(0, INNER - 1), b.y + math.random(0, INNER - 1), elem.DEFAULT_PT_SPRK)
		end
	end
end

local function nextBatch()
	sim.clearSim()
	sim.edgeMode(0)
	sim.gravityMode(0)
	boxes, frame = {}, 0
	for n = 1, COLS * ROWS do
		local r = wanted[batch * COLS * ROWS + n]
		if not r then break end
		local col, row = (n - 1) % COLS, math.floor((n - 1) / COLS)
		local b = { reaction = r, x = 8 + col * BOX + 4 - 4, y = 8 + row * BOX }
		b.x, b.y = 8 + col * BOX, 8 + row * BOX
		sim.createWallBox(b.x - 4, b.y - 4, b.x + INNER + 3, b.y - 1, 8)
		sim.createWallBox(b.x - 4, b.y + INNER, b.x + INNER + 3, b.y + INNER + 3, 8)
		sim.createWallBox(b.x - 4, b.y - 4, b.x - 1, b.y + INNER + 3, 8)
		sim.createWallBox(b.x + INNER, b.y - 4, b.x + INNER + 3, b.y + INNER + 3, 8)
		boxes[n] = b
		start(b)
		look(b)
	end
	batch = batch + 1
	return next(boxes) ~= nil
end

local function clearBox(b)
	sim.clearRect(b.x, b.y, INNER, INNER)
end

report = function()
	local f = io.open(OUT, "w")
	for _, line in ipairs(failed) do f:write(line, "\n") end
	f:write(string.format("%d of %d rows seen to react, %d too rare to try\n", passed, total, rare))
	f:close()
end

local finished = false
local function tick()
	if finished then return end
	if frame >= FRAMES or not next(boxes) then
		for _, b in pairs(boxes) do
			if b ~= nil then
				local missing = {}
				for n, s in ipairs(b.expect) do
					if not b.seen[n] then missing[#missing + 1] = name(s) end
				end
				if not b.used then missing[#missing + 1] = name(b.uses) .. " used up" end
				local r = b.reaction
				again[#again + 1] = r
				failed[#failed + 1] = string.format("NOT SEEN %-10s %s   [at %.0f C, pressure %.1f, %.3g%% a frame; missing: %s]", r.pack, r.formula,
					b.temp - 273.15, b.pressure, r.chance * 100, table.concat(missing, ", "))
			end
		end
		local more = nextBatch()
		if not more and #again > 0 and round < ROUNDS then
			round, batch, wanted, again, failed = round + 1, 0, again, {}, {}
			more = nextBatch()
		end
		if not more then
			finished = true
			report()
			return
		end
	end
	frame = frame + 1
	for n, b in pairs(boxes) do
		if look(b) then
			passed = passed + 1
			clearBox(b)
			boxes[n] = nil
		elseif frame % 250 == 0 then
			clearBox(b) -- used up or settled: fresh reactants
			start(b)
			look(b)
		else
			keep(b)
		end
	end
end

math.randomseed(1)
tpt.setfpscap(2)
tpt.set_pause(0)
tpt.ambient_heat(0)
local function safely() -- an error ends the run with a message instead of repeating every frame
	local ok, message = pcall(tick)
	if not ok then
		event.unregister(event.tick, safely)
		local f = io.open(OUT, "w")
		f:write("NOT SEEN: the test stopped: ", tostring(message), "\n")
		f:close()
	end
end
event.register(event.tick, safely)

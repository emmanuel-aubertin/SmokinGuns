--[[
Smokin' Guns lobby (menu_main.rml): top tabs, the solo setup and the server
list. Everything lives in the SGLobby table, since every document shares one
Lua state.
]]--

SGLobby = SGLobby or {}

-- SG 1.1 maps, one card per map. dm, br and du name the map's Deathmatch,
-- Bank Robbery and Duel variants. Names and authors are those of the
-- maps' .cfg files in the 1.1 data; ui/assets/sg/maps/ holds 16:9 copies
-- of their levelshots.
SGLobby.maps = {
	{ key = "alamo_2", name = "Alamo II", author = "Joe Kari & Coup' George", dm = "dm_alamo_2", br = "br_alamo_2" },
	{ key = "backwater", name = "Backwater", author = "Breli", dm = "dm_backwater", br = "br_backwater" },
	{ key = "canyon", name = "Canyon", author = "Lt.Frag", dm = "dm_canyon" },
	{ key = "cobber", name = "Cobber Canyon", author = "Lixus", br = "br_cobber" },
	{ key = "comanchecanyon", name = "Comanche Canyon", author = "Pardner", br = "br_comanchecanyon" },
	{ key = "coyotebluff", name = "Coyote Bluff", author = "ReD NeCKersoN", dm = "dm_coyotebluff", br = "br_coyotebluff" },
	{ key = "dawnfort", name = "DawnFort", author = "Breli", dm = "dm_dawnfort", br = "br_dawnfort" },
	{ key = "dry", name = "Dry Gulch", author = "Lt.Frag", dm = "dm_dry" },
	{ key = "durango", name = "Durango", author = "Spoon", br = "br_durango" },
	{ key = "elpaso", name = "El Paso", author = "DeadKennedy", br = "br_elpaso" },
	{ key = "farm", name = "Farm", author = "Lt.Frag", br = "br_farm" },
	{ key = "fort", name = "Fort", author = "Lt.Frag", dm = "dm_fort" },
	{ key = "ghosttown", name = "Ghost Town", author = "!NuB!Donut & !NuB!muffin", dm = "dm_ghosttown", br = "br_ghosttown" },
	{ key = "lake", name = "Greenhill Lake", author = "L3th4l", dm = "dm_lake", br = "br_lake" },
	{ key = "hangemhigh", name = "Hang'em High", author = "ReD NeCKersoN", dm = "dm_hangemhigh", br = "br_hangemhigh" },
	{ key = "highnoon", name = "High Noon", author = "Deadkennedy", du = "du_highnoon" },
	{ key = "lago", name = "Lago", author = "Pardner", dm = "dm_lago", br = "br_lago" },
	{ key = "mexico", name = "Mexico", author = "Lt.Frag", br = "br_mexico" },
	{ key = "mine", name = "Mine", author = "DeadKennedy", dm = "dm_mine" },
	{ key = "newtown", name = "NewTown", author = "Breli", dm = "dm_newtown", br = "br_newtown" },
	{ key = "nonamecity", name = "No Name City", author = "Pardner", dm = "dm_nonamecity", br = "br_nonamecity" },
	{ key = "sancuchillo", name = "San Cuchillo", author = "DeadKennedy", dm = "dm_sancuchillo" },
	{ key = "santacruz", name = "Santa Cruz", author = "DeadKennedy", br = "br_santacruz" },
	{ key = "train", name = "Santa Fe Express", author = "L3th4l", dm = "dm_train", br = "br_train" },
	{ key = "showdown", name = "Showdown", author = "Lt.Frag", du = "du_showdown" },
	{ key = "station", name = "Station", author = "!NuB!Donut & !NuB!muffin", dm = "dm_station" },
	{ key = "steamboat", name = "SteamBoat", author = "80% Lixus & 20% ReD", dm = "dm_steamboat" },
	{ key = "tillian", name = "Tillian Farm", author = "Lixus", dm = "dm_tillian" },
}

SGLobby.modes = {
	{ key = "dm", name = "Deathmatch" },
	{ key = "br", name = "Bank Robbery" },
	{ key = "du", name = "Duel" },
}

SGLobby.tabs = { "saloon", "solo", "multi", "settings" }

SGLobby.state = SGLobby.state or {
	tab = "saloon",
	map = "alamo_2",
	mode = "dm",
	net = "internet",
}

local function Escape(text)
	return (text:gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"))
end

-- Player names carry colour codes: ^1, ^a or ^#rrggbb, and ^^ for a caret.
local function StripColors(text)
	text = text:gsub("%^%^", "\1")
	text = text:gsub("%^#%x%x%x%x%x%x", "")
	text = text:gsub("%^[%w:;<=>%?@%[%]/\\%*]", "")
	return (text:gsub("\1", "^"))
end

function SGLobby.FindMap(key)
	for _, map in ipairs(SGLobby.maps) do
		if map.key == key then
			return map
		end
	end
	return SGLobby.maps[1]
end

local function ModeName(key)
	for _, mode in ipairs(SGLobby.modes) do
		if mode.key == key then
			return mode.name
		end
	end
	return key
end

-- Bots per side and time limit come from the server settings they set.
-- SG fills the game with bots up to bot_minplayers players: in team modes
-- half of them on each side. The lobby counts bots a side, plus the player.
SGLobby.bots = SGLobby.bots or 2

local function Bots()
	return SGLobby.bots
end

local function TimeLimit()
	return tonumber(Cvar.get("timelimit")) or 0
end

-- ##### Tabs #####

function SGLobby.Tab(document, name)
	SGLobby.state.tab = name
	for _, tab in ipairs(SGLobby.tabs) do
		document:GetElementById("page-" .. tab):SetClass("sg-hidden", tab ~= name)
		document:GetElementById("tab-" .. tab):SetClass("sg-active", tab == name)
		document:SetClass("sg-on-" .. tab, tab == name)
	end
	if name == "multi" then
		SGLobby.Net(document, SGLobby.state.net)
	elseif name == "solo" then
		SGLobby.UpdateSolo(document)
	elseif name == "saloon" then
		SGLobby.UpdateSaloon(document)
	end
end

function SGLobby.Init(document)
	local rml = {}
	for _, map in ipairs(SGLobby.maps) do
		local tags = {}
		for _, mode in ipairs(SGLobby.modes) do
			if map[mode.key] then
				tags[#tags + 1] = '<span class="sg-tag">' .. mode.key:upper() .. '</span>'
			end
		end
		rml[#rml + 1] = string.format(
			'<div class="sg-mapcard" id="map-%s" onclick="SGLobby.PickMap(document, \'%s\')">' ..
			'<img src="/ui/assets/sg/maps/%s" />' ..
			'<div class="sg-mapcard-label"><div class="sg-mapcard-name">%s</div><div class="sg-mapcard-tags">%s</div></div>' ..
			'</div>',
			map.key, map.key, map.key, Escape(map.name), table.concat(tags))
	end
	document:GetElementById("solo-maps").inner_rml = table.concat(rml)
end

-- Query the servers each time the lobby shows, as the old main menu did,
-- so the Multiplayer tab is filled when the player opens it.
function SGLobby.OnShow(document)
	SGLobby.Tab(document, SGLobby.state.tab)
	if SGLobby.state.tab ~= "multi" then
		SGLobby.Refresh()
	end
end

-- ##### Saloon #####

function SGLobby.UpdateSaloon(document)
	local name = StripColors(Cvar.get("name"))
	if name == "" then
		name = "Stranger"
	end
	document:GetElementById("wanted-name").inner_rml = Escape(name)

	local map = SGLobby.FindMap(SGLobby.state.map)
	document:GetElementById("launch-map").inner_rml = Escape(map.name)
	document:GetElementById("launch-thumb"):SetAttribute("src", "/ui/assets/sg/maps/" .. map.key)

	local details = ModeName(SGLobby.state.mode)
	if SGLobby.state.mode ~= "du" then
		details = details .. " · " .. Bots() .. " bots a side"
	end
	if TimeLimit() > 0 then
		details = details .. " · " .. TimeLimit() .. " min"
	end
	document:GetElementById("launch-details").inner_rml = Escape(details)
end

-- ##### Solo #####

local function SetChoice(document, prefix, values, current)
	for _, value in ipairs(values) do
		document:GetElementById(prefix .. value):SetClass("sg-active", value == current)
	end
end

SGLobby.botChoices = { 0, 1, 2, 3, 4, 6 }
SGLobby.timeChoices = { 5, 10, 15, 20, 30 }

function SGLobby.UpdateSolo(document)
	local map = SGLobby.FindMap(SGLobby.state.map)
	for _, other in ipairs(SGLobby.maps) do
		document:GetElementById("map-" .. other.key):SetClass("sg-active", other.key == map.key)
	end

	document:GetElementById("solo-shot").style.decorator = "image( /ui/assets/sg/maps/" .. map.key .. " cover center center )"
	document:GetElementById("solo-name").inner_rml = Escape(map.name)
	document:GetElementById("solo-author").inner_rml = map.author ~= "" and ("by " .. Escape(map.author)) or ""

	for _, mode in ipairs(SGLobby.modes) do
		local chip = document:GetElementById("mode-" .. mode.key)
		chip:SetClass("sg-disabled", map[mode.key] == nil)
		chip:SetClass("sg-active", mode.key == SGLobby.state.mode)
	end

	SetChoice(document, "bots-", SGLobby.botChoices, Bots())
	SetChoice(document, "time-", SGLobby.timeChoices, TimeLimit())
	document:GetElementById("solo-bots"):SetClass("sg-disabled", SGLobby.state.mode == "du")
end

function SGLobby.PickMap(document, key)
	local map = SGLobby.FindMap(key)
	SGLobby.state.map = map.key
	if not map[SGLobby.state.mode] then
		for _, mode in ipairs(SGLobby.modes) do
			if map[mode.key] then
				SGLobby.state.mode = mode.key
				break
			end
		end
	end
	SGLobby.UpdateSolo(document)
end

function SGLobby.PickMode(document, key)
	if SGLobby.FindMap(SGLobby.state.map)[key] then
		SGLobby.state.mode = key
		SGLobby.UpdateSolo(document)
	end
end

function SGLobby.PickBots(document, count)
	SGLobby.bots = count
	SGLobby.UpdateSolo(document)
end

function SGLobby.PickTime(document, minutes)
	Cvar.set("timelimit", tostring(minutes))
	SGLobby.UpdateSolo(document)
end

-- Start a local game on the chosen map. Native game modules (vm.*.type 2
-- or 3, as in a development build) are cheat-protected settings that "map"
-- resets to NaCl modules, so they need devmap, as in server_create.rml.
function SGLobby.Play(document)
	local map = SGLobby.FindMap(SGLobby.state.map)
	local mapName = map[SGLobby.state.mode]
	if not mapName then
		return
	end
	-- SG game types: 0 deathmatch, 1 duel, 5 bank robbery
	local gametypes = { dm = 0, du = 1, br = 5 }
	local gametype = gametypes[SGLobby.state.mode] or 0
	Cvar.set("g_gametype", tostring(gametype))
	local players = 0
	if Bots() > 0 and SGLobby.state.mode ~= "du" then
		players = Bots() + 1
		if gametype >= 3 then
			players = players * 2
		end
	end
	Cvar.set("bot_minplayers", tostring(players))
	local native = (tonumber(Cvar.get("vm.sgame.type")) or 0) >= 2
	local devmap = native or Cvar.get("vm.nacl.available") == "off"
	Cmd.exec((devmap and "devmap " or "map ") .. mapName)
end

-- ##### Multiplayer #####

function SGLobby.Net(document, net)
	SGLobby.state.net = net
	document:GetElementById("net-internet"):SetClass("sg-active", net == "internet")
	document:GetElementById("net-local"):SetClass("sg-active", net == "local")
	document:GetElementById("servers-internet"):SetClass("sg-hidden", net ~= "internet")
	document:GetElementById("servers-local"):SetClass("sg-hidden", net ~= "local")
	SGLobby.Refresh()
end

function SGLobby.Refresh()
	local net = SGLobby.state.net
	Events.pushcmd("init_servers " .. net .. ";buildDS server_browser " .. net)
end

function SGLobby.Join()
	Events.pushcmd("execDS server_browser " .. SGLobby.state.net)
end

function SGLobby.Sort(field)
	Events.pushcmd("sortDS server_browser " .. SGLobby.state.net .. " " .. field)
end

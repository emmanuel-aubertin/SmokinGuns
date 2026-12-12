# Smokin' Guns menus (RmlUi)

Menus, loading screens, store and scoreboard, drawn with Dæmon's RmlUi
layer (`code/cgame/cg_rocket*.cpp`, `code/cgame/rocket/`). The documents
are loaded from `rocket.txt` (menus) and `rockethud.txt` (scoreboard).
The "main" list in `rocket.txt` must follow `rocketMenuType_t` in
`code/cgame/cg_rocket_local.h`.

They come from the Smokin' Guns menus written on top of Unvanquished 0.56.2
(the `SmokinGuns-Daemon` repository), moved here with these SG changes:

- `ingame_teamselect.rml`: `team red` (Lawmen) / `team blue` (Outlaws).
- `menu_ingame.rml`: no Unvanquished votes, server settings, bots or pause.
- `sg_store.rml`: sends `+button8`/`-button8` (SG's buy-menu button) when it
  opens and closes; items are bought with SG's `buy <classname>`.
- `ingame_scoreboard.rml`: two team lists in team modes, one list in
  deathmatch and duel (`ui_teamgame`, set by the cgame).
  Columns: score, K / A / D, damage, time, ping. Kills, assists, deaths
  and damage come from the server's `sgstats` command, sent with `scores`
  (`DeathmatchScoreboardMessage`, `g_cmds.cpp`): per map, damage to enemies
  capped at their health, an assist for 30 damage or more to a player
  someone else kills (`G_CreditAssists`, `g_combat.cpp`). A server that
  doesn't send it shows "-".
  Team modes add a Money column: the server sends money only for your own
  team (dead players waiting for the round count in it), so enemies' stay
  blank, as in CS2; spectators and free-for-all get none.
- `sg_store.rml`: prices are `<itemprice item="classname"/>` elements
  (`cg_rocket_draw.cpp`), the price in the client's item table, which the
  cgame overwrites with the server's prices (configstring `CS_ITEM_PRICES`,
  `BG_ItemPricesString` / `BG_ApplyItemPrices` in `bg_misc.cpp`). The store,
  the client's "can't afford" checks and the 1.1 buy menu all charge what
  the server charges; bots buy on the server with its own table.
- `lua/sg_lobby.lua`: Play sets `g_gametype` and `bot_minplayers`.
- `options_crosshair.rml`: SG's own page for the line crosshair
  (`code/cgame/cg_crosshair.cpp`), with a live `<crosshair_preview>`. It
  replaces Unvanquished's crosshair tab in `options_ui.rml`, whose
  `cg_crosshairStyle` values meant something else, and the Settings tile
  that pointed at the missing `options_movements_cosmetic` page.
- `hud_weaponselect.rml` (HUD unit, `rockethud.txt`): the modern weapon
  selector, `cg_weaponSelectStyle 1` (the default; 0 is SG 1.1's). The
  cgame writes its contents (`CG_WeaponSelectRml`, `code/cgame/cg_weapons.cpp`)
  from the same choices as 1.1's selector; styles in `sg_ingame.rcss`. Its
  icons are the PNGs in `assets/sg/store/` (RmlUi doesn't draw the 1.1
  `hud/weapons/*` shaders), plus `sharps_scope.png` and `scope_sharps.png`
  for the Sharps with a scope. The choice is in Options > User interface,
  with `cg_weaponSlots` (keys 1-3: gun, pistols, knife by default; 0 is
  1.1's knife, pistols, gun) and `cg_weaponQuickSwitch` (1: switch without
  firing to confirm; 0: 1.1's fire to confirm).
- `hud_status.rml` (HUD unit, `rockethud.txt`): the modern HUD,
  `cg_hudStyle 1` (the default; 0 draws SG 1.1's wooden HUD, `hud.menu`).
  Health with a damage trail, boiler plate, money with its last change,
  the store key while you can buy, items and duel wins bottom left; the
  weapon, rounds loaded / spare and a pip per round bottom right; team or
  your score and the round or map time left top centre. The cgame writes
  each part (`code/cgame/cg_hud.cpp`) from the same player state as the
  1.1 HUD; styles in `sg_ingame.rcss`; `assets/sg/store/moneybag.png` is
  the gold's icon. The choice is in Options > User interface.
  The rest of what 1.1 drew in its own style is in the same unit too
  (sg_hudmsg): centre messages, the warmup countdown, who you spectate
  with their health and the spectator keys, votes with their keys and
  counts, the name under the crosshair, pickups, the server's messages top
  left and, carrying the gold in Bank Robbery, the way to the escape point.
  Above the kill feed, a performance strip shows FPS, ping, packet loss,
  movement speed, game time and the network graph, each number amber then
  red when it gets poor; a lost connection shows under the score. The 1.1
  settings choose what shows (`cg_drawFPS`, `cg_lagometer`, `cg_drawspeed`,
  `cg_drawTimer`), plus `cg_drawPing` (2: only while the connection is poor).
  The same unit holds the kill feed (top right: killer, weapon icon,
  victim; your kills edged amber, your deaths in red, team kills with a red
  edge; 6 rows, 6 s, 9 s for your own) and the hits: a hit marker on the
  crosshair (red for the head), your hits under it with the range penalty
  ("-35%"), and the hits you take above the health panel. They replace
  1.1's top-right obituaries and its console hit lines (`CG_Obituary`,
  `CG_Hit_Message` in `cg_event.cpp`); the classic HUD keeps those.
  Damage numbers (`cg_damageNumbers`, Apex style) replace your hit lines:
  the server sends the shooter an `EV_DAMAGE_NUMBER` event per target and
  frame (damage, head / boiler plate / kill flags, impact point; pellets of
  one shot added up, `G_DamageNumber` in `g_combat.cpp`) and the number
  floats up from that point: white, amber on the head, steel blue through
  the plate, red on the kill. 1 shows each hit, 2 adds up hits on one
  target, 0 brings back the hit lines and range warnings.
- Chat box (`hud_chat.rml`, a unit of its own so it stays at the end of a
  map; `CG_HudChatRml` in `cg_hud.cpp`), left, above the hits you take, as
  in Counter-Strike 2: the last 6 messages, each a dark strip that fades
  after 12 s, names in team colours, Team / Private / Dead / Spec tags and
  the team-chat location; while typing (`messagemode`, `messagemode2`) a
  panel with the last 12 and the line being typed with an All or Team
  label. Colour codes are stripped. The server sends the sender's client
  number and the say mode after the text (`G_SayTo`); from a server that
  doesn't, names show without team colours. Chat lines still go to the
  console, but no longer to its top-left lines. The classic HUD keeps 1.1's
  chat.
- Mouse pointer (`shared/basics.rcss`): `assets/sg/cursor.png`, a cream
  arrow, and `cursor_hover.png`, the same arrow inverted (dark, cream
  outline) over anything clickable (`[onclick]`, buttons, links, lists,
  checkboxes, sliders), so it shows on the amber buttons. Its tip is the
  image's top-left corner, where the cgame puts the mouse position; the
  cgame draws it at 2.2% of the screen height (`CG_Rocket_LoadCursor`).
- One Settings screen (`shared/settings.rml`, `shared/settings.rcss`): every
  `options_*.rml` page uses the `settings` template, so they share one frame
  with a tab bar on top (Player, Interface, Crosshair, Controls, Mouse,
  Graphics, Sound); a tab shows its page and hides the open one
  (`sgSettingsGo` in `lua/util.lua`). A page's sections stay in the list on
  its left. `options.rml` (the Escape menu's Options) is no longer a list of
  windows: it opens Settings on the tab used last.
- Settings pages keep only what Smokin' Guns or the engine supports.
  `options_keys.rml` lists SG's actions (default.cfg's bindings, one set of
  keys for both sides) with a button that runs default.cfg again; Unvanquished's
  team-specific binds, input presets and menus (beacons, vsays, deconstruct...)
  are gone. Removed settings with nothing behind them: particle bounce, model
  quality, motion blur, building markers (graphics), tutorial, team chat only,
  obituaries (player), real-time clock, chat auto-clear, language (ui), circle
  menu mouse capture (mouse). `../presets/graphics/*.cfg` are Unvanquished's
  graphics presets without those settings.
- `options_graphics.rml`: "Stretch to fill the screen" (`r_stretch`, on by
  default) under Video. It needs the engine change on the Dæmon branch
  `sg/0.56.2-macos` (`5d8e95df`).

## Sources and licences

| Files | Source | Licence |
|---|---|---|
| `*.rml`, `*.rcss`, `shared/`, `lua/sg_lobby.lua` | Unvanquished 0.56.2's menus, reworked for SG | CC BY-SA 2.5 (`COPYING-Unvanquished.txt`) |
| `lua/util.lua` | Unvanquished 0.56.2 | BSD (in the file) |
| `assets/widgets/` | Unvanquished 0.56.2 | CC BY-SA 2.5 |
| `assets/icons/` | Unvanquished 0.56.2 | GPL (`assets/icons/LICENSE.md`) |
| `assets/sg/logo.png`, `background.jpg`, `saloon.jpg`, `maps/`, `store/` | SG 1.1 game data (`sg_pak0.pk3`, `included_fanpak0.pk3`), converted or rendered from SG maps | SG game data; check before any store release |
| `assets/sg/close.png`, `select_arrow*.png`, `wanted.png`, `cursor*.png` | Drawn for this port | Same as the port |
| `../presets/graphics/` | Unvanquished 0.56.2, Unvanquished-only settings removed | CC BY-SA 2.5 |
| `../scripts/ui-colors.shader` | Unvanquished 0.56.2 (`gfx/colors/white`, used by RmlUi) | CC BY-SA 2.5 |
| `../fonts/Rye-Regular.ttf` | Google Fonts, Sorkin Type Co | SIL OFL 1.1 (`../fonts/Rye-OFL.txt`) |
| `../fonts/Roboto*.ttf`, `MaterialIcons-Regular.ttf` | Google, via Unvanquished 0.56.2 | Apache 2.0 |
| `../fonts/DejaVuSansCondensed.ttf` | DejaVu fonts, via Unvanquished 0.56.2 | Bitstream Vera / DejaVu licence |
| `../fonts/fontawesome-webfont.ttf` | Font Awesome 4, via Unvanquished 0.56.2 | SIL OFL 1.1 |

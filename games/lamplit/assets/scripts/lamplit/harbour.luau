-- LAMPLIT -> the C++ harbour diorama (src/main.cpp).
--
-- The scene in C++ builds the harbour and animates it (lamps fading in and flickering,
-- flames, boats, the lighthouse beam, the Dawn sky): it needs the models' geometry and
-- the environment, which scripts don't reach. All it needs from the game is one small
-- table, the save global VIEW, written here whenever it changes:
--   {owned = {count per tier}, dawns = Dawns called, strikes = matches struck (mod 1e6),
--    session = bumped when the state is replaced (a load, a new game, a debug state),
--    auto = the auto-buyer is unlocked and on (the lamplighter's wisp shows)}
-- The scene ramps the sky when dawns goes up and flashes the quay when strikes changes,
-- unless the session changed with them: then it only takes the new values.
-- The lamps lit per tier follow balance.json "diorama" (main.cpp reads that itself).
-- VIEW is presentation, not game state: Game.onSave removes it before every save, and
-- the scene keeps showing the last view it read until the next publish.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")

local Harbour = {}
Harbour.VIEW = "lamplit.view"

local last: any = nil -- what was published last
local session = 0

function Harbour.publish()
    local S = store.S
    if S == nil then
        return
    end
    local strikes = S.strikes % 1000000
    local auto = Econ.mods().autoBuyer and S.autoBuy == true
    local changed = last == nil or last.dawns ~= S.dawns or last.strikes ~= strikes or last.session ~= session or last.auto ~= auto
    if not changed then
        for i = 1, B.NT do
            if last.owned[i] ~= S.owned[i] then
                changed = true
                break
            end
        end
    end
    if changed then
        last = { owned = table.clone(S.owned), dawns = S.dawns, strikes = strikes, session = session, auto = auto }
        save.set(Harbour.VIEW, last)
    end
end

-- The state was replaced: the next publish carries the new values without effects.
function Harbour.newSession()
    session += 1
end

-- Takes VIEW out of the globals (before a save); the next publish writes it again.
function Harbour.withdraw()
    save.set(Harbour.VIEW, nil)
    last = nil
end

-- The globals were replaced (a load): publish again at the next call.
function Harbour.forget()
    last = nil
end

return Harbour

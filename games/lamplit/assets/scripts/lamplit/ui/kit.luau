-- LAMPLIT UI kit: colours, the widget registry and small helpers shared by the UI modules.
--
-- Kit.UI maps widget ids to nodes (filled by Kit.W while ui/build.luau builds the screen).
-- The setText / setEnabled / setShown helpers skip calls that change nothing, since the
-- screen is refreshed 10 times a second.

local store = require("scripts/lamplit/store")

local Kit = {}

Kit.C = {
    amber = "#ffb347",
    amberSoft = "#ffd59a",
    text = "#f3ead8",
    dim = "#8d96aa",
    faint = "#5d6578",
    row = "#101a2ee0",
    rowLocked = "#0a0f1a70",
    button = "#1c2a44",
    tabOn = "#3a2a14",
    good = "#a8e07a",
    ember = "#ff7a45",
}

Kit.UI = {} :: any -- id -> node (cleared, never replaced: other modules keep the table)
Kit.cache = {} :: any -- id -> last text / image set
local enabledCache = {}
local shownCache = {}

-- Screen state (not saved).
Kit.tab = "lamps"
Kit.toastTimer = 0
Kit.floatTimer = 0
Kit.confirmAction = nil :: (() -> ())?

-- Forgets every widget (before building the screen again).
function Kit.reset()
    table.clear(Kit.UI)
    table.clear(Kit.cache)
    table.clear(enabledCache)
    table.clear(shownCache)
end

-- A number in the player's notation.
function Kit.N(n)
    local S = store.S
    return fmt.number(n, S and S.notation or "short")
end

-- An amount of Glow, a price or a count: whole below a million ("97", not "97.8", so the
-- big number doesn't flicker through decimals); rates and multipliers use Kit.N.
function Kit.A(n)
    local b = big(n)
    if big.lt(b, 1e6) then
        b = b:floor()
    end
    return Kit.N(b)
end

-- "1 Ember", "2 Embers", "1.5K Embers".
function Kit.embers(n)
    n = big(n)
    return Kit.A(n) .. (big.eq(n, 1) and " Ember" or " Embers")
end

-- "a Candle Shelf", "an Oil Lamp".
function Kit.withArticle(name)
    return (string.find(name, "^[AEIOUaeiou]") and "an " or "a ") .. name
end

function Kit.pct(x)
    return Kit.N(big(x) * 100) .. "%"
end

function Kit.setText(id, text)
    if Kit.cache[id] ~= text then
        Kit.cache[id] = text
        Kit.UI[id]:setText(text)
    end
end

function Kit.setEnabled(id, on)
    if enabledCache[id] ~= on then
        enabledCache[id] = on
        Kit.UI[id]:setEnabled(on)
    end
end

-- Whether a widget was last set enabled (what the player sees).
function Kit.enabled(id)
    return enabledCache[id] ~= false
end

function Kit.setShown(id, on)
    if shownCache[id] ~= on then
        shownCache[id] = on
        Kit.UI[id]:setVisible(on)
    end
end

-- Creates a widget and remembers it by id.
function Kit.W(kind, props)
    local n = ui[kind](props)
    if props.id then
        Kit.UI[props.id] = n
    end
    return n
end

-- Icons and frames from tools/make_icons.py (assets/ui).
function Kit.icon(name, size, props: any?)
    local p = props or {}
    p.image = "ui/icon_" .. name .. ".png"
    p.width = size
    p.height = size
    p.blocksInput = false
    return Kit.W("image", p)
end

local ROW_FRAME = { image = "ui/row_frame.png", slice = 16, sliceScale = 0.75 }
function Kit.framed(props)
    for k, v in ROW_FRAME do
        props[k] = v
    end
    props.background = props.background or "#ffffffff"
    return props
end

function Kit.toast(text)
    Kit.setText("toast", text)
    Kit.UI.toast:show("slideUp", 0.2)
    Kit.toastTimer = 2.4
end

function Kit.confirm(title, body, okText, action)
    local UI = Kit.UI
    UI.confirmTitle:setText(title)
    UI.confirmBody:setText(body)
    UI.confirmOk:setText(okText)
    UI.confirmCancel:setVisible(true)
    Kit.confirmAction = action
    UI.confirm:show("fade", 0.15)
    UI.confirmCancel:focus() -- the safe choice for Enter / Space
end

-- A message with one OK button (the confirmation dialog without Cancel).
function Kit.notice(title, body)
    local UI = Kit.UI
    UI.confirmTitle:setText(title)
    UI.confirmBody:setText(body)
    UI.confirmOk:setText("OK")
    UI.confirmCancel:setVisible(false)
    Kit.confirmAction = nil
    UI.confirm:show("fade", 0.15)
    UI.confirmOk:focus()
end

-- A row of buttons where one is selected (tabs, buy amount, notation).
function Kit.highlight(prefix, values, selected)
    local C = Kit.C
    for _, v in values do
        local on = v == selected
        Kit.UI[prefix .. v]:set({ background = on and C.tabOn or C.button, hoverBackground = on and "#4a3618" or "#2a3d60", color = on and C.amber or C.text })
        local label = Kit.UI[prefix .. v .. "_label"]
        if label then
            label:set({ color = on and C.amber or C.text })
        end
    end
end

-- Hides the toast and the strike's "+X" when their time is up.
function Kit.tickTimers(dt)
    if Kit.toastTimer > 0 then
        Kit.toastTimer -= dt
        if Kit.toastTimer <= 0 then
            Kit.UI.toast:hide("fade", 0.4)
        end
    end
    if Kit.floatTimer > 0 then
        Kit.floatTimer -= dt
        if Kit.floatTimer <= 0 then
            Kit.UI.strikeFloat:hide("fade", 0.35)
        end
    end
end

return Kit

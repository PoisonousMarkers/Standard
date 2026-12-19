-- LAMPLIT UI: builds the screen (the engine's retained UI, built once; ui/refresh.luau
-- fills it in). The harbour is the stage: most of the screen, framed by the UI around its
-- edges. The Glow sits top centre over the sky, the Strike button bottom centre under the
-- quay, and the tabbed panel (smoky glass, foldable with H or its edge button) on the
-- right; "While you were away" and confirmations are modal.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Kit = require("scripts/lamplit/ui/kit")
local Actions = require("scripts/lamplit/ui/actions")
local Sound = require("scripts/lamplit/sound")

local C, W, icon, framed = Kit.C, Kit.W, Kit.icon, Kit.framed

local Build = {}

-- The picture for an upgrade: the lamp it brightens, else what kind of effect it has.
local EFFECT_ICONS = {
    strike_mult = "strike",
    strike_gps_pct = "strike",
    all_mult = "glow",
    start_glow = "glow",
    cost_mult = "upgrades",
    keep_upgrades = "upgrades",
    offline_cap_add = "moon",
    offline_efficiency_add = "moon",
    auto_buyer = "settings",
    ember_bonus_add = "ember",
    ember_gain_mult = "ember",
}
local function upgradeIcon(u, ember)
    local e = u.effects and u.effects[1]
    if e and e.target and B.GEN_INDEX[e.target] then
        return e.target
    end
    return (e and EFFECT_ICONS[e.type]) or (ember and "ember" or "upgrades")
end

local function tierRow(i)
    local g = B.GEN[i]
    return W("node", framed({
        id = "row_" .. i,
        direction = "row",
        align = "center",
        gap = 12,
        padding = { 10, 10, 12, 10 },
        children = {
            icon(g.id, 58, { id = "icon_" .. i }),
            W("node", {
                width = "fill",
                gap = 5,
                children = {
                    W("node", {
                        direction = "row",
                        align = "end",
                        gap = 10,
                        children = {
                            W("label", { id = "name_" .. i, text = g.name, fontSize = 23, bold = true, width = "fill" }),
                            W("label", { id = "share_" .. i, text = "", fontSize = 16, color = C.dim, tooltip = "Share of your Glow per second" }),
                            W("label", { id = "owned_" .. i, text = "0", fontSize = 23, bold = true, color = C.amber }),
                        },
                    }),
                    W("label", { id = "info_" .. i, text = "", fontSize = 17, color = C.dim, width = "fill" }),
                    W("node", {
                        id = "msrow_" .. i,
                        direction = "row",
                        align = "center",
                        gap = 10,
                        children = {
                            W("progress", { id = "ms_" .. i, width = "fill", height = 8 }),
                            W("label", { id = "msl_" .. i, text = "", fontSize = 15, color = C.dim, width = 160, textAlign = "right" }),
                        },
                    }),
                },
            }),
            W("button", {
                id = "buy_" .. i,
                text = "Buy",
                width = 176,
                height = 70,
                fontSize = 18,
                padding = { 8, 6 },
                tooltip = g.flavour,
                onClick = function()
                    Actions.buyTier(i)
                end,
            }),
        },
    }))
end

local function upgradeRow(u, ember)
    local prefix = ember and "eup_" or "up_"
    return W("node", framed({
        id = prefix .. u.id,
        direction = "row",
        align = "center",
        gap = 14,
        padding = { 10, 8, 10, 8 },
        children = {
            icon(upgradeIcon(u, ember), 44),
            W("node", {
                width = "fill",
                gap = 3,
                children = {
                    W("label", { text = u.name, fontSize = 21, bold = true }),
                    W("label", { text = u.description, fontSize = 16, color = C.dim, width = "fill" }),
                },
            }),
            W("button", {
                id = prefix .. "btn_" .. u.id,
                text = "",
                width = 160,
                height = 54,
                fontSize = 18,
                padding = { 8, 4 },
                onClick = function()
                    Actions.buyUpgrade(u, ember)
                end,
            }),
        },
    }))
end

local function statLine(id, label)
    return W("node", framed({
        direction = "row",
        align = "center",
        padding = { 16, 7 },
        children = {
            W("label", { text = label, fontSize = 20, color = C.dim, width = "fill" }),
            W("label", { id = id, text = "", fontSize = 20, bold = true, color = C.text }),
        },
    }))
end

local function tabButton(name, label, iconName)
    return W("button", {
        id = "tab_" .. name,
        text = "",
        width = "fill",
        height = 64,
        padding = { 4, 6, 4, 4 },
        justify = "center",
        align = "center",
        gap = 2,
        onClick = function()
            Actions.clickTab(name)
        end,
        children = {
            icon(iconName, 28),
            W("label", { id = "tab_" .. name .. "_label", text = label, fontSize = 16, bold = true }),
            -- Something new on the tab: an upgrade to buy, a Dawn worth calling.
            W("label", {
                id = "tab_" .. name .. "_badge",
                text = "",
                fontSize = 15,
                bold = true,
                color = "#1a1206",
                background = C.ember,
                radius = 9,
                padding = { 6, 1 },
                anchor = "topright", -- over the button's corner, out of the row
                offset = { 6, -6 },
                visible = false,
                blocksInput = false,
            }),
        },
    })
end

local function smallButton(id, label, width, onClick)
    return W("button", { id = id, text = label, width = width, height = 44, fontSize = 19, padding = { 6, 4 }, onClick = onClick })
end

local function heading(text, width)
    return W("label", { text = text, fontSize = 30, bold = true, color = C.text, width = width or "auto" })
end

local function card(children)
    return W("node", framed({ width = "fill", padding = { 18, 12 }, gap = 2, children = children }))
end

local function settingRow(children)
    return W("node", framed({ direction = "row", align = "center", gap = 8, padding = { 16, 10 }, children = children }))
end

-- One volume slider of the Sound card: label, slider, percentage.
local function volumeRow(key, label, tooltip)
    return W("node", {
        direction = "row",
        align = "center",
        gap = 14,
        tooltip = tooltip,
        children = {
            W("label", { text = label, fontSize = 20, color = C.dim, width = 120 }),
            W("slider", {
                id = "vol_" .. key,
                min = 0,
                max = 1,
                step = 0.05,
                showValue = false,
                value = Sound.settings[key],
                width = "fill",
                height = 30,
                onChange = function(v)
                    Actions.setSound(key, v)
                end,
            }),
            W("label", { id = "volv_" .. key, text = "", fontSize = 19, bold = true, color = C.amberSoft, width = 58, textAlign = "right" }),
        },
    })
end

local function soundCard()
    return W("node", framed({
        id = "soundCard",
        gap = 10,
        padding = { 16, 10, 16, 12 },
        children = {
            W("node", {
                direction = "row",
                align = "center",
                gap = 8,
                children = {
                    W("label", { text = "Sound", fontSize = 21, bold = true, width = "fill" }),
                    W("toggle", {
                        id = "muteToggle",
                        text = "Mute all",
                        value = Sound.settings.muted and 1 or 0,
                        fontSize = 19,
                        onChange = function(v)
                            Actions.setSound("muted", v >= 0.5)
                        end,
                    }),
                },
            }),
            volumeRow("master", "Master", "Everything at once"),
            volumeRow("music", "Music", "The night's slow music"),
            volumeRow("sfx", "Effects", "Matches, chimes, bells and buttons"),
            volumeRow("ambience", "Harbour", "Water, wind and creaking moorings"),
        },
    }))
end

local function backdrop(id, panel)
    return W("node", {
        id = id,
        anchor = "topleft",
        width = "100%",
        height = "100%",
        background = "#02040ab0",
        blocksInput = true,
        modal = true,
        visible = false,
        onBack = function()
            Kit.UI[id]:hide("fade")
        end,
        children = { panel },
    })
end

function Build.buildUi()
    -- A previous instance (hot reload) leaves its UI behind: start over.
    local old = ui.find("lamplit")
    if old then
        old:remove()
    end
    Kit.reset()
    Kit.panelShown = true

    local rows = {}
    for i = 1, B.NT do
        rows[i] = tierRow(i)
    end
    local upRows = {}
    for _, u in B.UPGRADES do
        table.insert(upRows, upgradeRow(u, false))
    end
    table.insert(upRows, W("label", { id = "upBought", text = "", fontSize = 17, color = C.faint, margin = { 4, 6, 4, 0 } }))
    local emberRows = {}
    for _, u in B.EMBER_UPS do
        table.insert(emberRows, upgradeRow(u, true))
    end

    W("node", {
        id = "lamplit",
        width = "100%",
        height = "100%",
        direction = "row",
        children = {
            -- The stage: the part of the screen the harbour fills. Everything on it hugs the
            -- edges (the Glow at the top, Strike at the bottom) so the middle stays the town's.
            W("node", {
                id = "stage",
                width = "fill",
                height = "100%",
                children = {
                    -- Night-blue fades behind the top and bottom UI, so the text reads over
                    -- the lit harbour without a box around it.
                    W("image", { image = "ui/shade_top.png", anchor = "topleft", width = "100%", height = 250, blocksInput = false }),
                    W("image", { image = "ui/shade_bottom.png", anchor = "bottomleft", width = "100%", height = 210, blocksInput = false }),
                    W("node", {
                        id = "brand",
                        anchor = "topleft",
                        offset = { 30, 26 },
                        gap = 2,
                        blocksInput = false,
                        children = {
                            W("image", { image = "ui/logo.png", width = 150, height = 42, preserveAspect = true, blocksInput = false }),
                            W("label", { text = "THE NIGHT HARBOUR", fontSize = 14, bold = true, color = C.faint, margin = { 2, 0, 0, 0 } }),
                        },
                    }),
                    -- Glow display, top centre over the sky.
                    W("node", {
                        id = "hud",
                        anchor = "top",
                        offset = { 0, 18 },
                        align = "center",
                        blocksInput = false,
                        children = {
                            W("node", {
                                direction = "row",
                                align = "center",
                                gap = 12,
                                children = {
                                    icon("glow", 66),
                                    W("label", { id = "glow", text = "0", fontSize = 72, bold = true, color = C.amber }),
                                    W("label", { text = "Glow", fontSize = 26, color = C.amberSoft, margin = { 0, 20, 0, 0 } }),
                                },
                            }),
                            W("label", { id = "rate", text = "", fontSize = 24, color = C.text, textAlign = "center" }),
                            W("node", {
                                id = "embersRow",
                                direction = "row",
                                align = "center",
                                gap = 8,
                                margin = { 0, 6, 0, 0 },
                                children = {
                                    icon("ember", 28),
                                    W("label", { id = "embersHud", text = "", fontSize = 19, color = C.ember }),
                                },
                            }),
                            -- What to do next, for a new player (ui/refresh.luau: hint).
                            W("label", {
                                id = "hint",
                                text = "",
                                fontSize = 19,
                                color = C.amberSoft,
                                textAlign = "center",
                                width = 600,
                                margin = { 0, 10, 0, 0 },
                                background = "#060a16a0",
                                radius = 10,
                                padding = { 14, 8 },
                                visible = false,
                            }),
                        },
                    }),
                    W("label", {
                        id = "toast",
                        anchor = "topleft",
                        offset = { 30, 112 },
                        text = "",
                        fontSize = 21,
                        color = C.amberSoft,
                        background = "#0a1020e0",
                        borderColor = "#ffb34760",
                        borderWidth = 1,
                        radius = 10,
                        padding = { 16, 8 },
                        visible = false,
                        blocksInput = false,
                    }),
                    -- Strike button, bottom centre under the quay, with the "+X" that floats
                    -- up from it (after it, so it is drawn over it while it slides up).
                    W("button", {
                        id = "strike",
                        anchor = "bottom",
                        offset = { 0, -30 },
                        width = 400,
                        height = 104,
                        fontSize = 29,
                        text = "Strike a match",
                        tooltip = "Click, or press Space, to make Glow by hand.",
                        padding = { 92, 8, 20, 8 },
                        onClick = Actions.strike,
                        children = { icon("strike", 62, { anchor = "left", offset = { -72, 0 } }) },
                    }),
                    W("label", { id = "strikeFloat", anchor = "bottom", offset = { 0, -172 }, text = "", fontSize = 32, bold = true, color = C.amber, visible = false, blocksInput = false }),
                    -- Folds the side panel away to watch the whole harbour (or H).
                    W("button", {
                        id = "panelToggle",
                        anchor = "right",
                        offset = { -10, 0 },
                        width = 34,
                        height = 110,
                        fontSize = 26,
                        padding = 0,
                        text = "›",
                        tooltip = "Hide the panel and watch the harbour (H)",
                        onClick = function()
                            Actions.togglePanel()
                        end,
                    }),
                },
            }),
            -- Side panel with the tabs: narrower than the stage, smoky glass at its edge.
            W("node", {
                id = "sideWrap",
                width = 680,
                height = "100%",
                padding = { 0, 20, 20, 20 },
                children = {
                    W("panel", {
                        id = "side",
                        image = "ui/panel_glass.png",
                        slice = 32,
                        sliceScale = 0.75,
                        background = "#ffffffff",
                        width = "fill",
                        height = "fill",
                        padding = 16,
                        gap = 12,
                        children = {
                            W("node", {
                                direction = "row",
                                gap = 6,
                                children = {
                                    tabButton("lamps", "Lamps", "street_lamp"),
                                    tabButton("upgrades", "Upgrades", "upgrades"),
                                    tabButton("dawn", "Dawn", "dawn"),
                                    tabButton("stats", "Stats", "stats"),
                                    tabButton("settings", "Settings", "settings"),
                                },
                            }),
                            -- Lamps
                            W("node", {
                                id = "page_lamps",
                                height = "fill",
                                gap = 12,
                                children = {
                                    W("node", {
                                        direction = "row",
                                        align = "center",
                                        gap = 8,
                                        children = {
                                            heading("Lamps", "fill"),
                                            W("label", { text = "Buy", fontSize = 19, color = C.dim, margin = { 0, 0, 6, 0 } }),
                                            smallButton("mode_1", "x1", 74, function()
                                                Actions.setBuyMode(1)
                                            end),
                                            smallButton("mode_10", "x10", 74, function()
                                                Actions.setBuyMode(10)
                                            end),
                                            smallButton("mode_100", "x100", 84, function()
                                                Actions.setBuyMode(100)
                                            end),
                                            smallButton("mode_0", "Max", 84, function()
                                                Actions.setBuyMode(0)
                                            end),
                                        },
                                    }),
                                    W("scroll", { id = "lampList", height = "fill", gap = 10, padding = { 0, 0, 12, 0 }, children = rows }),
                                },
                            }),
                            -- Upgrades
                            W("node", {
                                id = "page_upgrades",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    W("node", {
                                        direction = "row",
                                        align = "end",
                                        children = {
                                            heading("Upgrades", "fill"),
                                            W("label", { id = "upCount", text = "", fontSize = 19, color = C.dim }),
                                        },
                                    }),
                                    W("scroll", { id = "upList", height = "fill", gap = 8, padding = { 0, 0, 12, 0 }, children = upRows }),
                                },
                            }),
                            -- Dawn
                            W("node", {
                                id = "page_dawn",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    heading("Dawn"),
                                    W("label", {
                                        text = "When the night grows long, call the Dawn: Glow, lamps and this night's upgrades go out, and the night's Glow cools into <color=#ff7a45><b>Embers</b></color>. Embers, Ember upgrades and your stats stay, and every unspent Ember makes all lamps brighter, for good.",
                                        fontSize = 19,
                                        color = C.dim,
                                    }),
                                    W("node", {
                                        direction = "row",
                                        gap = 12,
                                        children = {
                                            card({
                                                W("node", { direction = "row", align = "center", gap = 8, children = {
                                                    icon("ember", 30),
                                                    W("label", { text = "Embers", fontSize = 18, color = C.dim }),
                                                } }),
                                                W("label", { id = "dawnEmbers", text = "", fontSize = 34, bold = true, color = C.ember }),
                                                W("label", { id = "dawnBonus", text = "", fontSize = 18, color = C.dim }),
                                            }),
                                            card({
                                                W("node", { direction = "row", align = "center", gap = 8, children = {
                                                    icon("dawn", 30),
                                                    W("label", { text = "Dawn now gives", fontSize = 18, color = C.dim }),
                                                } }),
                                                W("label", { id = "dawnGain", text = "", fontSize = 34, bold = true, color = C.amber }),
                                                W("label", { id = "dawnMult", text = "", fontSize = 18, color = C.dim }),
                                            }),
                                        },
                                    }),
                                    W("label", { id = "dawnRun", text = "", fontSize = 18, color = C.dim, textAlign = "center" }),
                                    W("label", { id = "dawnTip", text = "", fontSize = 18, color = C.amberSoft, textAlign = "center", visible = false }),
                                    W("button", {
                                        id = "dawnBtn",
                                        text = "Call the Dawn",
                                        height = 62,
                                        fontSize = 24,
                                        onClick = Actions.askDawn,
                                    }),
                                    W("node", {
                                        direction = "row",
                                        align = "end",
                                        margin = { 0, 6, 0, 0 },
                                        children = {
                                            W("label", { text = "Ember upgrades", fontSize = 24, bold = true, width = "fill" }),
                                            W("label", { text = "Spending Embers lowers your bonus", fontSize = 17, color = C.faint }),
                                        },
                                    }),
                                    W("scroll", { id = "emberList", height = "fill", gap = 8, padding = { 0, 0, 12, 0 }, children = emberRows }),
                                },
                            }),
                            -- Stats
                            W("node", {
                                id = "page_stats",
                                height = "fill",
                                gap = 7,
                                visible = false,
                                children = {
                                    heading("Stats"),
                                    statLine("st_rate", "Glow per second"),
                                    statLine("st_best", "Highest Glow per second"),
                                    statLine("st_run", "Glow this night"),
                                    statLine("st_bestRun", "Best night"),
                                    statLine("st_total", "Glow, all time"),
                                    statLine("st_strikes", "Matches struck"),
                                    statLine("st_strikeVal", "Glow per strike"),
                                    statLine("st_dawns", "Dawns called"),
                                    statLine("st_embers", "Embers earned"),
                                    statLine("st_runTime", "This night"),
                                    statLine("st_playTime", "Time lit, all time"),
                                    W("label", { text = "Lamps", fontSize = 20, bold = true, margin = { 0, 6, 0, 0 } }),
                                    W("label", { id = "st_lamps", text = "", fontSize = 18, color = C.dim }),
                                },
                            }),
                            -- Settings
                            W("node", {
                                id = "page_settings",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    heading("Settings"),
                                    settingRow({
                                        W("label", { text = "Number notation", fontSize = 21, width = "fill" }),
                                        smallButton("not_short", "1.23M", 110, function()
                                            Actions.setNotation("short")
                                        end),
                                        smallButton("not_sci", "1.23e6", 110, function()
                                            Actions.setNotation("sci")
                                        end),
                                        smallButton("not_eng", "1.23e6 eng", 140, function()
                                            Actions.setNotation("eng")
                                        end),
                                    }),
                                    soundCard(),
                                    W("node", {
                                        id = "autoRow",
                                        visible = false,
                                        children = {
                                            settingRow({
                                                W("toggle", {
                                                    id = "autoToggle",
                                                    text = "Auto-buyer: buys the best-value lamp every second",
                                                    width = "fill",
                                                    fontSize = 21,
                                                    onChange = function(v)
                                                        store.S.autoBuy = v >= 0.5
                                                    end,
                                                }),
                                            }),
                                        },
                                    }),
                                    settingRow({
                                        W("label", { text = "Autosaves every " .. B.raw.autosave_seconds .. " s and when you quit.", fontSize = 21, width = "fill" }),
                                        smallButton("saveNow", "Save now", 150, Actions.saveNow),
                                    }),
                                    settingRow({ W("label", { id = "offlineInfo", text = "", fontSize = 21, width = "fill" }) }),
                                    settingRow({
                                        W("label", { text = "Start over from the first match.", fontSize = 21, color = C.dim, width = "fill" }),
                                        smallButton("reset", "Reset", 150, Actions.askReset),
                                    }),
                                },
                            }),
                        },
                    }),
                },
            }),
            -- "While you were away" popup.
            backdrop(
                "away",
                W("panel", {
                    anchor = "center",
                    offset = { -340, 0 }, -- over the middle of the harbour, left of the panel
                    width = 640,
                    padding = { 40, 32 },
                    gap = 14,
                    children = {
                        W("node", { direction = "row", justify = "center", children = { icon("moon", 84) } }),
                        W("label", { text = "While you were away", fontSize = 34, bold = true, color = C.amber, textAlign = "center" }),
                        W("label", { id = "awayBody", text = "", fontSize = 22, textAlign = "center" }),
                        W("label", { id = "awayGain", text = "", fontSize = 48, bold = true, color = C.amber, textAlign = "center" }),
                        W("label", { id = "awayNote", text = "", fontSize = 18, color = C.dim, textAlign = "center" }),
                        W("button", {
                            id = "awayOk",
                            text = "Back to the lamps",
                            height = 58,
                            margin = { 0, 8, 0, 0 },
                            onClick = function()
                                Kit.UI.away:hide("fade")
                            end,
                        }),
                    },
                })
            ),
            -- Confirmation dialog.
            backdrop(
                "confirm",
                W("panel", {
                    anchor = "center",
                    width = 600,
                    padding = { 36, 28 },
                    gap = 14,
                    children = {
                        W("label", { id = "confirmTitle", text = "", fontSize = 30, bold = true, color = C.amber }),
                        W("label", { id = "confirmBody", text = "", fontSize = 21 }),
                        W("node", {
                            direction = "row",
                            gap = 12,
                            margin = { 0, 8, 0, 0 },
                            children = {
                                W("button", {
                                    id = "confirmCancel",
                                    text = "Cancel",
                                    width = "fill",
                                    height = 54,
                                    onClick = function()
                                        Kit.UI.confirm:hide("fade")
                                    end,
                                }),
                                W("button", {
                                    id = "confirmOk",
                                    text = "OK",
                                    width = "fill",
                                    height = 54,
                                    onClick = function()
                                        Kit.UI.confirm:hide("fade")
                                        local f = Kit.confirmAction
                                        Kit.confirmAction = nil
                                        if f then
                                            f()
                                        end
                                    end,
                                }),
                            },
                        }),
                    },
                })
            ),
        },
    })
    Actions.selectTab(Kit.tab)
    Actions.setBuyMode(store.S.buyMode)
    Actions.setNotation(store.S.notation)
end

return Build

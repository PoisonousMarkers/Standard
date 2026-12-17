-- LAMPLIT: where the game state lives while the game runs.
--
-- Module values are cached per ScriptEngine and survive hot reloads of the files that
-- require them, so what is kept here outlives a reload of game.luau or of any module
-- that changed (a changed file is loaded again, but this one is not). Keep this file
-- tiny and stable: editing it resets the running game to its last save.
--
--   store.S          the game state (Econ.newState() shape); nil until the game starts
--   store.started    the game has started once in this process (load / migration done)
--   store.mode       "play" | "selftest" | "debug" (from main.cpp, read once)
--   store.debugState the debug state's name ("late/upgrades/sci"), mode "debug" only
--   store.saveBlocked  true: the slot holds a newer version's save, never write it

return { S = nil :: any, started = false, mode = "play", debugState = "" }

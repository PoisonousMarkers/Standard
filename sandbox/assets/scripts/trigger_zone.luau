-- A sensor volume: counts the bodies inside, lights the pad under it, logs and
-- plays a sound when something enters.
local Zone = {}

local IDLE = vec3(0.25, 0.3, 0.4)
local ACTIVE = vec3(1.0, 0.75, 0.2)

function Zone.start(self)
    self.inside = 0
    self.pad = world.find("Pad")
    if self.pad then self.pad:setColor(IDLE) end
end

function Zone.onContact(self, other, event)
    if event.type == "begin" then
        self.inside += 1
        log.info(`{other:name()} entered the zone ({self.inside} inside)`)
        audio.play("sounds/blip.wav", 0.4, 0.8 + 0.1 * self.inside)
    else
        -- `other` may already be destroyed here: don't call its methods without other:valid().
        self.inside = math.max(self.inside - 1, 0)
    end
    if self.pad and self.pad:valid() then
        self.pad:setColor(self.inside > 0 and ACTIVE or IDLE)
    end
end

return Zone

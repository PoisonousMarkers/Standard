-- Spins the entity around Y and bobs it up and down around where it was placed.
-- Each entity that uses this file gets its own `self`.
local Spinner = {}

function Spinner.start(self)
    -- "x = x or default" keeps the value when the file is hot reloaded.
    self.home = self.home or self.entity:position()
    self.angle = self.angle or 0
    self.speed = 90          -- degrees per second: edit while the sandbox runs
    self.height = 0.4        -- metres
    self.phase = self.home.x -- so neighbours are out of step
end

function Spinner.fixedUpdate(self, dt)
    self.angle = (self.angle + self.speed * dt) % 360
    local bob = math.sin(time.now() * 2 + self.phase) * self.height
    self.entity:setPosition(self.home + vec3(0, bob, 0))
    self.entity:setEuler(vec3(0, self.angle, 0))
end

return Spinner

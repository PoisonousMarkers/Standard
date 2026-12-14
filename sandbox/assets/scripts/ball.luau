-- A thrown ball: removes itself after a while or when it falls off the floor.
local Ball = {}

function Ball.start(self)
    self.age = self.age or 0
end

function Ball.fixedUpdate(self, dt)
    self.age += dt
    if self.age > 9 or self.entity:position().y < -5 then
        self.entity:destroy() -- deferred to the end of the frame
    end
end

return Ball

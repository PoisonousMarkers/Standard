-- Throws a ball every few seconds, and at once when Space is pressed. The balls are
-- made here: entity, mesh, rigid body, shape and their own script (ball.luau).
local Spawner = {}

local COLORS = { vec3(0.95, 0.55, 0.25), vec3(0.35, 0.65, 0.95), vec3(0.55, 0.85, 0.45), vec3(0.9, 0.8, 0.35) }

function Spawner.start(self)
    self.timer = self.timer or 0.5
    self.count = self.count or 0
    self.interval = 1.5
end

function Spawner.throw(self)
    self.count += 1
    local ball = world.create("Ball", self.entity:position() + vec3(0.9, 0.3, 0))
    ball:setScale(0.45)
    ball:addMesh("sphere", COLORS[self.count % #COLORS + 1])
    ball:addRigidBody("dynamic", { mass = 2, restitution = 0.5, continuous = true })
    ball:addSphereShape(0.5) -- scales with the entity
    ball:addScript("scripts/ball.luau")
    -- A slightly different throw every time, without random numbers (so headless
    -- captures are reproducible).
    local side = math.sin(self.count * 1.7) * 1.2
    physics.setLinearVelocity(ball, vec3(5.5, 5.5, side))
end

function Spawner.fixedUpdate(self, dt)
    self.timer -= dt
    if self.timer <= 0 or input.pressed("Space") then
        self.timer = self.interval
        self:throw()
    end
end

return Spawner

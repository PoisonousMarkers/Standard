-- The door of scenes/cutscene_demo.scene.json. The intro timeline's Event track calls
-- open(self, arg) at 4.5 s; arg is "slow" or "fast".
local Door = {}

function Door.start(self)
    self.angle = 0      -- degrees, 0 = closed
    self.target = 0
    self.speed = 0      -- degrees per second while opening
end

-- Called by the timeline (cinematic/Timeline.h, Event track).
function Door.open(self, arg)
    self.target = 100
    self.speed = if arg == "fast" then 240 else 60
    log.info(`door opening ({arg})`)
end

function Door.update(self, dt)
    if self.angle < self.target then
        self.angle = math.min(self.angle + self.speed * dt, self.target)
        self.entity:setEuler(vec3(0, -self.angle, 0))
    end
end

return Door

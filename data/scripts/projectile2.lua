local C = {}

function C:init(unit)
  self.unit = unit
  self.controllers = {}
  local ctrl = require("controllers/projectile")(unit)
  table.insert(self.controllers, ctrl)
end

function C:onUpdate()
  for _, c in ipairs(self.controllers) do
    c:onUpdate()
  end
end

function C:onCollide(other, collisions)
  if collisions and collisions[1] and collisions[1].collisionCenter then
    game:spawn("units/small_spark", "expl", collisions[1].collisionCenter)
  end
end

return newInstance(C)
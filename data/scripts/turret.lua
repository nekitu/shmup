local C = {}

function C:init(unit)
  self.unit = unit
  self.dead = false
end

function C:onUpdate()
  if self.dead then return end
  if not self.unit.root then return end

  local w = self.unit:findWeapon("gun1")

  if w and self.unit.appeared then
    w.active = true
  end

  if self.unit.health <= 0 then
    self.dead = true
    self.unit.deleteMeNow = true
    local unit = game:spawn("units/turret_expl", "expl2", self.unit.root.position)
    if unit then
      unit.layerIndex = self.unit.layerIndex
    end
    game:shakeCamera(Vec2(2, 2), 0.5, 70)
    game:fadeScreen(Color(1,1,1,0), Color(1,1,1,1), 0.1, true, 1)
  end
end

function C:onCollide(other, colPairs)
end

return newInstance(C)


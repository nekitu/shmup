local C = {}

function C:init(unit)
  self.unit = unit
end

function C:onAppeared()
  local w = self.unit:findWeapon("gun1")
  if w then
    w.active = true
  end
end

function C:onUpdate()
  local w = self.unit:findWeapon("gun1")
  if not w then return end

  self.unit.root:setFrameAnimationFromAngle(w.angle)

  if self.unit.health == 0 then
    self.unit.deleteMeNow = true
    local unit = game:spawn("units/turret_expl", "expl2", self.unit.root.position)
    unit.layerIndex = self.unit.layerIndex
    game:shakeCamera(Vec2(1, 1), 0.2, 30)
  end
end

function C:onCollide(other, cols)
end

return newInstance(C)

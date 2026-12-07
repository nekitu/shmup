local C = {}

function C:init(unit)
  self.unit = unit
end

function C:onUpdate()
end

function C:onAppeared()
  self.unit:setAnimation("curve")
end

return newInstance(C)

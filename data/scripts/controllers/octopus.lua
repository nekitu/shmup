local C = {}

function C:init(unit)
  self.unit = unit
end

function C:setup(params)
  self.tentacles = {}
  self.time = 0
  self.speed = params:getFloat("speed", 18)
  self.stopDistance = params:getFloat("stopDistance", 28)

  for t = 0, 7 do
    local tentacle = { segments = {}, baseRotations = {}, phase = t * math.pi / 4 }

    for s = 0, 2 do
      local sprite = self.unit:findSprite("tentacle_" .. t .. "_" .. s)

      if sprite then
        table.insert(tentacle.segments, sprite)
        table.insert(tentacle.baseRotations, sprite.rotation)
      end
    end

    table.insert(self.tentacles, tentacle)
  end
end

function C:onUpdate()
  local root = self.unit.root

  if not root then return end
  if not self.movePosition then self.movePosition = root.position:getCopy() end

  self.time = self.time + game.deltaTime

  local player = game:player1()

  if player and player.appeared and player.root then
    local target = game:screenToWorld(player.boundingBox:center(), self.unit.layerIndex)
    local delta = target - self.movePosition
    local distance = delta:getLength()

    if distance > self.stopDistance then
      local direction = delta:getNormalized()
      self.movePosition:add(direction:mulScalarReturn(self.speed * game.deltaTime))
    end
  end

  root.position.x = self.movePosition.x
  root.position.y = self.movePosition.y + math.sin(self.time * 2) * 6
  root.rotation = math.sin(self.time * 1.5) * 8

  for t, tentacle in ipairs(self.tentacles) do
    for s, sprite in ipairs(tentacle.segments) do
      local amplitude = 8 + s * 10
      sprite.rotation = tentacle.baseRotations[s] + math.sin(self.time * 2.2 + tentacle.phase + s * 0.8) * amplitude
    end
  end
end

function C:onSerialize(data)
  data.unitId = self.unit.id
end

function C:onDeserialize(data)
  self.unit = unitFromId(data.unitId)
end

return newInstance(C)

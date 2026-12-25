local C = {}

function C:init(unit)
  self.unit = unit
  self.dead = false
end

function C:onUpdate()
  if self.dead then return end

  local psys = game:findUnitByName("particles")

  if psys and self.unit.root then
    psys.root.position = game:screenToWorld(self.unit.root.position, self.unit.layerIndex)
  end

  if self.unit.appeared and self.unit.health <= 0 then
    self.dead = true
    self.unit.speed = 0

    if self.unit.root then
      local explosion = game:spawn("units/turret_expl", "player_explosion", self.unit.root.position:getCopy())

      if explosion then
        explosion.layerIndex = self.unit.layerIndex
      end
    end

    self.unit:hideAllSprites()
    self.unit:disableAllWeapons()
    game:setScreenActive("game_over", true)
    game.pauseGame = true
  end
end

return newInstance(C)
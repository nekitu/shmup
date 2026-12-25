local C = {}

function C:init(unit)
  self.unit = unit
  self.phase = 0
  self.dead = false
  self.introDone = false
  self.time = 0
  self.introTime = 0
  self.guns = { "gunLeft", "gunRight" }
  self.turrets = { "bigTurretLeft", "bigTurretRight", "smallTurretLeft", "smallTurretRight" }

  local params = unit.unitResource.parameters
  self.targetY = params:getFloat("targetY", 108)
  self.swayWidth = params:getFloat("swayWidth", 4)
  self.swayHeight = params:getFloat("swayHeight", 3)
  self.swaySpeed = params:getFloat("swaySpeed", 1.2)
  self.phase2SpeedScale = params:getFloat("phase2SpeedScale", 1.6)
  self.entryTime = params:getFloat("entryTime", 1.6)
  self.resumeCameraSpeed = params:getFloat("resumeCameraSpeed", 30)
end

function C:updateGuns()
  if self.dead or not self.introDone then return end

  for _, name in ipairs(self.turrets) do
    local weapon = self.unit:findWeapon(name)
    if weapon then weapon.active = true end
  end

  for _, name in ipairs(self.guns) do
    local weapon = self.unit:findWeapon(name)
    if weapon then weapon.active = true end
  end

  local gunSpiral = self.unit:findWeapon("gunSpiral")
  if gunSpiral then gunSpiral.active = self.phase >= 1 end
end

function C:onStageChange(oldStage, newStage)
  if newStage == "stage0" then
    self.phase = 0
    self:updateGuns()
  elseif newStage == "stage1" then
    self.phase = 1
    self:updateGuns()
  end
end

function C:onAppeared()
  local cam = game.cameraState
  cam.speed = 0
  cam.animatingSpeed = false

  self.entryFrom = self.unit.root.position:getCopy()
  self.time = 0
  self.introTime = 0
end

function C:aimTurrets()
  local player = game:player1()
  if not player or not player.root then return end

  local target = player.root.rect:center()

  for _, name in ipairs(self.turrets) do
    local spr = self.unit:findSprite(name)
    if spr then
      local pos = spr.rect:center()
      local dx = target.x - pos.x
      local dy = target.y - pos.y

      if dx ~= 0 or dy ~= 0 then
        spr.rotation = -math.deg(math.atan(dx, dy))
      end
    end
  end
end

function C:onUpdate()
  if not self.unit.appeared or not self.unit.root then return end
  if self.dead then return end

  if self.unit.health <= 0 then
    self:onDefeated()
    return
  end

  local dt = game.deltaTime
  local cam = game.cameraState
  local root = self.unit.root
  local targetX = gfx.videoWidth / 2 - cam.position.x
  local targetY = self.targetY - cam.position.y

  if not self.introDone then
    self.introTime = self.introTime + dt
    local t = math.min(self.introTime / self.entryTime, 1)
    local eased = t * t * (3 - 2 * t)
    root.position.x = self.entryFrom.x + (targetX - self.entryFrom.x) * eased
    root.position.y = self.entryFrom.y + (targetY - self.entryFrom.y) * eased

    if t >= 1 then
      self.introDone = true
      self:updateGuns()
    end

    return
  end

  self.time = self.time + dt
  local swaySpeed = self.swaySpeed * (1 + self.phase * (self.phase2SpeedScale - 1))
  root.position.x = targetX + math.sin(self.time * swaySpeed) * self.swayWidth
  root.position.y = targetY + math.sin(self.time * 2) * self.swayHeight

  self:aimTurrets()
end

function C:onDefeated()
  if self.dead then return end

  self.dead = true
  local position = self.unit.root.position:getCopy()
  local explosion = game:spawn("units/turret_expl", "boss_expl2", position)
  explosion.layerIndex = self.unit.layerIndex
  game:shakeCamera(Vec2(10, 10), 3, 200)
  self.unit:hideAllSprites()
  self.unit:disableAllWeapons()
  game:animateCameraSpeed(self.resumeCameraSpeed, 0.6)
  game:changeMusic("music/gui.wav")
end

return newInstance(C)

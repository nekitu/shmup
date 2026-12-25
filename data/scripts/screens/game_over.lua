local C = {}

function C:init()
end

function C:onUpdate(deltaTime)
end

function C:onRender()
  if not self.fnt then return end
  gfx:setupColor(Color.black, ColorMode_Add)
  gfx:drawText(self.fnt, Vec2(84, 140), "GAME OVER")
end

function C:onActivate()
  self.fnt = game:loadFont("fonts/small8x8")
end

function C:onDeactivate()
end

return newInstance(C)

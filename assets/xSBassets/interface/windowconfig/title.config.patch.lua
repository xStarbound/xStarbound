-- Replace the bottom-right cog button ("mods") with vanilla-style right-side
-- buttons sloped `/` along the moon horizon for Saves, Workshop, and Mod Manager.
function patch(config)
  if type(config.mainMenuButtons) ~= "table" then
    return config
  end

  local hasMods = false
  local hasWorkshop = false
  local hasSaves = false

  for _, btn in ipairs(config.mainMenuButtons) do
    if btn.key == "mods" then
      btn.button = "/interface/title/modmanager.png"
      btn.hover = "/interface/title/modmanagerover.png"
      btn.offset = {-156, 10}
      btn.rightAnchored = true
      hasMods = true
    elseif btn.key == "workshop" then
      hasWorkshop = true
    elseif btn.key == "saves" then
      hasSaves = true
    end
  end

  if not hasMods then
    table.insert(config.mainMenuButtons, {
      key = "mods",
      button = "/interface/title/modmanager.png",
      hover = "/interface/title/modmanagerover.png",
      offset = {-156, 10},
      rightAnchored = true
    })
  end

  if not hasWorkshop then
    table.insert(config.mainMenuButtons, {
      key = "workshop",
      button = "/interface/title/workshop.png",
      hover = "/interface/title/workshopover.png",
      offset = {-131, 35},
      rightAnchored = true
    })
  end

  if not hasSaves then
    table.insert(config.mainMenuButtons, {
      key = "saves",
      button = "/interface/title/saves.png",
      hover = "/interface/title/savesover.png",
      offset = {-106, 60},
      rightAnchored = true
    })
  end

  return config
end

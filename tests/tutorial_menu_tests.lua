-- The production menu script against a small widget model.
local function element(id)
    local out = {id = id, events = {}}
    function out:dispatchEventToRoot(event) table.insert(self.events, event.name) end
    function out:getFirstDescendentById(name)
        self.label = self.label or {setText = function(label, text) label.text = text end}
        return name == 'text_label' and self.label or nil
    end
    return out
end
local function newmenu(title)
    local menu = {title = title, buttons = {}, list = {}}
    function menu.list:removeElement(button) table.remove(menu.buttons) end
    function menu.list:insertElement(button, index) table.insert(menu.buttons, index, button) end
    function menu:AddButton(_, action)
        local button = element()
        button.action = action
        table.insert(self.buttons, button)
        return button
    end
    function menu:AddBackButton() self.back = true end
    return menu
end

local calls, vr, played = {}, true, nil
Engine = {
    InFrontend = function() return false end,
    ToUpperCase = string.upper,
    TogglePause = function() table.insert(calls, 'toggle') end
}
local pausecallback
LUI = {
    MenuBuilder = {types = {}, registerType = function(name, build) LUI.MenuBuilder.types[name] = build end},
    MenuTemplate = {spMenuOffset = 0, new = function(_, options) return newmenu(options.menu_title) end},
    Options = {InitScrollingList = function() end},
    FlowManager = {
        RequestAddMenu = function(_, name) table.insert(calls, name) end,
        RequestCloseAllMenus = function() table.insert(calls, 'close') end
    },
    onmenuopen = function(name, callback)
        assert(name == 'sp_pause_menu')
        pausecallback = callback
    end
}
vr_tutorials = {
    available = function() return vr end,
    title = function() return 'VR tutorials' end,
    categories = function() return {'Basics', 'Weapons'} end,
    lessons = function(category) return category == 1 and {'Knife'} or {'M240', 'Revolver'} end,
    play = function(category, lesson)
        played = category .. ':' .. lesson
        return lesson < 2 or category == 2
    end
}
dofile('src/client/resources/ui_scripts/tutorials.lua')

local pause = newmenu('Paused')
for i = 1, 3 do pause:AddButton('native') end
pausecallback({getFirstChild = function() return pause end})
assert(#pause.buttons == 4 and pause.buttons[2].label.text == 'VR TUTORIALS', 'the entry stands below Resume')
pause.buttons[2].action()
assert(calls[1] == 'vr_tutorials_menu')

local top = LUI.MenuBuilder.types.vr_tutorials_menu()
assert(top.title == 'VR tutorials' and #top.buttons == 2 and top.back)
top.buttons[2].action()
assert(calls[2] == 'vr_tutorials_2')

local weapons = LUI.MenuBuilder.types.vr_tutorials_2()
assert(weapons.title == 'Weapons' and #weapons.buttons == 2 and weapons.buttons[2].label.text == 'REVOLVER')
local chosen = element()
weapons.buttons[2].action(chosen, {})
assert(played == '2:2', 'the lesson of this category plays')
assert(calls[3] == 'close' and calls[4] == 'toggle' and chosen.events[1] == 'toggle_pause_off', 'the game resumes')

vr_tutorials.play = function() return false end
weapons.buttons[1].action(chosen, {})
assert(#calls == 4, 'an unknown lesson leaves the menu open')

vr = false
local flat = newmenu('Paused')
pausecallback({getFirstChild = function() return flat end})
assert(#flat.buttons == 0, 'no entry without VR')

Engine.InFrontend = function() return true end
vr_tutorials, LUI = nil, nil
dofile('src/client/resources/ui_scripts/tutorials.lua') -- Nothing to do in the main menu.

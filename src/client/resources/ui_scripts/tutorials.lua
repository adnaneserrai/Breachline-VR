-- "VR tutorials" in the pause menu: categories, then the lessons of one of them.
-- Choosing a lesson closes the menu, because the demonstration is drawn in the world.
if Engine.InFrontend() then
    return
end

local function settext(button, text)
    local label = button:getFirstDescendentById("text_label")
    if label then
        label:setText(Engine.ToUpperCase(text))
    end
end

-- The game leaves the pause from any depth of the menu in this order.
local function resume(element)
    LUI.FlowManager.RequestCloseAllMenus(element)
    Engine.TogglePause()
    element:dispatchEventToRoot({
        name = "toggle_pause_off"
    })
end

local function page(root, title, entries, action)
    local menu = LUI.MenuTemplate.new(root, {
        menu_title = title,
        exclusiveController = 0,
        menu_width = 400,
        menu_top_indent = LUI.MenuTemplate.spMenuOffset,
        showTopRightSmallBar = true,
        uppercase_title = true
    })
    for i = 1, #entries do
        settext(menu:AddButton("", function(element, event)
            action(i, element, event)
        end), entries[i])
    end
    LUI.Options.InitScrollingList(menu.list, nil, {
        rows = 12
    })
    menu:AddBackButton()
    return menu
end

local function categorymenu(category)
    return "vr_tutorials_" .. category
end

local categories = vr_tutorials.categories()
for category = 1, #categories do
    LUI.MenuBuilder.registerType(categorymenu(category), function(root)
        return page(root, vr_tutorials.categories()[category], vr_tutorials.lessons(category), function(lesson, element)
            if vr_tutorials.play(category, lesson) then
                resume(element)
            end
        end)
    end)
end

LUI.MenuBuilder.registerType("vr_tutorials_menu", function(root)
    return page(root, vr_tutorials.title(), vr_tutorials.categories(), function(category)
        LUI.FlowManager.RequestAddMenu(nil, categorymenu(category))
    end)
end)

LUI.onmenuopen("sp_pause_menu", function(element)
    local menu = element:getFirstChild()
    if not vr_tutorials.available() or not menu or not menu.list then
        return
    end
    local button = menu:AddButton("", function()
        LUI.FlowManager.RequestAddMenu(nil, "vr_tutorials_menu")
    end)
    settext(button, vr_tutorials.title())
    -- Below "Resume".
    menu.list:removeElement(button)
    menu.list:insertElement(button, 2)
end)

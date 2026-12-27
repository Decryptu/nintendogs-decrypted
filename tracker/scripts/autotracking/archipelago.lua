local ITEM_MAPPING = {
    [5400001] = { "disc_permit", "consumable" },
    [5400002] = { "agility_permit", "consumable" },
    [5400003] = { "obedience_permit", "consumable" },
    [5400004] = { "flying_disc", "toggle" },
    [5400005] = { "trick_book", "consumable" },
    [5400010] = { "breed_unlock", "consumable" },
}

local LOCATION_MAPPING = {
    [5401000] = "@Disc Park/Disc Beginner Gold/Gold Trophy",
    [5401001] = "@Disc Park/Disc Open Gold/Gold Trophy",
    [5401002] = "@Disc Park/Disc Expert Gold/Gold Trophy",
    [5401003] = "@Disc Park/Disc Master Gold/Gold Trophy",
    [5401004] = "@Disc Park/Disc Championship Gold/Gold Trophy",
    [5401010] = "@Agility Arena/Agility Beginner Gold/Gold Trophy",
    [5401011] = "@Agility Arena/Agility Open Gold/Gold Trophy",
    [5401012] = "@Agility Arena/Agility Expert Gold/Gold Trophy",
    [5401013] = "@Agility Arena/Agility Master Gold/Gold Trophy",
    [5401014] = "@Agility Arena/Agility Championship Gold/Gold Trophy",
    [5401020] = "@Obedience Theater/Obedience Beginner Gold/Gold Trophy",
    [5401021] = "@Obedience Theater/Obedience Open Gold/Gold Trophy",
    [5401022] = "@Obedience Theater/Obedience Expert Gold/Gold Trophy",
    [5401023] = "@Obedience Theater/Obedience Master Gold/Gold Trophy",
    [5401024] = "@Obedience Theater/Obedience Championship Gold/Gold Trophy",
    [5403000] = "@Home/Master Trick: Call Dog/Trick Mastery",
    [5403001] = "@Home/Master Trick: Sit/Trick Mastery",
    [5403002] = "@Home/Master Trick: Shake/Trick Mastery",
    [5403003] = "@Home/Master Trick: Lie Down/Trick Mastery",
    [5403004] = "@Home/Master Trick: Roll Over/Trick Mastery",
    [5403005] = "@Home/Master Trick: Spin/Trick Mastery",
    [5403006] = "@Home/Master Trick: Jump/Trick Mastery",
    [5403007] = "@Home/Master Trick: Speak/Trick Mastery",
    [5403008] = "@Home/Master Trick: Play Dead/Trick Mastery",
    [5403009] = "@Home/Master Trick: Beg/Trick Mastery",
    [5404000] = "@Home/Trainer Points: 1000/Milestone",
    [5404001] = "@Home/Trainer Points: 2000/Milestone",
    [5404002] = "@Home/Trainer Points: 4000/Milestone",
    [5404003] = "@Home/Trainer Points: 8000/Milestone",
    [5404004] = "@Home/Trainer Points: 14000/Milestone",
    [5404005] = "@Home/Trainer Points: 20000/Milestone",
    [5404100] = "@Supplies Shop/First Toy Purchase/Milestone",
    [5404101] = "@Supplies Shop/First Accessory Purchase/Milestone",
    [5404102] = "@Supplies Shop/First Record Purchase/Milestone",
    [5404103] = "@Supplies Shop/Gourmet Food Restock/Milestone",
    [5404104] = "@Supplies Shop/First Interior Renovation/Milestone",
    [5404105] = "@Supplies Shop/VIP Kennel Member/Milestone",
}

for i = 1, 15 do
    LOCATION_MAPPING[5402000 + i] = "@Neighborhood Walk/Walk Present #" .. tostring(i) .. "/Present Box"
end

local CUR_INDEX = -1

local function onClear(slot_data)
    CUR_INDEX = -1
    for _, v in pairs(ITEM_MAPPING) do
        local obj = Tracker:FindObjectForCode(v[1])
        if obj then
            if v[2] == "toggle" then obj.Active = false else obj.AcquiredCount = 0 end
        end
    end
    for _, loc in pairs(LOCATION_MAPPING) do
        local obj = Tracker:FindObjectForCode(loc)
        if obj then obj.AvailableChestCount = obj.ChestCount end
    end
end

local function onItem(index, item_id, item_name, player_number)
    if index <= CUR_INDEX then return end
    CUR_INDEX = index
    local v = ITEM_MAPPING[item_id]
    if not v then return end
    local obj = Tracker:FindObjectForCode(v[1])
    if not obj then return end
    if v[2] == "toggle" then
        obj.Active = true
    else
        obj.AcquiredCount = obj.AcquiredCount + 1
    end
end

local function onLocation(location_id, location_name)
    local loc = LOCATION_MAPPING[location_id]
    if not loc then return end
    local obj = Tracker:FindObjectForCode(loc)
    if obj then obj.AvailableChestCount = 0 end
end

Archipelago:AddClearHandler("nintendogs_clear", onClear)
Archipelago:AddItemHandler("nintendogs_item", onItem)
Archipelago:AddLocationHandler("nintendogs_location", onLocation)

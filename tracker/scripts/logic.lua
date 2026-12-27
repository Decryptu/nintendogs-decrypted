function count_item(code)
    local obj = Tracker:FindObjectForCode(code)
    if not obj then return 0 end
    if obj.Type == "toggle" then
        return obj.Active and 1 or 0
    end
    return obj.AcquiredCount or 0
end

function can_disc(tier)
    local t = tonumber(tier) or 1
    return count_item("disc_permit") >= t and count_item("flying_disc") >= 1
end

function can_agility(tier)
    local t = tonumber(tier) or 1
    return count_item("agility_permit") >= t
end

function can_obedience(tier)
    local t = tonumber(tier) or 1
    return count_item("obedience_permit") >= t
end

function has_trick_book()
    return count_item("trick_book") >= 1
end

function has_permits(needed)
    local n = tonumber(needed) or 1
    local total = count_item("disc_permit") + count_item("agility_permit") + count_item("obedience_permit")
    return total >= n
end

function can_walk(needed)
    local n = tonumber(needed) or 1
    local total = count_item("disc_permit") + count_item("agility_permit")
                + count_item("obedience_permit") + count_item("trick_book")
    return total >= n
end

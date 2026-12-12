-- LUA Script - precede every function and global member with lowercase name of script + '_main'
-- Disarm Zone v3
-- DESCRIPTION: Will allow to disarm all weapons player has when entering in this zone then destroy the zone.
-- DESCRIPTION: Attach to a trigger Zone
-- DESCRIPTION: [PROMPT_TEXT$="All Weapons Removed"]
-- DESCRIPTION: [ZONEHEIGHT=100(0,1000)]
-- DESCRIPTION: [SpawnAtStart!=1] if unchecked use a switch or other trigger to spawn this zone
-- DESCRIPTION: <Sound0> for when entering the zone

local disarm_zone 			= {}
local prompt_text 			= {}
local zoneheight			= {}
local spawnatstart			= {}

local status 				= {}
local played				= {}

function disarm_zone_properties(e, prompt_text, zoneheight, spawnatstart)
	disarm_zone[e].prompt_text = prompt_text
	disarm_zone[e].zoneheight = zoneheight or 100
	disarm_zone[e].spawnatstart = spawnatstart
end

function disarm_zone_init(e)
	disarm_zone[e] = {}
	disarm_zone[e].zoneheight = 100
	disarm_zone[e].spawnatstart = 1

	status[e] = "init"
	played[e] = 0
end

function disarm_zone_main(e)

	if status[e] == "init" then
		if disarm_zone[e].spawnatstart == 1 then SetActivated(e,1) end
		if disarm_zone[e].spawnatstart == 0 then SetActivated(e,0) end
		status[e] = "endinit"
	end

	if g_Entity[e]['activated'] == 1 then
		if g_Entity[e]['plrinzone'] == 1 and g_PlayerHealth > 0 and g_PlayerPosY > g_Entity[e]['y'] and g_PlayerPosY < g_Entity[e]['y']+disarm_zone[e].zoneheight then
			if played[e] == 0 then
				PlaySound(e,0)
				played[e] = 1
			end
			local container = "inventory:hotkeys"
			local bySlot, duplicate, gunCount, hasWeapon = {}, {}, {}, {}
			for i = 1, GetInventoryQuantity(container) do
				local entity = GetInventoryItemID(container,i)
				local slot = GetInventoryItemSlot(container,i)+1
				if bySlot[slot] ~= nil then duplicate[slot] = true end
				bySlot[slot] = entity
				if entity > 0 and GetEntityWeaponID(entity) > 0 then hasWeapon[slot] = true end
			end
			for slot = 1, 11 do
				local gun = GetWeaponSlot(slot)
				if gun > 0 then gunCount[gun] = (gunCount[gun] or 0)+1 end
			end
			local legacyBackpack = {}
			if GetInventoryExist("inventory:player") == 0 then
				for i = 1, GetInventoryQuantity("inventory:player") do
					local entity = GetInventoryItemID("inventory:player",i)
					local gun = entity > 0 and GetEntityWeaponID(entity) or 0
					if gun > 0 then legacyBackpack[gun] = true end
				end
			end
			local allAccepted = true
			for slot = 1, 11 do
				local gun = GetWeaponSlot(slot)
				local entity = bySlot[slot]
				local itemGun = entity and entity > 0 and GetEntityWeaponID(entity) or 0
				if gun > 0 or itemGun > 0 or hasWeapon[slot] then
					local accepted = false
					if not duplicate[slot] and gun > 0 and gunCount[gun] == 1 then
						if entity == nil then
							-- Fixed starting weapon without a physical inventory entry.
							accepted = not legacyBackpack[gun]
						elseif itemGun == gun and GetEntityCollected(entity) == 2 then
							-- Match the legacy unpark destination. Restored template
							-- proxies have no original world position; use the player.
							local x = GetEntityPositionX(entity)+999999
							local y = GetEntityPositionY(entity)+999999
							local z = GetEntityPositionZ(entity)+999999
							if x == -99999 and y == -99999 and z == -99999 then
								x,y,z = g_PlayerPosX,g_PlayerPosY,g_PlayerPosZ
							end
							accepted = CommitPersistentItemDrop(entity,x,y,z,true,true) == true
							if accepted then
								ResetPosition(entity,x,y,z)
								Show(entity)
								CollisionOn(entity)
							end
						end
					end
					if accepted then
						RemovePlayerWeapon(slot)
						g_UserGlobalContainerRefresh = 1
					else
						allAccepted = false
					end
				end
			end
			if allAccepted then
				Prompt(disarm_zone[e].prompt_text)
				Destroy(e)
			else
				Prompt("Unable to remove all weapons")
			end
		end
	end
end

function disarm_zone_exit(e)
end
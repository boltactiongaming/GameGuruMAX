-- Weapon v18 - Necrym and Lee
-- DESCRIPTION: Assign to a weapon object to be collected, and play an optional pickup <Sound0>.
-- DESCRIPTION: [PICKUP_RANGE=75(1,200)]
-- DESCRIPTION: [@PICKUP_STYLE=2(1=Ranged, 2=Accurate)]
-- DESCRIPTION: [!PLAY_PICKUP=0]
-- DESCRIPTION: [!ACTIVATE_LOGIC=0]
-- DESCRIPTION: [@ITEM_HIGHLIGHT=0(0=None,1=Shape,2=Outline,3=Icon)] Use emmisive color for shape option
-- DESCRIPTION: [HIGHLIGHT_ICON_IMAGEFILE$="imagebank\\icons\\pickup.png"]
-- DESCRIPTION: [@PROMPT_DISPLAY=1(1=Local,2=Screen)]

local module_misclib = require "scriptbank\\module_misclib"
local U = require "scriptbank\\utillib"
g_tEnt = {}

local weapon			= {}
local pickup_range		= {}
local pickup_style		= {}
local play_pickup		= {}
local activate_logic	= {}
local item_highlight 	= {}
local highlight_icon	= {}
local weapon_name		= {}

local status 			= {}
local hl_icon	 		= {}
local hl_imgwidth		= {}
local hl_imgheight		= {}

weapon_therecanbeonlyone = 0
weapon_temprompttimer = 0

function weapon_properties(e, pickup_range, pickup_style, play_pickup, activate_logic, item_highlight, highlight_icon_imagefile, prompt_display)
	weapon[e].pickup_range = pickup_range or 75
	weapon[e].pickup_style = pickup_style
	weapon[e].play_pickup = play_pickup or 0
	weapon[e].activate_logic = activate_logic or 0
	weapon[e].item_highlight = item_highlight or 0
	weapon[e].highlight_icon = highlight_icon_imagefile
	weapon[e].prompt_display = prompt_display
end

function weapon_init_name(e,name)
	weapon[e] = {}
	weapon[e].pickup_range = 75
	weapon[e].pickup_style = 1
	weapon[e].play_pickup = 0
	weapon[e].activate_logic = 0
	weapon[e].item_highlight = 0
	weapon[e].highlight_icon = "imagebank\\icons\\pickup.png"
	weapon[e].prompt_display = prompt_display	
	weapon_name[e] = name
	
	status[e] = "init"
	g_tEnt = 0
	hl_icon[e] = 0
	hl_imgwidth[e] = 0
	hl_imgheight[e] = 0
end

function weapon_main(e)

	if GetEntityCollected(e) ~= 0 or GetEntityUsed(e) ~= 0 then return end

	if status[e] == "init" then
		if weapon[e].item_highlight == 3 and weapon[e].highlight_icon ~= "" then
			hl_icon[e] = CreateSprite(LoadImage(weapon[e].highlight_icon))
			hl_imgwidth[e] = GetImageWidth(LoadImage(weapon[e].highlight_icon))
			hl_imgheight[e] = GetImageHeight(LoadImage(weapon[e].highlight_icon))
			SetSpriteSize(hl_icon[e],-1,-1)
			SetSpriteDepth(hl_icon[e],100)
			SetSpriteOffset(hl_icon[e],hl_imgwidth[e]/2.0, hl_imgheight[e]/2.0)
			SetSpritePosition(hl_icon[e],500,500)
		end
		status[e] = "endinit"
	end		
	local PlayerDist = GetPlayerDistance(e)
	local LookingAt = GetPlrLookingAtEx(e,1)
	if weapon_therecanbeonlyone==-1 then
		if g_KeyPressE == 0 and g_InKey == "" then weapon_therecanbeonlyone = 0 end
	end
	if weapon[e].pickup_style == 2 then
		if PlayerDist < weapon[e].pickup_range and g_PlayerHealth > 0 and g_PlayerThirdPerson==0 then
			--pinpoint select object--
			module_misclib.pinpoint(e,weapon[e].pickup_range,weapon[e].item_highlight,hl_icon[e])
			--end pinpoint select object--
			if g_tEnt == 0 and weapon_therecanbeonlyone==e then
				weapon_therecanbeonlyone = 0
			end
		end
	end

	if PlayerDist < weapon[e].pickup_range and g_PlayerHealth > 0 and g_PlayerThirdPerson==0 then
		if weapon[e].pickup_style == 1 then
			if LookingAt == 1 and weapon_therecanbeonlyone==0 then 
				weapon_therecanbeonlyone = e
				g_tEnt = e
			end
			if LookingAt == 0 and weapon_therecanbeonlyone==e then
				weapon_therecanbeonlyone = 0
				g_tEnt = 0
			end			
		end
		if weapon[e].pickup_style == 2 and g_tEnt == e then
			if g_tEnt > 0 and weapon_therecanbeonlyone==0 then weapon_therecanbeonlyone = e end
			if g_tEnt == 0 and weapon_therecanbeonlyone==e then weapon_therecanbeonlyone = 0 end
		end
		if g_Entity[e]['haskey'] == 1 then
			-- reused haskey flag for use when auto collect from dead character if player already got the weapon
			weapon_therecanbeonlyone = e
		end
		if weapon_therecanbeonlyone==e and g_tEnt == e then
			--with inventory you can collect as many weapons as you like
			if weapon_temprompttimer > 0 then
				if weapon[e].prompt_display == 1 then PromptLocal(e,"Cannot collect the " .. weapon_name[e]) end
				if weapon[e].prompt_display == 2 then Prompt("Cannot collect the " .. weapon_name[e]) end
				if Timer() > weapon_temprompttimer + 3000 then weapon_temprompttimer = 0 end
			else
				if g_Entity[e]['haskey'] ~= 1 then
					if g_PlayerGunID > 0 then
						local actiontext = "pick up"
						if GetInventoryExist("inventory:player") == 0 then
							local possibleslotchoices = -1
							for a = 1, 9 do
								if GetWeaponSlot(a) <= 0 and GetWeaponSlotPref(a) == 0 then
									possibleslotchoices = a
									break
								end
							end
							if possibleslotchoices <= 0 then
								actiontext = "permanently replace with"
							end
						end
						if g_PlayerController==0 then
							if GetHeadTracker() == 1 then
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Right trigger to " .. actiontext .. " the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Right trigger to " .. actiontext .. " the " .. weapon_name[e] ) end
							else
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Press E to " .. actiontext .. " the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Press E to " .. actiontext .. " the " .. weapon_name[e] ) end
							end
						else
							if weapon[e].prompt_display == 1 then
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Press Y Button to " .. actiontext .. " the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Press Y Button to " .. actiontext .. " the " .. weapon_name[e] ) end
							end	
						end
					else
						if g_PlayerController==0 then
							if GetHeadTracker() == 1 then
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Right trigger to pick up the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Right trigger to pick up the " .. weapon_name[e] ) end								
							else
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Press E or LMB to pick up the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Press E or LMB to pick up the " .. weapon_name[e] ) end								
							end	
						else
							if weapon[e].prompt_display == 1 then
								if weapon[e].prompt_display == 1 then PromptLocal(e,"Press Y Button to pick up the " .. weapon_name[e] ) end
								if weapon[e].prompt_display == 2 then Prompt("Press Y Button to pick up the " .. weapon_name[e] ) end															
							end	
						end
					end
				end
				if g_KeyPressE == 1 or g_MouseClick == 1 or g_Entity[e]['haskey'] == 1 then
					local collectedweapon = 0
					local retiredAmmo = false
					local weaponID = GetEntityWeaponID(e)
					local preferredslot, equippedslot, freeslot, heldslot = 0, 0, 0, 0
					local ambiguous = false
					local autoAmmo = g_Entity[e]['haskey'] == 1
					local hasInventory = GetInventoryExist("inventory:player") == 1
					-- Physics recognizes equipped duplicates in slots 1-9, but
					-- preference lookup and removal scan 1-11. Reject ambiguity.
					for slot = 1, 11 do
						local got, pref = GetWeaponSlot(slot), GetWeaponSlotPref(slot)
						if weaponID > 0 and pref == weaponID then
							if preferredslot ~= 0 then ambiguous = true end
							preferredslot = slot
						end
						if weaponID > 0 and got == weaponID then
							if equippedslot ~= 0 then ambiguous = true end
							equippedslot = slot
						end
						if g_PlayerGunID > 0 and got == g_PlayerGunID then
							if heldslot ~= 0 then heldslot = -1 else heldslot = slot end
						end
						if slot <= 9 and freeslot == 0 and got == 0 and pref == 0 then freeslot = slot end
					end
					if weaponID > 0 and GetEntityCollectable(e) ~= 2 and not ambiguous and preferredslot <= 9 and equippedslot <= 9 then
						if equippedslot > 0 then
							if autoAmmo or not hasInventory then
								-- Retire the world pickup, not the existing equipped gun.
								if SetEntityUsed(e,-1,true) == true then
									AddPlayerWeapon(e)
									retiredAmmo = true
									collectedweapon = 1
								end
							elseif preferredslot == 0 then
								local _, accepted = SetEntityCollected(e,1,-1)
								if accepted == true then collectedweapon = 1 end
							end
						else
							local target = preferredslot > 0 and preferredslot or freeslot
							if target > 0 then
								if GetWeaponSlot(target) == 0 then
									local slot, accepted = SetEntityCollected(e,2,target-1)
									if accepted == true and slot == target-1 then
										AddPlayerWeaponSuggestSlot(e,target)
										collectedweapon = 1
									end
								end
							elseif hasInventory then
								local _, accepted = SetEntityCollected(e,1,-1)
								if accepted == true then collectedweapon = 1 end
							elseif heldslot > 0 and heldslot <= 9 then
								-- Permanent replacement: identify the old entity by actual slot,
								-- not vector index. Fixed starting guns may have no entity.
								local old, occupied = 0, false
								for i = 1, GetInventoryQuantity("inventory:hotkeys") do
									if GetInventoryItemSlot("inventory:hotkeys",i) == heldslot-1 then
										local entity = GetInventoryItemID("inventory:hotkeys",i)
										if occupied or entity <= 0 or GetEntityWeaponID(entity) ~= g_PlayerGunID then
											old = -1
										else
											old = entity
										end
										occupied = true
									end
								end
								-- Old FPS saves could store replaced guns in the backpack.
								-- Do not mistake an ambiguous legacy owner for a fixed gun.
								if old == 0 then
									for i = 1, GetInventoryQuantity("inventory:player") do
										local entity = GetInventoryItemID("inventory:player",i)
										if entity > 0 and GetEntityWeaponID(entity) == g_PlayerGunID then old = -1 end
									end
								end
								if old >= 0 then
									local slot, accepted
									if old > 0 then
										slot, accepted = SetEntityCollected(e,2,heldslot-1,"",-1,1,old)
									else
										slot, accepted = SetEntityCollected(e,2,heldslot-1)
									end
									if accepted == true and slot == heldslot-1 then
										RemovePlayerWeapon(heldslot)
										AddPlayerWeaponSuggestSlot(e,heldslot)
										if old > 0 then Destroy(old) end
										collectedweapon = 1
									end
								end
							end
						end
					end
					if collectedweapon == 0 then weapon_temprompttimer = Timer() end
					if collectedweapon == 1 then
						g_UserGlobalContainerRefresh = 1
						if autoAmmo then
							if not retiredAmmo then
								Prompt(weapon_name[e] .. " collected" )
							else
								Prompt("Ammo collected from " .. weapon_name[e] )
							end
						end
						if weapon[e].play_pickup == 1 then
							PlayNon3DSound(e,0)
						end
						if weapon[e].activate_logic == 1 then
							PerformLogicConnections(e)
							ActivateIfUsed(e)
						end
						if retiredAmmo then Destroy(e) end
					end
					weapon_therecanbeonlyone = -1
				end
			end
		end
	else
		if weapon_therecanbeonlyone==e then weapon_therecanbeonlyone = 0 end
	end
end

-- LUA Script - precede every function and global member with lowercase name of script + '_main'
-- vendoror v22 by Necrym59
-- DESCRIPTION: Allows to use this object as a vendor to give the player the selected item.
-- DESCRIPTION: [PROMPT_TEXT$="E to dispense item"]
-- DESCRIPTION: [PROMPT_RANGE=90(0,100)]
-- DESCRIPTION: [NOISE_RANGE=500(0,5000)]
-- DESCRIPTION: [@VENDOR_ANIMATION=-1(0=AnimSetList)]
-- DESCRIPTION: [VENDORED_MAX_QUANTITY=1(1,50)]
-- DESCRIPTION: [VENDORED_ENTITY_COST=0(0,100)]
-- DESCRIPTION: [VENDORED_ENTITY_LIFESPAN=1(0,100)] Minutes (0=Eternal; collectible items do not expire)
-- DESCRIPTION: [VENDORED_ENTITY_NAME$=""] Named source/collection title; collectible templates should have Spawn at Start disabled. Without a template, collectibles dispense in front of the vendor.
-- DESCRIPTION: [@@USER_GLOBAL_AFFECTED$="MyMoney"(0=globallist)] User Global for payment (eg; MyMoney)
-- DESCRIPTION: [@WHEN_EMPTY=1(1=Nothing, 2=Destroy Vendor, 3=Trigger, 4=Lose Game, 5=Win Game)]
-- DESCRIPTION: [VENDING_DELAY=0(0,100)] in seconds
-- DESCRIPTION: [VENDING_FORCE=0(0,100)] force along the dispensing direction
-- DESCRIPTION: [@VENDING_ACTIVATION=1(1=Local Trigger,2=External Trigger)]
-- DESCRIPTION: [@PROMPT_DISPLAY=1(1=Local,2=Screen)]
-- DESCRIPTION: [@ITEM_HIGHLIGHT=0(0=None,1=Shape,2=Outline,3=Icon)]
-- DESCRIPTION: [HIGHLIGHT_ICON_IMAGEFILE$="imagebank\\icons\\hand.png"]
-- DESCRIPTION: <Sound0> Activation sound
-- DESCRIPTION: <Sound1> Vending sound
-- DESCRIPTION: <Sound2> Empty sounds

local module_misclib = require "scriptbank\\module_misclib"
local U = require "scriptbank\\utillib"
local V = require "scriptbank\\vectlib"
local P = require "scriptbank\\physlib"
g_tEnt = {}

g_CloneEntityNo = {}
local lower = string.lower
local vendor 					= {}
local prompt_text 				= {}
local prompt_range				= {}
local noise_range 				= {}
local vendor_animation			= {}
local vendored_max_quantity		= {}
local vendored_entity_cost		= {}
local vendored_entity_lifespan	= {}
local vendored_entity_name		= {}
local vendored_entity_no		= {}
local user_global_affected 		= {}
local when_empty				= {}
local vending_delay				= {}
local vending_force				= {}
local vending_activation		= {}
local prompt_display			= {}
local item_highlight			= {}
local highlight_icon			= {}

local origin_x		= {}
local origin_y		= {}
local origin_z		= {}
local objdestAngle	= {}
local newEntn		= {}
local cntEntn		= {}
local tEnt			= {}
local status		= {}
local doonce		= {}
local isempty		= {}
local playonce		= {}
local pressed		= {}
local tableName 	= {}
local dispensed		= {}
local lifetimer		= {}
local eternal		= {}
local currentvalue	= {}
local wait			= {}
local vdelay		= {}
local hl_icon 		= {}
local hl_imgwidth	= {}
local hl_imgheight	= {}


function vendor_properties(e, prompt_text, prompt_range, noise_range, vendor_animation, vendored_max_quantity, vendored_entity_cost, vendored_entity_lifespan, vendored_entity_name, user_global_affected, when_empty, vending_delay, vending_force, vending_activation, prompt_display, item_highlight, highlight_icon_imagefile)
	vendor[e].prompt_text = prompt_text or ""
	vendor[e].prompt_range = prompt_range
	vendor[e].noise_range = noise_range
	vendor[e].vendor_animation = "=" .. tostring(vendor_animation)
	vendor[e].vendored_max_quantity = vendored_max_quantity
	vendor[e].vendored_entity_cost = vendored_entity_cost	
	vendor[e].vendored_entity_lifespan = vendored_entity_lifespan
	vendor[e].vendored_entity_name = lower(vendored_entity_name)
	vendor[e].user_global_affected = user_global_affected or "MyMoney"
	vendor[e].when_empty = when_empty
	vendor[e].vending_delay = vending_delay or 0
	vendor[e].vending_force = vending_force or 0
	vendor[e].vending_activation = vending_activation or 1	
	vendor[e].prompt_display = prompt_display
	vendor[e].item_highlight = item_highlight
	vendor[e].highlight_icon = highlight_icon_imagefile	
end

function vendor_init(e)
	vendor[e] = {}
	vendor[e].prompt_text = "E to dispense item"
	vendor[e].prompt_range = 80
	vendor[e].noise_range = 500
	vendor[e].vendor_animation = ""
	vendor[e].vendored_max_quantity = 1
	vendor[e].vendored_entity_cost = 0	
	vendor[e].vendored_entity_lifespan = 1	
	vendor[e].vendored_entity_name = ""
	vendor[e].user_global_affected = "MyMoney"
	vendor[e].when_empty = 1
	vendor[e].vending_delay = 0	
	vendor[e].vending_force = 20
	vendor[e].vending_activation = 1
	vendor[e].prompt_display = 1
	vendor[e].item_highlight = 0
	vendor[e].highlight_icon = "imagebank\\icons\\hand.png"	
	vendor[e].vendored_entity_no = 0	
	vendor[e].definition_guid = nil
	vendor[e].spawn_error = nil
	vendor[e].spawn_guids = {}
	vendor[e].source_guid = nil
	vendor[e].source_angles = nil

	status[e] = "init"
	g_tEnt = 0
	tEnt[e] = 0	
	g_CloneEntityNo = 0	
	newEntn[e] = 0
	cntEntn[e] = 0
	lifetimer[e] = 0
	eternal[e] = 0
	doonce[e] = 0
	playonce[e] = 0	
	pressed[e] = 0
	dispensed[e] = 0
	isempty[e] = 0
	hl_icon[e] = 0
	hl_imgwidth[e] = 0
	hl_imgheight[e] = 0	
	currentvalue[e] = 0
	tableName[e] = "vendlist" ..tostring(e)
	_G[tableName[e]] = {}
	wait[e] = math.huge
	vdelay[e] = math.huge
end

function vendor_main(e)

	if status[e] == "init" then
		if vendor[e].item_highlight == 3 and vendor[e].highlight_icon ~= "" then
			hl_icon[e] = CreateSprite(LoadImage(vendor[e].highlight_icon))
			hl_imgwidth[e] = GetImageWidth(LoadImage(vendor[e].highlight_icon))
			hl_imgheight[e] = GetImageHeight(LoadImage(vendor[e].highlight_icon))
			SetSpriteSize(hl_icon[e],-1,-1)
			SetSpriteDepth(hl_icon[e],100)
			SetSpriteOffset(hl_icon[e],hl_imgwidth[e]/2.0, hl_imgheight[e]/2.0)
			SetSpritePosition(hl_icon[e],500,500)
		end
		local payment = "g_UserGlobal['"..vendor[e].user_global_affected.."']"
		currentvalue[e] = vendor[e].vendored_entity_cost == 0 and 0 or (vendor[e].user_global_affected ~= "" and tonumber(_G[payment]) or -1)
		--if vendor[e].vendored_max_quantity > 50 then vendor[e].vendored_max_quantity = 50 end
		if vendor[e].vendored_entity_lifespan > 100 then vendor[e].vendored_entity_lifespan = 100 end
		local name = vendor[e].vendored_entity_name
		local matches = 0
		if name == "" then
			vendor[e].spawn_error = "Missing vendor item name"
		else
			for i = 1, GetCollectionItemQuantity() do
				if lower(GetCollectionItemAttribute(i,"title")) == name then
					matches = matches + 1
					vendor[e].definition_guid = GetCollectionItemGUID(i)
				end
			end
			if matches > 1 then
				vendor[e].spawn_error = "Ambiguous vendor collection: " .. name
			elseif matches == 1 and (type(vendor[e].definition_guid) ~= "string" or #vendor[e].definition_guid ~= 36 or vendor[e].definition_guid == "00000000-0000-0000-0000-000000000000") then
				vendor[e].spawn_error = "Invalid vendor collection: " .. name
			end
			-- A dormant collectible is an authored outlet, not a live item to hide or clone.
			-- With no outlet, use the vendor's own frame for collection spawning.
			if not vendor[e].spawn_error then
				local source, marker, collectible = 0, 0, false
				for ee = 1, g_EntityElementMax do
					if ee ~= e and g_Entity[ee] ~= nil and lower(GetEntityName(ee)) == name then
						local kind = GetEntityCollectable(ee)
						if kind == 0 then
							if marker == 0 then marker = ee end
						else
							collectible = true
							local ent = g_Entity[ee]
							if source == 0 and GetEntitySpawnAtStart(ee) == 0 and GetEntityActive(ee) == 0
								and GetEntityCollected(ee) == 0 and GetEntityUsed(ee) == 0
								and ent.x > -99999 and ent.y > -99999 and ent.z > -99999 then
								source = ee
							end
						end
					end
				end
				if matches == 0 and collectible then
					vendor[e].spawn_error = "Missing vendor collection: " .. name
				elseif matches == 0 and marker == 0 then
					vendor[e].spawn_error = "Missing vendor source: " .. name
				else
					if source == 0 then source = marker end
					vendor[e].vendored_entity_no = source
					if source ~= 0 then
						local ent = g_Entity[source]
						origin_x[e], origin_y[e], origin_z[e] = ent.x, ent.y, ent.z
						vendor[e].source_angles = {ent.anglex,ent.angley,ent.anglez}
						vendor[e].source_guid = GetEntityGUID(source)
						if GetEntityCollectable(source) == 0 then
							CollisionOff(source)
							Hide(source)
						end
					end
				end
			end
		end
		status[e] = vendor[e].spawn_error and "spawn_failed" or "vendor"
	end

	local PlayerDist = GetPlayerDistance(e)
	if status[e] == "spawn_failed" then
		if PlayerDist < vendor[e].prompt_range then PromptLocal(e,vendor[e].spawn_error) end
		return
	end

	if status[e] == "vendor" then
		local payment = "g_UserGlobal['"..vendor[e].user_global_affected.."']"
		currentvalue[e] = vendor[e].vendored_entity_cost == 0 and 0 or (vendor[e].user_global_affected ~= "" and tonumber(_G[payment]) or -1)

		if PlayerDist < vendor[e].prompt_range then
			--pinpoint select object--
			module_misclib.pinpoint(e,vendor[e].prompt_range,vendor[e].item_highlight,hl_icon[e])
			tEnt[e] = g_tEnt
			--end pinpoint select object--
		end
		
		if vendor[e].vending_activation == 1 then
			if tEnt[e] == e and GetEntityVisibility(e) == 1 then
				if vendor[e].prompt_display == 1 then
					if dispensed[e] < vendor[e].vendored_max_quantity and PlayerDist < vendor[e].prompt_range then PromptLocal(e,vendor[e].prompt_text) end
					if dispensed[e] == vendor[e].vendored_max_quantity and PlayerDist < vendor[e].prompt_range then PromptLocal(e,"") end			
					if g_KeyPressE == 1 and currentvalue[e] < vendor[e].vendored_entity_cost then PromptLocal(e,"Insufficent Funds") end				
				end
				if vendor[e].prompt_display == 2 then
					if dispensed[e] < vendor[e].vendored_max_quantity and PlayerDist < vendor[e].prompt_range then Prompt(vendor[e].prompt_text) end
					if dispensed[e] == vendor[e].vendored_max_quantity and PlayerDist < vendor[e].prompt_range then Prompt("") end			
					if g_KeyPressE == 1 and currentvalue[e] < vendor[e].vendored_entity_cost then Prompt("Insufficent Funds") end				
				end			
				if currentvalue[e] >= vendor[e].vendored_entity_cost then				
					if g_KeyPressE == 1 or g_Entity[e]['activated'] == 1 and pressed[e] == 0 then					
						vdelay[e] = g_Time + (vendor[e].vending_delay*1000)				
						SetAnimationName(e,vendor[e].vendor_animation)
						PlayAnimation(e)
						if dispensed[e] < vendor[e].vendored_max_quantity then						
							PlaySound(e,0)
							pressed[e] = 0
							status[e] = "vendored"
						end
						if dispensed[e] == vendor[e].vendored_max_quantity then
							PlaySound(e,2)
							pressed[e] = 1
							if vendor[e].prompt_display == 1 then PromptLocal(e,"Empty") end
							if vendor[e].prompt_display == 2 then Prompt("Empty") end
							status[e] = "vendor"
						end	
						if vendor[e].noise_range > 0 then MakeAISound(g_PlayerPosX,g_PlayerPosY,g_PlayerPosZ,vendor[e].noise_range,1,e) end
						SetActivated(e,0)
					end				
				end
			end
		end
		if vendor[e].vending_activation == 2 then
			if dispensed[e] < vendor[e].vendored_max_quantity then
				if g_Entity[e]['activated'] == 1 and currentvalue[e] < vendor[e].vendored_entity_cost then Prompt("Insufficent Funds") end			
				if currentvalue[e] >= vendor[e].vendored_entity_cost then				
					if g_Entity[e]['activated'] == 1 and pressed[e] == 0 then					
						vdelay[e] = g_Time + (vendor[e].vending_delay*1000)				
						SetAnimationName(e,vendor[e].vendor_animation)
						PlayAnimation(e)
						if dispensed[e] < vendor[e].vendored_max_quantity then						
							PlaySound(e,0)
							pressed[e] = 0
							status[e] = "vendored"
						end
						if dispensed[e] == vendor[e].vendored_max_quantity then
							PlaySound(e,2)
							pressed[e] = 1
							Prompt("Empty")	
							status[e] = "vendor"
						end	
						if vendor[e].noise_range > 0 then MakeAISound(g_PlayerPosX,g_PlayerPosY,g_PlayerPosZ,vendor[e].noise_range,1,e) end
						SetActivated(e,0)
					end				
				end
			end
		end
	end

	if status[e] == "vendored" and g_Time > vdelay[e] then
		if doonce[e] == 0 and dispensed[e] < vendor[e].vendored_max_quantity then
			-- Revalidate funds at dispense time, not when the animation starts.
			local cost = vendor[e].vendored_entity_cost
			local payment = "g_UserGlobal['"..vendor[e].user_global_affected.."']"
			local balance = vendor[e].user_global_affected ~= "" and tonumber(_G[payment]) or nil
			if cost > 0 and (not balance or balance < cost) then
				PromptDuration("Insufficient Funds",2000)
				status[e] = "vendor"
				return
			end
			local source = vendor[e].vendored_entity_no
			local guid = vendor[e].definition_guid
			if guid then
				if source == 0 then
					-- Default outlet: just beyond the vendor's front collision extent.
					local ent = g_Entity[e]
					local dims = P.GetObjectDimensions(ent.obj)
					local distance = dims and (math.abs(dims.czs or 0) + dims.l / 2 + 10) or 50
					local dx,dy,dz = U.Rotate3D(0,10,distance,math.rad(ent.anglex),math.rad(ent.angley),math.rad(ent.anglez))
					origin_x[e], origin_y[e], origin_z[e] = ent.x + dx, ent.y + dy, ent.z + dz
					vendor[e].source_angles = {ent.anglex,ent.angley,ent.anglez}
				end
				newEntn[e] = SpawnCollectionEntity(guid,origin_x[e],origin_y[e],origin_z[e])
			elseif g_Entity[source] ~= nil and vendor[e].source_guid ~= nil and vendor[e].source_guid ~= "00000000-0000-0000-0000-000000000000" and GetEntityGUID(source) == vendor[e].source_guid and GetEntityCollectable(source) == 0 then
				origin_x[e], origin_y[e], origin_z[e] = GetEntityPosAng(source)
				vendor[e].source_angles = {g_Entity[source].anglex,g_Entity[source].angley,g_Entity[source].anglez}
				newEntn[e] = SpawnNewEntity(source)
			else
				newEntn[e] = -1
			end
			if type(newEntn[e]) ~= "number" or newEntn[e] <= 0 then
				vendor[e].spawn_error = "Vendor item creation failed: " .. vendor[e].vendored_entity_name
				status[e] = "spawn_failed"
				return
			end
			if cost > 0 then _G[payment] = balance - cost end
			PlaySound(e,1)
			if not guid then
				Show(newEntn[e])
				GravityOff(newEntn[e])
				CollisionOff(newEntn[e])
				ResetPosition(newEntn[e],origin_x[e],origin_y[e],origin_z[e])
				CollisionOn(newEntn[e])
				GravityOn(newEntn[e])
				vendor[e].spawn_guids[newEntn[e]] = GetEntityGUID(newEntn[e])
				table.insert(_G[tableName[e]],newEntn[e])
			end
			vendor[e].last_spawn_guid = GetEntityGUID(newEntn[e])
			g_CloneEntityNo = newEntn[e]
			cntEntn[e] = cntEntn[e] + 1
			dispensed[e] = dispensed[e] +1
			if not guid and vendor[e].vendored_entity_lifespan > 0 then
				lifetimer[e] = g_Time + (vendor[e].vendored_entity_lifespan * 1000)*60
				eternal[e] = 0
			end
			if guid or vendor[e].vendored_entity_lifespan == 0 then eternal[e] = 1 end
			wait[e] = g_Time + 600
			doonce[e] = 1			
		end	
		if g_Time > wait[e] then
			status[e] = "vended"
			if vendor[e].vending_force > 0 and g_Entity[newEntn[e]] ~= nil and vendor[e].last_spawn_guid ~= nil and vendor[e].last_spawn_guid ~= "00000000-0000-0000-0000-000000000000" and GetEntityGUID(newEntn[e]) == vendor[e].last_spawn_guid and GetEntityCollected(newEntn[e]) == 0 and GetEntityUsed(newEntn[e]) == 0 then
				local angles = vendor[e].source_angles
				local paX, paY, paZ = math.rad(angles[1]), math.rad(angles[2]), math.rad(angles[3])
				local vx, vy, vz = U.Rotate3D( 0, 0, 1, paX, paY, paZ)
				PushObject(g_Entity[newEntn[e]]['obj'],vx*vendor[e].vending_force, vy*vendor[e].vending_force, vz*vendor[e].vending_force, math.random()/100, math.random()/100, math.random()/100 )
			end
		end
	end
	
	if status[e] == "vended" then		
		if dispensed[e] == vendor[e].vendored_max_quantity then
			if vendor[e].when_empty == 1 then -- Nothing
				if isempty[e] == 0 then
					isempty[e] = 1
				end	
			end
			if vendor[e].when_empty == 2 then -- Destroy
				Hide(e)
				CollisionOff(e)
				Destroy(e)
			end	
			if vendor[e].when_empty == 3 then -- Triggers
				if isempty[e] == 0 then
					ActivateIfUsed(e)
					PerformLogicConnections(e)
					isempty[e] = 1
				end	
			end
			if vendor[e].when_empty == 4 then -- Lose Game
				if isempty[e] == 0 then
					LoseGame()
					isempty[e] = 1						
				end	
			end
			if vendor[e].when_empty == 5 then -- Win Game
				if isempty[e] == 0 then
					WinGame()
					isempty[e] = 1
				end	
			end
		end
		pressed[e] = 0
		doonce[e] = 0		
		status[e] = "vendor"
	end

	if not vendor[e].definition_guid and dispensed[e] == vendor[e].vendored_max_quantity and eternal[e] == 0 then
		if g_Time > lifetimer[e] then				
			if cntEntn[e] > 0 then					
				for a,b in pairs (_G[tableName[e]]) do 				
					if g_Entity[b] ~= nil and vendor[e].spawn_guids[b] ~= nil and vendor[e].spawn_guids[b] ~= "00000000-0000-0000-0000-000000000000" and GetEntityGUID(b) == vendor[e].spawn_guids[b] and GetEntityCollectable(b) == 0 then
						DeleteNewEntity(b)
					end
					vendor[e].spawn_guids[b] = nil
					_G[tableName[e]][a] = nil
				end
			end
			if cntEntn[e] == 0 then
				pressed[e] = 0
				doonce[e] = 0
				status[e] = "vendor"
			end
		end
	end	
end

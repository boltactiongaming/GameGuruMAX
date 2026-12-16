-- LUA Script - precede every function and global member with lowercase name of script + '_main'
-- Resource Node v24 by Necrym59 and Lee
-- DESCRIPTION: Allows to use this object as a resource node to give the player the selected resource item. Enable Respawn on Level Load for renewal on later visits.
-- DESCRIPTION: [@NODE_TYPE=1(1=Growth, 2=Extraction)]
-- DESCRIPTION: [NODE_TOOL_ACTUAL_NAME$=""]
-- DESCRIPTION: [NODE_RESPAWN_TIME=0(0,100)] Minutes (if 0 then destroyed)
-- DESCRIPTION: [NODE_RESPAWNS=1(1,20)] number of resource node respawns
-- DESCRIPTION: [NODE_RESOURCE_QUANTITY=3(1,10)]
-- DESCRIPTION: [RESOURCE_SPAWN_TIME=1(0,100)] Minutes
-- DESCRIPTION: [RESOURCE_SPAWN_SPREAD=20(0,300)] distance spread
-- DESCRIPTION: [RESOURCE_ENTITY_NAME$=""]
-- DESCRIPTION: [NODE_USE_RANGE=100(0,200)]
-- DESCRIPTION: [NODE_USE_PROMPT$="Extract Resources"]
-- DESCRIPTION: [NODE_TOOL_PROMPT$="Tool required to extract Resources"]
-- DESCRIPTION: [!NODE_SCALER=1]
-- DESCRIPTION: [!HIDE_NODE=0]
-- DESCRIPTION: [!RESOURCE_SCALING=0]
-- DESCRIPTION: <Sound0> for harvest/extraction sound

local P = require "scriptbank\\physlib"
local lower = string.lower

local resnode						= {}
local node_type 					= {}
local node_tool_name				= {}
local node_respawn_time				= {}
local node_respawns					= {}
local node_resource_quantity		= {}
local resource_spawn_time			= {}
local resource_spawn_spread			= {}
local resource_entity_name			= {}
local node_use_range				= {}
local node_use_prompt				= {}
local node_tool_prompt				= {}
local node_scaler					= {}
local hide_node						= {}
local resource_scaling				= {}
local resource_entity_no			= {}

local newposx		= {}
local newposy		= {}
local newposz		= {}
local newEntn		= {}
local cntEntn		= {}
local status		= {}
local doonce		= {}
local playonce		= {}
local nodelist		= {}
local created		= {}
local spawntimer	= {}
local nodetimer		= {}
local nodecount		= {}
local spawning		= {}
local scaler		= {}
local setupnode		= {}
local starthealth	= {}
local healthcheck	= {}
local terrainheight	= {}
local surfaceheight	= {}
local nodewidth		= {}
local nodeheight	= {}
local nodeclearance	= {}
local originalscale	= {}
local wait			= {}

-- Temporary integration diagnostics: one message per resolution/spawn, not per frame.
local function resource_node_diagnostic(message, visible)
	message = "RESOURCE NODE F3.3: " .. message
	if type(PersistentCraftDiagnostic) == "function" then
		pcall(PersistentCraftDiagnostic,message)
	end
	if visible and type(PromptDuration) == "function" then PromptDuration(message,5000) end
end

-- GetObjectScales returns object-space factors; ScaleObject uses percentage
-- arguments (verify against the target engine during QA).
local function resource_node_scale(e,percent)
	local initial = originalscale[e]
	if not initial then return end
	ScaleObject(g_Entity[e].obj,initial[1]*percent,initial[2]*percent,initial[3]*percent)
end

function resource_node_properties(e, node_type, node_tool_actual_name, node_respawn_time, node_respawns, node_resource_quantity, resource_spawn_time, resource_spawn_spread, resource_entity_name, node_use_range,  node_use_prompt, node_tool_prompt, node_scaler, hide_node, resource_scaling)
	resnode[e].node_type = node_type
	resnode[e].node_tool_name = string.lower(string.gsub(node_tool_actual_name or "", "/", "\\"))
	resnode[e].node_respawn_time = node_respawn_time
	resnode[e].node_respawns = node_respawns or 1	
	resnode[e].node_resource_quantity = node_resource_quantity
	resnode[e].resource_spawn_time = resource_spawn_time
	resnode[e].resource_spawn_spread = resource_spawn_spread or 0	
	resnode[e].resource_entity_name = lower(resource_entity_name or "")
	resnode[e].node_use_range = node_use_range
	resnode[e].node_use_prompt = node_use_prompt
	resnode[e].node_tool_prompt	= node_tool_prompt
	resnode[e].node_scaler = node_scaler or 1
	resnode[e].hide_node = hide_node or 0
	resnode[e].resource_scaling = resource_scaling or 0
	resnode[e].resource_entity_no = 0
end

function resource_node_init(e)
	resnode[e] = {}
	resnode[e].node_type = 1
	resnode[e].node_tool_name = ""
	resnode[e].node_respawn_time = 1
	resnode[e].node_respawns = 1	
	resnode[e].node_resource_quantity = 1
	resnode[e].resource_spawn_time = 1	
	resnode[e].resource_spawn_spread = 0	
	resnode[e].resource_entity_name = ""
	resnode[e].node_use_range = 100
	resnode[e].node_use_prompt = "Extract Resources"
	resnode[e].node_tool_prompt	= "Tool required to extract Resources"
	resnode[e].node_scaler = 1
	resnode[e].hide_node = 0
	resnode[e].resource_scaling = 0	
	resnode[e].resource_entity_no = 0	
	resnode[e].definition_guid = nil
	resnode[e].spawn_error = nil
	resnode[e].pending_hit = false

	newEntn[e] = 0
	cntEntn[e] = 0
	spawntimer[e] = 0
	nodetimer[e] = math.huge	
	spawning[e] = 0
	nodecount[e] = 0
	doonce[e] = 0
	playonce[e] = 0
	scaler[e] = 100	
	setupnode[e] = 0
	created[e] = 0
	starthealth[e] = 500
	terrainheight[e] = 0
	surfaceheight[e] = 0
	nodewidth[e] = 0
	nodeheight[e] = 0	
	nodeclearance[e] = 0
	originalscale[e] = nil
	healthcheck[e] = starthealth[e]
	wait[e] = math.huge	
	SetEntityAlwaysActive(e,1)
	status[e] = "init"
end

function resource_node_main(e)
	if status[e] == "init" then
		if resnode[e].node_tool_name == "" then resnode[e].node_tool_name = "Any" end
		if resnode[e].node_type == 1 then		
			if resnode[e].hide_node == 0 then
				CollisionOn(e)
			end	
			if resnode[e].hide_node == 1 then
				CollisionOff(e)
				Hide(e)
			end
			spawntimer[e] = g_Time + 2000
			spawning[e] = 1			
			status[e] = "create_resource"
		end
		if resnode[e].node_resource_quantity > 10 then resnode[e].node_resource_quantity = 10 end
		if resnode[e].resource_spawn_time > 60 then resnode[e].resource_spawn_time = 60 end
		-- Resolve a collection title once. Never clone a collectible as a fallback.
		local name = resnode[e].resource_entity_name
		local matches = 0
		if name == "" then
			resnode[e].spawn_error = "Resource name is empty"
		elseif type(GetCollectionItemQuantity) ~= "function" or type(GetCollectionItemAttribute) ~= "function" or type(GetCollectionItemGUID) ~= "function" or type(SpawnCollectionEntity) ~= "function" then
			resnode[e].spawn_error = "Collection spawn API unavailable"
		else
			for i = 1, GetCollectionItemQuantity() do
				if lower(GetCollectionItemAttribute(i,"title")) == name then
					matches = matches + 1
					resnode[e].definition_guid = GetCollectionItemGUID(i)
				end
			end
			if matches > 1 then
				resnode[e].spawn_error = "Ambiguous collection title: " .. name
			elseif matches == 1 then
				local guid = resnode[e].definition_guid
				if type(guid) ~= "string" or #guid ~= 36 or guid == "00000000-0000-0000-0000-000000000000" then
					resnode[e].spawn_error = "Invalid collection definition: " .. name
				end
			else
				-- Preserve the legacy path only for ordinary noncollectible objects.
				for ee = 1, g_EntityElementMax do
					if ee ~= e and g_Entity[ee] ~= nil and lower(GetEntityName(ee)) == name then
						if GetEntityCollectable(ee) ~= 0 then
							resnode[e].spawn_error = "Collectible requires a collection definition: " .. name
							break
						elseif resnode[e].resource_entity_no == 0 then
							resnode[e].resource_entity_no = ee
						end
					end
				end
				if resnode[e].resource_entity_no == 0 and not resnode[e].spawn_error then
					resnode[e].spawn_error = "Missing resource: " .. name
				end
			end
		end
		if resnode[e].spawn_error then
			resource_node_diagnostic("node="..e.." "..resnode[e].spawn_error,true)
			status[e] = "spawn_failed"
			spawning[e] = 0
			return
		end
		-- Persistent definitions do not need (or hide) a live source entity.
		if matches == 0 then
			local source = resnode[e].resource_entity_no
			SetEntityAlwaysActive(source,1)
			CollisionOff(source)
			Hide(source)
		end
		local Ent = g_Entity[e]
		local dims = P.GetObjectDimensions(Ent.obj)
		if not dims then
			resnode[e].spawn_error = "Resource node dimensions unavailable"
			status[e] = "spawn_failed"
			spawning[e] = 0
			return
		end
		nodewidth[e] = dims.w
		nodeheight[e] = dims.h
		-- Conservative clearance around the authored node, including off-centre bounds.
		nodeclearance[e] = math.sqrt(dims.w^2 + dims.l^2)/2 + math.sqrt((dims.cxs or 0)^2 + (dims.czs or 0)^2) + 10
		local sx,sy,sz = GetObjectScales(Ent.obj)
		if sx and sy and sz and sx > 0 and sy > 0 and sz > 0 then
			originalscale[e] = {sx,sy,sz}
		end
		resource_node_diagnostic("node="..e.." name="..name.." path="..(resnode[e].definition_guid and "collection" or "generic").." definition="..tostring(resnode[e].definition_guid).." source="..resnode[e].resource_entity_no,false)
		status[e] = "start"
	end
	
	local PlayerDist = GetPlayerDistance(e)	
	if status[e] == "spawn_failed" then
		if PlayerDist < resnode[e].node_use_range then
			PromptLocal(e,resnode[e].spawn_error)
		end
		return
	end


	if status[e] == "start" then
		if resnode[e].node_type == 1 then			
			if spawning[e] == 0 then
				if resnode[e].resource_spawn_time == 0 then
					spawntimer[e] = g_Time + (1 * 1000)*2
					spawning[e] = 1
				end			
				if resnode[e].resource_spawn_time > 0 then
					spawntimer[e] = g_Time + (resnode[e].resource_spawn_time * 1000)*60
					spawning[e] = 1
				end	
			end
			if created[e] == resnode[e].node_resource_quantity then
				if resnode[e].node_respawn_time == 0 then					
					Destroy(e)
				end
				if resnode[e].node_respawn_time > 0 and spawning[e] == 1 then
					if nodecount[e] < resnode[e].node_respawns then
						nodetimer[e] = g_Time + (resnode[e].node_respawn_time * 1000)*60
						spawning[e] = 2
					end
					if nodecount[e] == resnode[e].node_respawns then
						Hide(e)
						Destroy(e)
					end						
				end
			end
		end
		if resnode[e].node_type == 2 then
			if setupnode[e] == 0 then				
				SetEntityHealth(e,starthealth[e])
				scaler[e] = 100
				-- Preserve the authored size on initial setup.
				setupnode[e] = 1
				return -- Allow the engine to publish the initialized health before detecting damage.
			elseif setupnode[e] == 1 then
				healthcheck[e] = g_Entity[e]['health']
				setupnode[e] = 2
				return -- Establish the observed baseline without awarding an initial resource.
			end
			if g_Entity[e]['health'] <= 0 then PromptLocal(e,"") end
			if PlayerDist < resnode[e].node_use_range and g_Entity[e]['health'] > 0 then
				if resnode[e].node_tool_name ~= g_PlayerGunName and resnode[e].node_resource_quantity > 0 then PromptLocal(e,resnode[e].node_tool_prompt) end
				if resnode[e].node_tool_name == g_PlayerGunName or resnode[e].node_tool_name == "Any" and created[e] < resnode[e].node_resource_quantity then PromptLocal(e,resnode[e].node_use_prompt) end
			end	
			if resnode[e].node_tool_name == g_PlayerGunName or resnode[e].node_tool_name == "Any" then
				if g_Entity[e]['health'] < healthcheck[e] then				
					local drop = math.random(1,2)
					if drop == 2 then
						resnode[e].pending_hit = true
						status[e] = "create_resource"
						healthcheck[e] = g_Entity[e]['health']
						if resnode[e].node_tool_name == g_PlayerGunName or resnode[e].node_tool_name == "Any" then
							SetEntityHealth(e,healthcheck[e])
						else
							SetEntityHealth(e,starthealth[e])
						end
					end				
				end				
				if g_Entity[e]['health'] <= 0 then
					PromptLocal(e,"")
					if created[e] < resnode[e].node_resource_quantity then
						status[e] = "create_resource"
						healthcheck[e] = 1						
						SetEntityHealth(e,healthcheck[e])
					end
				end
				if created[e] == resnode[e].node_resource_quantity then
					PromptLocal(e,"")
					healthcheck[e] = 0
					SetEntityHealth(e,healthcheck[e])
					if resnode[e].node_respawn_time == 0 then						
						PerformLogicConnections(e)
						CollisionOff(e)
						Hide(e)
						Destroy(e)
					end
					if resnode[e].node_respawn_time > 0 and spawning[e] == 0 then
						if nodecount[e] < resnode[e].node_respawns then
							nodetimer[e] = g_Time + (resnode[e].node_respawn_time * 1000)*60
							CollisionOff(e)
							Hide(e)
							spawning[e] = 2
						end
						if nodecount[e] == resnode[e].node_respawns then
							Hide(e)
							Destroy(e)
						end	
					end	
				end	
			end			
		end
	end	

	if status[e] == "create_resource" then
		if doonce[e] == 0 and created[e] < resnode[e].node_resource_quantity then
			-- Calculate the requested world position before creating the item.
			newposx[e] = g_Entity[e]['x'] + nodewidth[e]
			newposy[e] = g_Entity[e]['y'] + nodeheight[e]
			newposz[e] = g_Entity[e]['z'] + nodewidth[e]
			if resnode[e].node_type == 2 or resnode[e].resource_spawn_spread > 0 then
				local angle = math.random() * 2 * math.pi
				local radius = math.random() * resnode[e].resource_spawn_spread
				-- Extraction drops clear of the node even with zero spread.
				if resnode[e].node_type == 2 then radius = radius + nodeclearance[e] end
				newposx[e] = g_Entity[e]['x'] + math.cos(angle) * radius
				newposz[e] = g_Entity[e]['z'] + math.sin(angle) * radius
			end
			terrainheight[e] = GetTerrainHeight(newposx[e],newposz[e])
			surfaceheight[e] = GetSurfaceHeight(newposx[e],newposy[e],newposz[e])
			newposy[e] = math.max(surfaceheight[e],terrainheight[e])
			if resnode[e].node_type == 2 then
				newposy[e] = newposy[e] + math.random(10,30)
			end

			local guid = resnode[e].definition_guid
			if guid then
				newEntn[e] = SpawnCollectionEntity(guid,newposx[e],newposy[e],newposz[e])
			else
				local source = resnode[e].resource_entity_no
				if g_Entity[source] ~= nil and GetEntityCollectable(source) == 0 and lower(GetEntityName(source)) == resnode[e].resource_entity_name then
					newEntn[e] = SpawnNewEntity(source)
				else
					newEntn[e] = -1
				end
			end
			resource_node_diagnostic(string.format("node=%d path=%s result=%s def=%s previous_yield=%d/%d",e,guid and "collection" or "generic",tostring(newEntn[e]),tostring(guid),created[e],resnode[e].node_resource_quantity),true)
			if type(newEntn[e]) ~= "number" or newEntn[e] <= 0 then
				resnode[e].spawn_error = "Resource creation failed: " .. resnode[e].resource_entity_name
				status[e] = "spawn_failed"
				spawning[e] = 0
				return
			end
			-- Collection creation owns initialization and committed scale/physics.
			-- Legacy clones retain the original visual and physical setup.
			if not guid then
				if resnode[e].resource_scaling == 1 then
					Scale(newEntn[e],math.random(40,120))
				end
				Show(newEntn[e])
				GravityOff(newEntn[e])
				CollisionOff(newEntn[e])
				ResetPosition(newEntn[e],newposx[e],newposy[e],newposz[e])
				CollisionOn(newEntn[e])
				GravityOn(newEntn[e])
			end
			if resnode[e].pending_hit then
				if resnode[e].node_scaler == 1 and originalscale[e] and created[e]+1 < resnode[e].node_resource_quantity then
					CollisionOff(e)
					scaler[e] = scaler[e] - (scaler[e]/resnode[e].node_resource_quantity)
					resource_node_scale(e,scaler[e])
					CollisionOn(e)
				end
				PlaySound(e,0)
				resnode[e].pending_hit = false
			end
			cntEntn[e] = cntEntn[e] + 1
			created[e] = created[e] + 1
			wait[e] = g_Time + 600			
			doonce[e] = 1
		end
		if g_Time > wait[e] then status[e] = "resource_created" end
	end

	if status[e] == "resource_created" then
		doonce[e] = 0
		status[e] = "start"	
	end	
	
	if g_Time > spawntimer[e] and spawning[e] == 1 then
		status[e] = "create_resource"
		spawning[e] = 0
	end
	if g_Time > nodetimer[e] and spawning[e] == 2 then
		nodecount[e] = nodecount[e] + 1
		SetEntityHealth(e,starthealth[e])
		healthcheck[e] = starthealth[e]
		if resnode[e].node_type == 2 and resnode[e].node_scaler == 1 and scaler[e] ~= 100 then
			resource_node_scale(e,100)
		end
		scaler[e] = 100
		created[e] = 0		
		if resnode[e].node_type == 1 then
			if resnode[e].hide_node == 1 then 
				CollisionOff(e)
				Hide(e)
			end	
			spawning[e] = 1
			status[e] = "create_resource"
		end		
		if resnode[e].node_type == 2 then
			CollisionOn(e)
			Show(e)
			spawning[e] = 0
			setupnode[e] = 0
			status[e] = "start"
		end
	end
end

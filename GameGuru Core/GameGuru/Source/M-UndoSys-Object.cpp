//----------------------------------------------------
//--- GAMEGURU - M-UndoSys Object
//----------------------------------------------------

// Includes
#include "gameguru.h"

// Globals
std::stack<sUndoStackItem> g_UndoSysObjectStack[2];
bool g_UndoSysObjectIsBeingMoved = false; // when click an object to highlight it, the delete/add is just an internal process to move object
bool g_UndoSysObjectRememberBeforeMove = false;
int g_UndoSysObjectRememberBeforeMoveE;
float g_UndoSysObjectRememberBeforeMovePX;
float g_UndoSysObjectRememberBeforeMovePY;
float g_UndoSysObjectRememberBeforeMovePZ;
float g_UndoSysObjectRememberBeforeMoveRX;
float g_UndoSysObjectRememberBeforeMoveRY;
float g_UndoSysObjectRememberBeforeMoveRZ;
float g_UndoSysObjectRememberBeforeMoveQuatMode;
float g_UndoSysObjectRememberBeforeMoveQuatX;
float g_UndoSysObjectRememberBeforeMoveQuatY;
float g_UndoSysObjectRememberBeforeMoveQuatZ;
float g_UndoSysObjectRememberBeforeMoveQuatW;
float g_UndoSysObjectRememberBeforeMoveSX;
float g_UndoSysObjectRememberBeforeMoveSY;
float g_UndoSysObjectRememberBeforeMoveSZ;

//
// Specific Calls for Object Events
//

// Object Add
void undosys_object_add (int te)
{
	// create event data
	sUndoSysEventObjectAdd* pEvent = new sUndoSysEventObjectAdd;
	pEvent->iEntityElementIndex = te;

	// add to undo stack
	undosys_addevent(eUndoSys_Object, eUndoSys_Object_Add, pEvent);
}

// Object Delete
void undosys_object_delete (int te, int waypointzoneindex, int editorfixed, int maintype, int bankindex, int staticflag, int iHasParentIndex, float x, float y, float z, float rx, float ry, float rz, int quatmode, float quatx, float quaty, float quatz, float quatw, float scalex, float scaley, float scalez )
{
	// create event data
	sUndoSysEventObjectDelete* pEvent = new sUndoSysEventObjectDelete;
	pEvent->e = te;
	pEvent->persistentGUID = t.entityelement[te].persistentGUID; // added GUID
	pEvent->instanceProfile = t.entityelement[te].eleprof;
	if (bankindex > 0 && bankindex <= g.entidmaster && bankindex < t.entitybank_s.size())
		pEvent->assetBankPath = t.entitybank_s[bankindex].Get();
	// These handles belong to the deleted object and must never be reused.
	pEvent->instanceProfile.newparticle.emitterid = -1;
	pEvent->instanceProfile.light.index = 0;
	pEvent->instanceProfile.iFlattenID = -1;
	pEvent->gridentity = bankindex;
	pEvent->grideleprof_trigger_waypointzoneindex = waypointzoneindex;
	pEvent->gridentityeditorfixed = editorfixed;
	pEvent->entitymaintype = maintype;
	pEvent->entitybankindex = bankindex;
	pEvent->gridentitystaticmode = staticflag;
	pEvent->gridentityhasparent = iHasParentIndex;
	pEvent->gridentityposx_f = x;
	pEvent->gridentityposy_f = y;
	pEvent->gridentityposz_f = z;
	pEvent->gridentityrotatex_f = rx;
	pEvent->gridentityrotatey_f = ry;
	pEvent->gridentityrotatez_f = rz;
	pEvent->gridentityrotatequatmode = quatmode;
	pEvent->gridentityrotatequatx_f = quatx;
	pEvent->gridentityrotatequaty_f = quaty;
	pEvent->gridentityrotatequatz_f = quatz;
	pEvent->gridentityrotatequatw_f = quatw;
	pEvent->gridentityscalex_f = scalex;
	pEvent->gridentityscaley_f = scaley;
	pEvent->gridentityscalez_f = scalez;

	// add to undo stack
	undosys_addevent(eUndoSys_Object, eUndoSys_Object_Delete, pEvent);
}

void undosys_object_deletewaypoint(int waypointindex, int e)
{
	if (waypointindex > 0)
	{
		sUndoSysEventObjectDeleteWaypoint* pEvent = new sUndoSysEventObjectDeleteWaypoint;

		pEvent->e = e;

		// For some reason, we can't access t.waypoint[waypointindex] here, outside of its cpp file.
		waypoint_delete_createundoredo(&pEvent->waypoint, &pEvent->waypointcoords[0], waypointindex);

		undosys_addevent(eUndoSys_Object, eUndoSys_Object_DeleteWaypoint, pEvent);
	}
}

// Object Change Pos/Rot/Scl
void undosys_object_changeposrotscl (int te, float x, float y, float z, float rx, float ry, float rz, int quatmode, float quatx, float quaty, float quatz, float quatw, float scalex, float scaley, float scalez )
{
	// create event data
	sUndoSysEventObjectChangePosRotScl* pEvent = new sUndoSysEventObjectChangePosRotScl;
	pEvent->e = te;
	pEvent->posx_f = x;
	pEvent->posy_f = y;
	pEvent->posz_f = z;
	pEvent->rotatex_f = rx;
	pEvent->rotatey_f = ry;
	pEvent->rotatez_f = rz;
	pEvent->rotatequatmode = quatmode;
	pEvent->rotatequatx_f = quatx;
	pEvent->rotatequaty_f = quaty;
	pEvent->rotatequatz_f = quatz;
	pEvent->rotatequatw_f = quatw;
	pEvent->scalex_f = scalex;
	pEvent->scaley_f = scaley;
	pEvent->scalez_f = scalez;

	// add to undo stack
	undosys_addevent(eUndoSys_Object, eUndoSys_Object_ChangePosRotScl, pEvent);
}

void undosys_object_ungroup(int index, std::vector<sRubberBandType> data)
{
	// create event data
	sUndoSysEventObjectUnGroup* pEvent = new sUndoSysEventObjectUnGroup;
	pEvent->groupindex = index;
	pEvent->groupData.resize(data.size());
	for (int i = 0; i < data.size(); i++)
	{
		pEvent->groupData.push_back(data[i]);
	}

	// add to undo stack
	undosys_addevent(eUndoSys_Object, eUndoSys_Object_UnGroup, pEvent);
}

void undosys_object_group(int index)
{
	// create event data
	sUndoSysEventObjectGroup* pEvent = new sUndoSysEventObjectGroup;
	pEvent->groupindex = index;
	
	// add to undo stack
	undosys_addevent(eUndoSys_Object, eUndoSys_Object_Group, pEvent);
}

// Object event payloads are owned by the undo/redo stack until consumed or cleared.
void undosys_object_freeevent(eUndoEventType eventtype, void* pEventData)
{
	if (!pEventData) return;
	switch (eventtype)
	{
	case eUndoSys_Object_Add: delete static_cast<sUndoSysEventObjectAdd*>(pEventData); break;
	case eUndoSys_Object_Delete: delete static_cast<sUndoSysEventObjectDelete*>(pEventData); break;
	case eUndoSys_Object_ChangePosRotScl: delete static_cast<sUndoSysEventObjectChangePosRotScl*>(pEventData); break;
	case eUndoSys_Object_DeleteWaypoint: delete static_cast<sUndoSysEventObjectDeleteWaypoint*>(pEventData); break;
	case eUndoSys_Object_Group: delete static_cast<sUndoSysEventObjectGroup*>(pEventData); break;
	case eUndoSys_Object_UnGroup: delete static_cast<sUndoSysEventObjectUnGroup*>(pEventData); break;
	default:
		OutputDebugStringA("IG UNDO: unknown object event type; cannot safely release payload\n");
		break;
	}
}

// Inspect copies of the pointer stacks only; ownership of payloads stays in the real stacks.
bool undosys_object_has_deletion_snapshots()
{
	for (int list = 0; list < 2; ++list)
	{
		auto events = g_UndoSysObjectStack[list];
		while (!events.empty())
		{
			const auto& item = events.top();
			if (item.event == eUndoSys_Object_Delete && item.pEventData)
				return true;
			events.pop();
		}
	}
	return false;
}

bool undosys_object_delete_bank_matches(const sUndoSysEventObjectDelete& event)
{
	const int bank = event.entitybankindex;
	return bank > 0 && bank <= g.entidmaster && bank < t.entitybank_s.size()
		&& !event.assetBankPath.empty()
		&& stricmp(event.assetBankPath.c_str(), t.entitybank_s[bank].Get()) == 0;
}

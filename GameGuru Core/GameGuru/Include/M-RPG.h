//----------------------------------------------------
//--- GAMEGURU - M-RPG
//----------------------------------------------------

// Includes
#include "cstr.h"
#include <string>

// Data structures
#ifndef COLLECTIONDEFINED
#define COLLECTIONDEFINED
struct collectionItemType
{
	int iEntityID; // points to present levels ENTID
	int iEntityElementE; // holds the cloned identical details of this modified collectable object in ELEPROF
	GUID definitionGUID = {};
	std::vector<cstr> collectionFields; // all attribute fields
};
struct collectionQuestType
{
	std::vector<cstr> collectionFields; // all attribute fields
};
#endif

// Externs
extern std::vector<cstr> g_collectionLabels;
extern std::vector<collectionItemType> g_collectionMasterList;
extern std::vector<collectionItemType> g_collectionList;
extern std::vector<cstr> g_collectionQuestLabels;
extern std::vector<collectionQuestType> g_collectionQuestMasterList;
extern std::vector<collectionQuestType> g_collectionQuestList;

// Prototypes
void init_rpg_system(void);
bool load_rpg_system(char* name);
bool save_rpg_system(char* name, bool bIncludeELEFile);
extern bool g_bChangedGameCollectionList;
void rpg_save_pending_collection_edits(char* name);
void rpg_draw_custom_collection_defaults(int collectionRow, int entityIndex);
void rpg_draw_project_collection_menu(bool writableProjectLevel);
// Save As: prepare collection files against an explicit destination owner, then rekey after publication.
bool rpg_stage_local_save_as(const char* sourceName, const char* destinationOwner,
    const char* stageDirectory, std::string& preparedOwner);
void rpg_commit_local_save_as(std::string& preparedOwner) noexcept;
cstr get_rpg_imagefinalfile(cstr entityfile);
bool fill_rpg_item_defaults_passedin(collectionItemType* item, int entid, int e, LPSTR pTitle, LPSTR pImageFile);
bool fill_rpg_item_defaults(collectionItemType* item, int entid, int e);
bool fill_rpg_quest_defaults(collectionQuestType* pItem, char* pName);
void refresh_rpg_parents_of_items(void);
bool refresh_collection_from_entities(bool bLoadingLevel);
int find_rpg_collectionindex (char* pName);

// IG-C3d2: detached committed physical definition and new-instance creation.
struct entitytype;
bool entity_decode_committed_collection_record(const std::vector<unsigned char>& bytes, int bank, entitytype& result);
bool rpg_get_committed_collection_spawn(const GUID& definition, entitytype& result);
// Fresh library selection only; true means the user chose a validated detached profile.
bool rpg_offer_editor_collection_defaults(int bank, const char* assetTitle, entitytype& result);
int entity_spawn_committed_collection(entitytype& record, float x, float y, float z);
// IG-C3d4: low-level identity-preserving allocation and guarded registry restore.
int entity_restore_committed_collection(entitytype& record, const GUID& identity,
    float x, float y, float z, float rx, float ry, float rz);
int persistent_restore_collection_instance(const GUID& instance);
int SpawnCollectionEntityCore(const char* key, float x, float y, float z);

// IG-C3d1b: load observation.
void rpg_shadow_begin_load(const char* file);
void rpg_shadow_capture_loaded(int e);
void rpg_shadow_end_load(bool valid);
void rpg_shadow_compare_live(const char* name);

// SPDX-License-Identifier: GPL-3.0-or-later
// Worn items drawn with their retail appearance (RetailItems): a character's item shown by the retail chain of its
// ItemID (ItemModifiedAppearance modifier 0 -> ItemAppearance -> ItemDisplayInfo 12.1.7, character/items/ItemAppearance.hpp)
// instead of its 3.3.5 display; an item of no retail row, or a file missing, as before (logged).
//
// Where the client composes a worn item (Wow.exe 3.3.5a, call sites counted in Wow.exe):
//  - in the world, a player's visible item holds its ItemID (VisibleItem_C +0x00); VisibleItem_C::GetDisplayID
//    (0x00758E50, 24 callers) turns it into the 3.3.5 display (the item cache's, else Item.dbc's). Its armour goes to
//    CCharacterComponent::AddItemBySlot (0x004F2880) from CGPlayer_C::EquipVisibleItem (0x006E08C0) and the helm and
//    cloak toggles; its weapons to CGUnit_C::AddHandItem (0x0072DBC0) through CGPlayer_C::GetVirtualItemDisplayID
//    (0x006E05D0: the visible items 15 to 17's GetDisplayID) and CGPlayer_C::GetVirtualItemDisplayRec;
//  - any other unit's weapons are its virtual items (CGUnitData m_unitVirtualItemSlotId +0xC8, ItemIDs): Item.dbc's
//    display of each (CGUnit_C m_virtualItemDisplayId +0x998), read by CGUnit_C::GetVirtualItemDisplayRec (0x0071F540,
//    reached only through CGUnit_C's table: `mov ecx, [ecx + eax*4 + 998h]`, then GetRecord);
//  - the selection screen and an existing character on the creation screen have the display only (the character
//    list, SMSG_CHAR_ENUM); a new character's start outfit is CharStartOutfit.dbc's displays
//    (CCharacterCreation::Dress 0x004E0FD0);
//  - every armour piece goes through CCharacterComponent::AddItem (0x004F2640, its 4 callers), every weapon through
//    CCharacterComponent::AddHandItem (0x004EACD0, 9 callers), each with a copy of its ItemDisplayInfo row
//    (WowClientDB_RLE<ItemDisplayInfoRec>::GetRecord 0x004CFD90, 52 call sites, the only reader of the table but the
//    stock GeosRenderPrep's and CGCorpse_C::PostInit's inlined lookups; ours replaces the first, the second sees
//    corpse displays only); the component keeps the display id (m_itemDisplayID[12] +0x428, its sections' layers
//    +0x1C of each CharacterSection) and reads its row again whenever it needs it: body textures
//    (CCharacterComponent::ItemsLoaded 0x004ED6D0 -> LoadItemComponentTexture 0x004E6FB0), geosets (GeosRenderPrep),
//    helm (AddHelm 0x004EF0D0 -> GetHelmModelFilePath 0x004EEFA0 -> ComposeHelmModelFilePath 0x004E7800), shoulders
//    (AddShoulders 0x004EF840, AreShoulderModelsCorrect, both through BuildShoulderItemPaths 0x004EF4B0), cloak
//    texture (AddCape 0x004F21E0).
// What is done:
//  - an item of a retail appearance gets a display id of its own (a tag, past every real display: 0x40000000 + n)
//    where its ItemID is known: VisibleItem_C::GetDisplayID, and the creation screen's retail outfit; where only the
//    display is known (the glue screens' AddItem and AddHandItem), the display's items of Item.dbc name the
//    appearance when they all have the same one (RetailItemsByDisplay);
//  - an item of no retail appearance by its ItemID (one the client's Item.dbc lacks: a generated item)
//    takes the retail ItemDisplayInfo of its display's id when the client has no row of it or its row draws nothing
//    and no item of Item.dbc names it (character/items/RetailDisplayRule.hpp; RetailItemsIconOnlyRows); with
//    RetailItemsPreferRetail, also when its row draws and the retail row of its id draws too, but for the ids of
//    RetailItemsPreferRetailKeep;
//  - GetRecord answers a tag with the item's 3.3.5 row (none: an empty one), its id the tag, its geoset groups the
//    retail ones and its body textures a marker for each section the retail display paints: the client lays its
//    layers out as for any item, and LoadItemComponentTexture loads the retail file there (the 3.3.5 one of that
//    section when the file is missing);
//  - the helm, the shoulders, the weapons and the cloak's texture take their retail files on a retail body; the
//    geosets of the groups past 20 and the helmet's hidden groups come from GeosRenderPrep (CharacterGeosets).
// A retail belt's buckle (its ModelType 0 model) is attached at the BeltBuckle attachment: character/items/BeltBuckles.hpp.
// An item's collection model (ModelType 1), which follows the character's bones: character/items/ItemCollections.hpp.
// A 3D cloak (ModelType 4): character/items/ItemCollections.hpp too (at the back, or following the bones).
// Not done: the HelmetAnimScaling of helmets (a bone flag 0x1000's animation blend, read by no code of the 3.3.5 client).

#pragma once

#include "character/items/ItemAppearance.hpp"
#include "client/Types.hpp"

#include <cstdint>
#include <vector>

namespace wxl_modern_m2::character::items
{
    struct Config
    {
        bool on = true;        ///< RetailItems
        bool byDisplay = true; ///< RetailItemsByDisplay: the glue screens' displays named by their items
        uint32_t outfit = 1;   ///< RetailCreationOutfit: 0 CharStartOutfit, 1 CharacterLoadout Preview (1), 2 Start (9)
        bool npcWeapons = true; ///< RetailItemsNpcWeapons: an NPC's weapons (its virtual items' ItemIDs) too
        bool trace = false;     ///< RetailItemsTrace: the trace of a retail item's layers
        bool helmGeosets = true; ///< RetailHelmGeosets: the helm model's groups 27 and 21 by AttachmentGeosetGroup
        bool wristGeosets = true; ///< RetailItemsWristGeosets: a wrist's collection model shows its group 23 alone
        bool emptiedSlots = true; ///< RetailItemsEmptiedSlots: RemoveItemBySlot/ByType's emptied slots lose their models
        bool collectionTextures = true; ///< RetailCollectionTextures: a collection's or 3D cloak's runtime textures bound
        bool shoulderGeosets = true; ///< RetailShoulderGeosets: a shoulder model's group 26 variant (character/items/ShoulderGeosets.hpp)
        bool iconOnlyRows = true; ///< RetailItemsIconOnlyRows: a display whose 3.3.5 row draws nothing, by the retail row of its id
        bool visualsFromRetail = true; ///< RetailItemsVisualsFromRetail: such a display's ItemVisual and ParticleColorID, the retail row's
        bool capesOwnSkeleton = true; ///< RetailCapesOwnSkeleton: a 3D cloak of a skeleton of its own at the back
        bool handRows = true; ///< RetailItemsHandRows: a weapon's display of no 3.3.5 row read before AddHandItem, its tag's row
        uint32_t capesAnimations = 2; ///< RetailCapesAnimations: how such a cloak takes its character's animation
        bool ownTextures = true; ///< RetailItemsOwnTextures: an attached model of no object skin named, drawn with its own textures
        bool attachedParticleColor = true; ///< RetailItemsAttachedParticleColor: a collection's or 3D cloak's emitters 11 to 13 recoloured by its row
        bool preferRetail = false; ///< RetailItemsPreferRetail: a display known alone whose 3.3.5 row draws, by the retail row of its id when it draws
        std::vector<uint32_t> preferRetailKeep; ///< RetailItemsPreferRetailKeep: the ids that keep their 3.3.5 row then (sorted)
    };
    void Configure(const Config& config);
    bool On();
    /// RetailItemsWristGeosets: a wrist item's collection model shows its group 23 (2301) alone, not the whole file.
    bool WristGeosets();
    /// RetailItemsEmptiedSlots: the slots RemoveItemBySlot and RemoveItemByType empty lose their retail models.
    bool EmptiedSlots();
    /// RetailItemsTrace.
    bool Tracing();
    /// RetailCollectionTextures: a collection's or 3D cloak's runtime textures (types past 2) bound from its display.
    bool CollectionTextures();
    /// RetailCapesOwnSkeleton: a 3D cloak whose key bones are a skeleton of its own (its SpineLow about its origin, not at
    /// a character's height) drawn at the back attachment with its own bones, not following the character's.
    bool CapesOwnSkeleton();
    /// RetailCapesAnimations: 0 such a cloak plays its Stand alone, 1 its character's animation by id, 2 as 1 with the
    /// substitutes of a display without flag 0x40 (character/items/ItemCollections.hpp).
    uint32_t CapesAnimations();
    /// RetailItemsAttachedParticleColor: a collection model's or 3D cloak's emitters of colour index 11 to 13 take the
    /// ParticleColor its display's row gives, as AddLink's models do.
    bool AttachedParticleColor();

    /// The ParticleColorID a tag's row gives the client (ItemDisplayInfo +0x60, as GetRecord answers it: the retail
    /// row's where the client's ParticleColor holds it); 0 for none or any id not a tag.
    uint32_t ParticleColorOfTag(uint32_t displayId);

    /// A ParticleColor row's colours laid on a model's emitters of colour index 11 to 13 (CM2Model::ReplaceParticleColor
    /// 0x00825410, which keeps the call for the model's load when it is not loaded yet), as the client's
    /// ReplaceParticleColor (0x004EA9E0) lays them for AddLink's models (0x004EAB2F). False, nothing laid, when the
    /// client's table has no row of the id (the client would paint every emitter green: 0xFF00FF00).
    bool LayParticleColor(client::CM2Model* model, uint32_t particleColor);

    /// Lays the hooks (false: not all in, every item keeps its 3.3.5 appearance).
    bool Install();

    /// RetailItemsPendingSlots (character/items/PendingSlots.hpp): its hook on CGPlayer_C::EquipVisibleItem, from Install.
    bool InstallPending();
    /// Each frame, in the world: the armour EquipVisibleItem left off a player, or found off its component while worn,
    /// laid once it can.
    void PendingFrame();
    /// The world entered (true) or left (false): PendingFrame walks the world's objects only in between.
    void PendingWorld(bool in);
    /// From RemoveItemBySlot and RemoveItemByType's hooks: one line per call that emptied item slots (`emptied` a mask
    /// of them), with its caller's return address `from` and the unit the component belongs to.
    void TellRemoval(const uint8_t* component, const char* what, uint32_t arg, uint32_t emptied, uintptr_t from);

    /// Whether a display id is a tag of this module.
    bool IsTag(uint32_t displayId);

    /// The retail display of a tag (false for any other id).
    bool RetailDisplay(uint32_t displayId, Display& out);

    /// The ItemID of a tag (0 for any other id).
    uint32_t ItemOfTag(uint32_t displayId);

    /// From GeosRenderPrep, a retail character's, after its items' own geosets: the geosets of the groups past 20 its
    /// retail items show (an item slot's display ids in `items`, 12 of them), then its retail helmet's hidden groups
    /// hidden again over them (they are hidden last).
    void ShowRetailGeosets(client::CM2Model* model, const uint32_t (&items)[12], uint32_t race, uint32_t sex);

    /// From GeosRenderPrep: a retail helmet's hidden groups (HelmetGeosetData by its HelmetGeosetVis of the sex and the
    /// race) hidden whole (their geoset 0 kept). False when the head is no retail item: the caller hides by the
    /// client's HelmetGeosetVisData.
    bool HideUnderRetailHelm(client::CM2Model* model, uint32_t headDisplay, uint32_t race, uint32_t sex);

    // The natives.
    int32_t __fastcall ItemDisplayInfo_GetRecord(void* db, void* edx, int32_t id, uint8_t* rec);
    uint32_t __fastcall VisibleItem_C_GetDisplayID(const int32_t* item, void* edx);
    void __fastcall CGPlayer_C_EquipVisibleItem(uint8_t* player, void* edx, const int32_t* item, int32_t slot);
    int32_t __fastcall CGUnit_C_GetVirtualItemDisplayRec(uint8_t* unit, void* edx, uint32_t slot, uint8_t* rec);
    void __fastcall CCharacterComponent_AddItem(uint8_t* self, void* edx, int32_t slot, const uint8_t* rec, int32_t visual);
    void __fastcall CCharacterComponent_AddItemById(uint8_t* self, void* edx, int32_t slot, int32_t display, int32_t visual);
    void* __fastcall CCharacterComponent_LoadItemComponentTexture(uint8_t* self, void* edx, const uint8_t* rec, uint32_t section);
    uint32_t __fastcall CCharacterComponent_ItemsLoaded(uint8_t* self, void* edx, int32_t wait);
    int32_t __fastcall CCharacterComponent_ComposeHelmModelFilePath(uint8_t* self, void* edx, const void* raceRec, const uint8_t* rec,
                                                                    char* buffer, uint32_t size);
    void __fastcall CCharacterComponent_AddHelm(uint8_t* self, void* edx, int32_t visual);
    int32_t __fastcall CCharacterComponent_BuildShoulderItemPaths(uint8_t* self, void* edx, uint8_t* rec, const uint8_t** displayRec,
                                                                  char* leftModel, char* rightModel, char* leftTexture, char* rightTexture);
    void __fastcall CCharacterComponent_AddShoulders(uint8_t* self, void* edx, int32_t visual);
    void __fastcall CCharacterComponent_AddCape(uint8_t* self, void* edx);
    int32_t __cdecl CCharacterComponent_AddHandItem(client::CM2Model* model, const uint8_t* rec, uint32_t invSlot, uint32_t sheathe,
                                                    uint32_t sheathed, uint32_t shield, uint32_t mainHand, int32_t visual);
    void __cdecl CCharacterCreation_Dress();
}

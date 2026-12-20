// SPDX-License-Identifier: GPL-3.0-or-later
// Worn items drawn with their retail appearance (character/items/RetailItems.hpp): the settings, the functions the
// module offers and the laying of the hooks.

#include "character/items/RetailItems.hpp"

#include "api/CreationOutfitApi.h"
#include "character/items/BeltBuckles.hpp"
#include "character/items/ItemAppearance.hpp"
#include "character/items/ItemCollections.hpp"
#include "character/items/ItemTables.hpp"
#include "character/items/RetailDisplayRule.hpp"
#include "character/items/RetailItemsInternal.hpp"
#include "character/looks/CharacterGeosets.hpp"
#include "client/Types.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CCharacterComponent.hpp"
#include "wxl/offsets/CCharacterCreation.hpp"
#include "wxl/offsets/CGUnit_C.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/ParticleColorRec.hpp"
#include "wxl/offsets/VisibleItem_C.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace wxl_modern_m2::character::items
{
    using namespace wxl_modern_m2::client;
    using namespace detail;

    namespace detail
    {
        Config g_config;
        bool g_installed = false;
        wxl::Hook<decltype(&ItemDisplayInfo_GetRecord)> g_getRecord;
        wxl::Hook<decltype(&VisibleItem_C_GetDisplayID)> g_getDisplayId;
        wxl::Hook<decltype(&CGUnit_C_GetVirtualItemDisplayRec)> g_virtualItemRec;
        wxl::Hook<decltype(&CCharacterComponent_AddItem)> g_addItem;
        wxl::Hook<decltype(&CCharacterComponent_AddItemById)> g_addItemById;
        wxl::Hook<decltype(&CCharacterComponent_LoadItemComponentTexture)> g_loadTexture;
        wxl::Hook<decltype(&CCharacterComponent_ComposeHelmModelFilePath)> g_composeHelm;
        wxl::Hook<decltype(&CCharacterComponent_AddHelm)> g_addHelm;
        wxl::Hook<decltype(&CCharacterComponent_BuildShoulderItemPaths)> g_shoulderPaths;
        wxl::Hook<decltype(&CCharacterComponent_AddShoulders)> g_addShoulders;
        wxl::Hook<decltype(&CCharacterComponent_AddCape)> g_addCape;
        wxl::Hook<decltype(&CCharacterComponent_AddHandItem)> g_addHandItem;
        wxl::Hook<decltype(&CCharacterCreation_Dress)> g_dress;
        wxl::Hook<decltype(&CCharacterComponent_ItemsLoaded)> g_itemsLoaded;
    }

    bool IsTag(uint32_t displayId) { return displayId >= kTagBase; }

    bool RetailDisplay(uint32_t displayId, Display& out)
    {
        Entry e;
        if (!EntryOf(displayId, e))
            return false;
        out = e.display;
        return true;
    }

    uint32_t ItemOfTag(uint32_t displayId)
    {
        Entry e;
        return EntryOf(displayId, e) ? e.item : 0;
    }

    void ShowRetailGeosets(CM2Model* model, const uint32_t (&worn)[12], uint32_t race, uint32_t sex)
    {
        if (!g_installed || !model)
            return;
        // Each group in turn; a geoset the model lacks leaves its group as the look set it (ShowItemGeoset; not confirmed
        // against retail).
        for (uint32_t slot = 0; slot < 12; ++slot)
        {
            Entry e;
            if (!EntryOf(worn[slot], e))
                continue;
            for (const Geoset& g : RetailGeosets(slot, e.display))
                character::ShowItemGeoset(model, g.group * 100 + 1, g.group * 100 + 99, g.group * 100 + g.value);
        }
        HideUnderRetailHelm(model, worn[0], race, sex);
    }

    bool HideUnderRetailHelm(CM2Model* model, uint32_t head, uint32_t race, uint32_t sex)
    {
        Entry e;
        if (!g_installed || !model || !EntryOf(head, e))
            return false;
        const uint32_t vis = e.display.helmVis[sex & 1];
        std::vector<uint32_t> groups;
        if (vis)
            Tables().HelmetHides(vis, race, groups);
        const auto show = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, int32_t)>(off::CM2Model::SetGeometryVisible);
        for (uint32_t group : groups)
            show(model, nullptr, group ? group * 100 + 1 : 1, group * 100 + 99, 0);
        return true;
    }

    void Configure(const Config& config)
    {
        g_config = config;
        g_gear = config.outfit == 2 ? WXL_NEW_CHAR_GEAR_START : WXL_NEW_CHAR_GEAR_PREVIEW;
    }
    bool On() { return g_installed && g_config.on; }
    bool WristGeosets() { return g_config.wristGeosets; }
    bool EmptiedSlots() { return g_config.emptiedSlots; }
    bool Tracing() { return g_config.trace; }
    bool CollectionTextures() { return g_config.collectionTextures; }
    bool CapesOwnSkeleton() { return g_config.capesOwnSkeleton; }
    uint32_t CapesAnimations() { return g_config.capesAnimations; }
    bool AttachedParticleColor() { return g_config.attachedParticleColor; }

    uint32_t ParticleColorOfTag(uint32_t displayId)
    {
        if (!g_installed || displayId < kTagBase)
            return 0;
        uint8_t row[rec::kSize];
        // The row the client reads for the tag (our GetRecord), its +0x60 the one AddLink hands ReplaceParticleColor.
        if (!ItemDisplayInfo_GetRecord(kItemDisplayInfoDb, nullptr, static_cast<int32_t>(displayId), row))
            return 0;
        return rec::U32(row, rec::m_particleColorID);
    }

    bool LayParticleColor(CM2Model* model, uint32_t particleColor)
    {
        if (!model || !InClientTable(off::g_particleColorDB, particleColor))
            return false;
        // ParticleColorRec (ReplaceParticleColor 0x004EAA44: `lea esi, [eax+10h]`,
        // then [esi-0Ch], [esi], [esi+0Ch], esi += 4): id, m_start[3], m_mid[3], m_end[3].
        namespace table = off::WowClientDB_T::fields;
        namespace field = off::ParticleColorRec::fields;
        const auto* p = reinterpret_cast<const uint8_t*>(off::g_particleColorDB);
        const int32_t minId = *reinterpret_cast<const int32_t*>(p + table::m_minID);
        const auto* const* byId = *reinterpret_cast<const uint8_t* const* const*>(p + table::m_recordsById);
        const uint8_t* row = byId[static_cast<int32_t>(particleColor) - minId];
        const auto replace = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, CImVector, CImVector, CImVector)>(off::CM2Model::ReplaceParticleColor);
        for (uint32_t i = 0; i < 3; ++i)
            replace(model, nullptr, 11 + i, *reinterpret_cast<const CImVector*>(row + field::m_start + 4 * i),
                    *reinterpret_cast<const CImVector*>(row + field::m_mid + 4 * i), *reinterpret_cast<const CImVector*>(row + field::m_end + 4 * i));
        return true;
    }

    bool Install()
    {
        if (!g_config.on)
            return false;
        namespace o = off::CCharacterComponent;
        const bool in =
            g_getRecord.Attach("WowClientDB_RLE<ItemDisplayInfoRec>::GetRecord", stock::kGetRecord, &ItemDisplayInfo_GetRecord) &&
            g_loadTexture.Attach("CCharacterComponent::LoadItemComponentTexture", o::LoadItemComponentTexture, &CCharacterComponent_LoadItemComponentTexture) &&
            g_composeHelm.Attach("CCharacterComponent::ComposeHelmModelFilePath", o::ComposeHelmModelFilePath, &CCharacterComponent_ComposeHelmModelFilePath) &&
            g_addHelm.Attach("CCharacterComponent::AddHelm", o::AddHelm, &CCharacterComponent_AddHelm) &&
            g_shoulderPaths.Attach("CCharacterComponent::BuildShoulderItemPaths", o::BuildShoulderItemPaths, &CCharacterComponent_BuildShoulderItemPaths) &&
            g_addShoulders.Attach("CCharacterComponent::AddShoulders", o::AddShoulders, &CCharacterComponent_AddShoulders) &&
            g_addCape.Attach("CCharacterComponent::AddCape", o::AddCape, &CCharacterComponent_AddCape) &&
            g_addHandItem.Attach("CCharacterComponent::AddHandItem", o::AddHandItem, &CCharacterComponent_AddHandItem) &&
            g_addItem.Attach("CCharacterComponent::AddItem", o::AddItem, &CCharacterComponent_AddItem) &&
            g_addItemById.Attach("CCharacterComponent::AddItem(display id)", off::CCharacterComponent::AddItem_4F2830, &CCharacterComponent_AddItemById) &&
            g_getDisplayId.Attach("VisibleItem_C::GetDisplayID", off::VisibleItem_C::GetDisplayID, &VisibleItem_C_GetDisplayID) &&
            (!g_config.trace || g_itemsLoaded.Attach("CCharacterComponent::ItemsLoaded", o::ItemsLoaded, &CCharacterComponent_ItemsLoaded));
        if (!in)
        {
            wxl::Log::Warn("items: not all hooks in: worn items keep their 3.3.5 appearance (RetailItems)");
            return false;
        }
        if (g_config.npcWeapons &&
            !g_virtualItemRec.Attach("CGUnit_C::GetVirtualItemDisplayRec", off::CGUnit_C::GetVirtualItemDisplayRec, &CGUnit_C_GetVirtualItemDisplayRec))
            wxl::Log::Warn("items: CGUnit_C::GetVirtualItemDisplayRec not hooked: NPCs' weapons keep their 3.3.5 display (RetailItemsNpcWeapons)");
        if (g_config.outfit && !g_dress.Attach("CCharacterCreation::Dress", off::CCharacterCreation::Dress, &CCharacterCreation_Dress))
            wxl::Log::Warn("items: CCharacterCreation::Dress not hooked: a new character wears CharStartOutfit (RetailCreationOutfit)");
        g_installed = true;
        InstallPending();
        if (buckles::Install())
            collections::Install();
        const bool published = wxl::Publish<WXL_CreationOutfitApi>(&g_outfitApi);
        wxl::Log::Info("items: wxl.creation-outfit version {} {} (C_CharacterCreation.SetSelectedPreviewGearType)", WXL_CREATION_OUTFIT_API_VERSION,
                       published ? "published" : "not published");
        wxl::Log::Info("items: worn items drawn with their retail appearance where their ItemID has one (RetailItems){}; the creation "
                       "screen's outfit: {}",
                       std::string(g_config.byDisplay ? ", the glue screens' displays by their items (RetailItemsByDisplay)" : "") +
                           (g_config.iconOnlyRows ? ", a display whose row draws nothing and no item names by the retail row of its id "
                                                    "(RetailItemsIconOnlyRows)"
                                                  : "") +
                           (g_config.preferRetail ? ", a display whose row draws by the retail row of its id when that row draws too, but for " +
                                                        std::to_string(g_config.preferRetailKeep.size()) +
                                                        " ids (RetailItemsPreferRetail, RetailItemsPreferRetailKeep)"
                                                  : std::string()) +
                           (g_config.handRows ? ", a weapon's display of no row the selection and creation screens and the DressUpModels read "
                                                "before AddHandItem by its tag's row (RetailItemsHandRows)"
                                              : ""),
                       g_config.outfit == 0 ? "CharStartOutfit" : g_config.outfit == 2 ? "CharacterLoadout Start (9)" : "CharacterLoadout Preview (1)");
        return true;
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// The retail characters' hooks and switches from their settings.

#include "character/Install.hpp"

#include "character/CharacterSettings.hpp"
#include "character/items/BeltBuckles.hpp"
#include "character/items/RetailDisplayRule.hpp"
#include "character/items/RetailItems.hpp"
#include "character/looks/CharacterGeosets.hpp"
#include "character/looks/FaceBones.hpp"
#include "character/looks/Looks.hpp"
#include "character/looks/PlayerModel.hpp"
#include "character/looks/SkinnedModels.hpp"
#include "character/sheet/SheetCompose.hpp"
#include "character/sheet/SkinSheet.hpp"
#include "character/sheet/SlotTextures.hpp"
#include "render/DiagnosticsSettings.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

namespace wxl_modern_m2::character
{
    namespace
    {
        // Composed slot textures kept.
        constexpr int kRetailSlotLayersMax = 64;
    }

    void Install(const ModernM2CharacterSettings& s, const ModernM2DiagnosticsSettings& diagnostics, bool loaded)
    {
        // Retail character models' geosets decided where the client decides a character's (character/looks/CharacterGeosets.hpp).
        character::Configure(s.RetailCharacters, s.RetailCharacterTextures, true);
        character::ConfigureLooks(s.RetailNpcLooks, s.RetailHdFallback, s.RetailHdFallbackHideCustom);
        character::ConfigureRaces(s.RetailRaceNpcs);
        character::face::Configure(s.RetailCharacters && s.RetailFaceBones);
        character::skinned::Configure(s.RetailCharacters && s.RetailSkinnedModels);
        character::face::ConfigureCopies(s.RetailCopyLooks);
        character::ConfigureItemGeosets(s.RetailItemGeosetChanges);
        character::ConfigureConditionalModels(s.RetailConditionalModels);
        character::ConfigureFixes(true, true);
        character::slots::Configure(true, static_cast<uint32_t>(kRetailSlotLayersMax));
        character::SetForcedChoices(s.ForcedChoices.c_str());
        // The lists other modules set (character/looks/Looks.hpp), before the hooks that tell a unit's component its player.
        character::looks::Configure(loaded && s.RetailCharacters && s.CharacterLooks, s.LookModelRebuild);
        if (loaded && !character::Install())
        {
            character::Configure(false, false, false);
            character::looks::Configure(false, s.LookModelRebuild);
            character::face::Configure(false);
            character::skinned::Configure(false);
            wxl::Log::Warn("models: CCharacterComponent::GeosRenderPrep or ApplyMonsterGeosets not replaced: retail characters show the client's geosets");
        }
        // The retail player model and its skin sheet (character/looks/PlayerModel.hpp, character/sheet/SkinSheet.hpp).
        character::skin::Configure({s.PlayerHdSheet, uint32_t(s.PlayerHdSheetActiveFormat), uint32_t(s.PlayerHdSheetOtherFormat),
                                    uint32_t(s.PlayerHdSheetDivisor), uint32_t(s.PlayerHdFileCacheMb), s.PlayerHdSheetShare,
                                    uint32_t(std::max(s.PlayerHdSheetCacheMb, 0))});
        character::skin::ConfigureKeepHidden(true);
        character::sheet::ConfigureOverlay(s.RetailSkinOverlay);
        const bool sheets = loaded && character::On() && s.PlayerHdSheet && character::skin::Install();
        if (s.PlayerHdSheet && !sheets)
            wxl::Log::Warn("models: the skin sheet compositor is not in: retail characters keep the client's sheet");
        // A mirror image of a race of no CharSections row (the Kul Tirans): its bytes and its component, its sheet the
        // compositor's.
        const bool composedRaces = character::ConfigureComposedRaces(sheets && s.RetailRaceComposed);
        wxl::Log::Info("models: a character of a race of no CharSections row whose skin is not baked (a mirror image) {}",
                       composedRaces ? "keeps its appearance bytes (ChrCustomizationConversion's values) and is composed as a retail "
                                       "character (RetailRaceComposed)"
                                     : "is the client's: its bytes put to 0, its component left as its constructor made it");
        character::player::Configure(sheets ? uint32_t(s.PlayerHdModel) : 0u);
        const bool players = sheets && s.PlayerHdModel && character::player::Install();
        if (s.PlayerHdModel && !players)
            wxl::Log::Warn("models: the retail player model is not in (it needs PlayerHdSheet): players keep their display");
        // A retail belt's buckle: its textures past the object skin and its group 18 (character/items/BeltBuckles.hpp), a
        // body model of ModelType 0 skinned to the character drawn as a collection, set before items::Install lays the
        // buckles.
        character::items::buckles::Configure(s.RetailBuckleTextures, s.RetailBuckleGeosets, s.RetailSkinnedAttachedModels);
        // Worn items drawn with their retail appearance (character/items/RetailItems.hpp): on the bodies of the retail
        // characters (it needs RetailCharacters for their geosets).
        character::items::Configure({loaded && character::On() && s.RetailItems, s.RetailItemsByDisplay, uint32_t(s.RetailCreationOutfit), s.RetailItemsNpcWeapons, diagnostics.RetailItemsTrace,
                                      true, true, true, true, true, s.RetailItemsIconOnlyRows, s.RetailItemsVisualsFromRetail,
                                      s.RetailCapesOwnSkeleton, s.RetailItemsHandRows,
                                      uint32_t(s.RetailCapesAnimations), s.RetailItemsOwnTextures, s.RetailItemsAttachedParticleColor,
                                      s.RetailItemsPreferRetail, character::items::retail_display::ParseIds(s.RetailItemsPreferRetailKeep.c_str())});
        if (loaded && character::On() && s.RetailItems)
            character::items::Install();
        // The service is published whatever the settings: off, it refuses the lists.
        if (loaded)
            character::looks::Install();
        static const char* const kFormats[] = {"A8R8G8B8", "DXT1", "DXT5"};
        wxl::Log::Info("models: players {}; retail characters' skin sheets {}",
                       !players ? "drawn by their display" : s.PlayerHdModel == 1 ? "drawn by their race's retail model: the active player and the selection screens (PlayerHdModel 1)"
                                                                                   : "drawn by their race's retail model (PlayerHdModel 2)",
                       sheets ? ("composed on a worker at their layout's size / " + std::to_string(s.PlayerHdSheetDivisor) + ", the active player's " +
                                 kFormats[std::clamp(s.PlayerHdSheetActiveFormat, 0, 2)] + ", the others' " + kFormats[std::clamp(s.PlayerHdSheetOtherFormat, 0, 2)] +
                                 " (PlayerHdSheet); " +
                                 (character::skin::Shares() ? "every sheet but the active player's shared by its request, one composition and one texture "
                                                              "for all the components of the same look and outfit, those no component shows kept up to " +
                                                                  std::to_string(s.PlayerHdSheetCacheMb) + " MiB (PlayerHdSheetShare, PlayerHdSheetCacheMb); "
                                                            : std::string("one sheet per component (PlayerHdSheetShare off); ")) +
                                 "their overlay layers (BlendMode 6) " +
                                 (s.RetailSkinOverlay ? "as the retail compositor's, the skin below deciding (RetailSkinOverlay)"
                                                      : "as the plain reading, the layer deciding (RetailSkinOverlay off)"))
                                    .c_str()
                              : "the client's");
        wxl::Log::Info("models: retail character models (a ChrModel of wxl.appearance) {}",
                       character::On() ? (s.RetailCharacterTextures ? "show the geosets and the hair, eye and jewelry textures of their customization recipe (RetailCharacters, RetailCharacterTextures)"
                                                                     : "show the geosets of their customization recipe (RetailCharacters)")
                                       : "show the client's geosets");
        wxl::Log::Info("models: retail characters' faces {}",
                       character::On() && character::face::On()
                           ? "take their Face choice's bone set (ChrCustomizationBoneSet of wxl.appearance, a .bone file) as their bones' "
                             "procedural transforms (RetailFaceBones)"
                           : "keep their model's rest shape (RetailFaceBones off, or no retail characters)");
        wxl::Log::Info("models: retail characters' skinned models (ChrCustomizationSkinnedModel: collection files) {}",
                       character::On() && character::skinned::On()
                           ? "are attached at their character's root and follow its bones by name (RetailSkinnedModels)"
                           : "are not drawn (RetailSkinnedModels off, or no retail characters)");
    }

    void Configure(const ModernM2CharacterSettings& s)
    {
        character::SetForcedChoices(s.ForcedChoices.c_str());
        character::looks::Configure(character::On() && s.CharacterLooks, s.LookModelRebuild);
    }
}

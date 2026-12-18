// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the retail characters: their geosets, looks, skin sheets, player model and items.

#pragma once

#include <wxl/Annotate.hpp>

#include <string>

struct WXL_SETTINGS("ModernM2") ModernM2CharacterSettings
{
    /// Retail character models (the ChrModel wxl.appearance pairs with a race and sex, a chunked model) show the
    /// geosets of their customization recipe: the client's appearance bytes made retail choices
    /// (ChrCustomizationConversion), each option without one given its first choice; their equipment then as the
    /// client sets it. Off: the client's geosets (0 to 2000 only). Read at start.
    WXL_SETTING() bool RetailCharacters = true;
    /// With RetailCharacters, a retail character's texture slots its component leaves empty (hair, eyes, jewelry:
    /// every slot but the skin sheet) given their recipe's texture (ChrCustomizationMaterial, TextureFileData). Off:
    /// left white. Read at start.
    WXL_SETTING() bool RetailCharacterTextures = true;
    /// With RetailCharacters, an NPC whose extra row names its look (CreatureDisplayInfoOption, wxl.appearance) takes
    /// those choices as they are, the options they leave out resolved as a character's. Off: its choices from the
    /// client's appearance bytes, as before. Read at start.
    WXL_SETTING() bool RetailNpcLooks = true;
    /// A character or NPC drawn by a chunked model whose race and sex wxl.appearance pairs with no ChrModel (a race not
    /// exported): the client's geosets below 2000, then the item groups of ItemDisplayInfo (20 to 23, 26 to 28) at
    /// their default x01, the boots' toes as a retail character's. Off: every geoset past 2000 left shown (earrings,
    /// necklaces and the rest all at once). Read at start.
    WXL_SETTING() bool RetailHdFallback = true;
    /// With RetailHdFallback, every other geoset past 2000 hidden too (the customization groups, 24, 25 and 29 on:
    /// chosen, as no recipe says which one shows). Off: only the item groups set, the others left shown. Read at start.
    WXL_SETTING() bool RetailHdFallbackHideCustom = true;
    /// With RetailCharacters, an NPC of a race CharSections has no row for (a race wxl-db2 adds to ChrRaces, the Kul
    /// Tirans' 32) whose race has a ChrModel and whose model is chunked: its component made ready from its baked skin,
    /// as the client makes one past its CharSections check. Off: such an NPC's component stays unready (the client's).
    /// Read at start.
    WXL_SETTING() bool RetailRaceNpcs = true;
    /// With RetailCharacters and PlayerHdSheet, a character of such a race whose skin is not baked (a mirror image,
    /// SMSG_MIRRORIMAGE_DATA: a unit dressed as a player): its five appearance bytes held to the values
    /// ChrCustomizationConversion gives them (wxl.appearance) where CCharacterComponent::ValidateComponentData, finding
    /// no CharSections row, puts all five to 0; and its component made ready past Init's CharSections check, its skin
    /// sheet the compositor's. Off: the client's (the bytes 0, the component left with its constructor's flags). Read
    /// at start.
    WXL_SETTING() bool RetailRaceComposed = true;
    /// With RetailCharacters, a retail character's face shape: its Face choice's bone set (ChrCustomizationBoneSet,
    /// wxl.appearance: a .bone file, one matrix a face bone) given to its model's bones as their procedural transforms,
    /// which the client's animation applies after each bone's animated rotation and scale (that order is not confirmed
    /// for the retail client). Off: every face of a race and sex keeps the model's rest shape. Read at start.
    WXL_SETTING() bool RetailFaceBones = true;
    /// With RetailCharacters, a retail character's skinned models (ChrCustomizationSkinnedModel: a mechagnome's arms,
    /// legs and head modifications, a demon hunter's horns and blindfold): each collection file of its look made a
    /// model of its own, attached at the character's root, its geosets the look's alone, its bones given the
    /// character's bone matrices of the same name every frame; the character's own geosets of the groups it covers
    /// hidden (a choice not confirmed for retail). Off: no skinned model is drawn. Read at start.
    WXL_SETTING() bool RetailSkinnedModels = true;
    /// With RetailCharacters, a look's changes to its items' geosets (ChrCustItemGeoModify, wxl.appearance): the
    /// cloak's geoset value shown as the one the look's choices name (an undead of "Mottled" or "Fresh" skin: 1502 to
    /// 1510 shown as 1511 to 1519). Off: the item's own geoset. Read at start.
    WXL_SETTING() bool RetailItemGeosetChanges = true;
    /// With RetailFaceBones and RetailSkinnedModels, a copy the client makes of a retail character's model (the unit
    /// frames' portrait, the character frame, dress-up: CM2Model::Initialize with a source) keeps its source's look:
    /// the bones its face's pose moved are given the same matrices and its skinned models stay attached (the client
    /// itself copies the geosets and the textures). Off: a copy has the model's rest face and no skinned model until
    /// a component of its own decides its geosets (a portrait has none). Read at start.
    WXL_SETTING() bool RetailCopyLooks = true;
    /// With PlayerHdModel, a player whose look's choices name a conditional model (ChrCustomizationCondModel,
    /// wxl.appearance: an orc man's "Upright" names CreatureModelData 10882, orcmaleupright.m2) is drawn by that model
    /// instead of its display's, in the world and on the selection and creation screens. No appearance byte decides it:
    /// until the retail choices travel, only ForcedChoices gives one (439). Off: the display's model. Read at start; a
    /// model is chosen when it is made (a new login, a race chosen again).
    WXL_SETTING() bool RetailConditionalModels = true;
    /// Developer: ChrCustomizationChoice ids (separated by spaces or commas) put in the look of the active player
    /// and of the interface's character models (selection, creation, paper doll, dress-up) in place of their
    /// option's choice, whatever their requirements, to see a choice the client's appearance bytes cannot give (an
    /// orc's "Upright" 439, an undead's "Mottled" skin 6528). A choice of another ChrModel's option does nothing;
    /// no other unit's look changes. Shown at the character's next geosets (an item put on or taken off, a new
    /// login). Empty: nothing forced. Followed live.
    WXL_SETTING() std::string ForcedChoices = "";
    /// With RetailCharacters, the lists of the "wxl.character-look" service (src/api/CharacterLookApi.h: a character's
    /// retail customization choices, one ChrCustomizationChoice an option, set by another module for the creation
    /// screen's character or for a player's GUID) are drawn: a kept entry stands for its option over the client's five
    /// appearance bytes, the other options keep the bytes' look (wxl.appearance); ForcedChoices still goes over them.
    /// Without a list a character is drawn exactly as before. Off: the lists are refused or kept and not drawn, every
    /// character its bytes' look. Followed live (every drawn character of a list is decided again).
    WXL_SETTING() bool CharacterLooks = true;
    /// With CharacterLooks, a list that names another model than the one drawn (ChrCustomizationCondModel: an orc
    /// man's "Upright") has the character's model made again at the next frame, through the client's own functions:
    /// in the world CGUnit_C::UpdateDisplayInfo(1), what a forced display update does; on the creation screen
    /// CCharacterCreation::InitCharacterComponents, what a change of sex does. Never on the selection screen. Off:
    /// the model is the look's at its next creation only (a new login, a race chosen again). Followed live.
    WXL_SETTING() bool LookModelRebuild = true;
    /// Developer: the script functions WXL_SetCharacterLook("choice ids" [, unit]), WXL_ClearCharacterLook([unit]),
    /// WXL_GetCharacterLook([unit]) and WXL_ListCharacterLook([unit]) (the options and choices of a character,
    /// written to the log), which set and read a list of the wxl.character-look service on the active player, the
    /// target, the selected character or the creation screen's. Read at start.
    WXL_SETTING() bool LookScript = true;
    /// Players drawn by the retail model of their race and sex (ChrModel.DisplayID, wxl.appearance) instead of their
    /// race's stock display, chosen by the client alone (the server still sends the stock display; no table changed): 0
    /// off, 1 the active player and the selection and creation screens, 2 every player too. A morph or a shapeshift is
    /// drawn as before. Needs PlayerHdSheet for its skin. Read at start.
    WXL_SETTING(range(0, 2)) int PlayerHdModel = 2;
    /// A character drawn by a chunked model of a ChrModel whose skin is not baked (the players of PlayerHdModel, NPCs
    /// of no baked skin) gets its skin sheet at its layout's size (2048x1024) from its recipe's layers and the client's
    /// armour, composed on a worker thread; its CPU copy given back at each upload (a device reset composes nothing).
    /// Off: the client's 256 or 512 sheet, on the wrong places of a retail model. Read at start.
    WXL_SETTING() bool PlayerHdSheet = true;
    /// The active player's sheet format: 0 A8R8G8B8 (10.7 MiB with its levels), 1 DXT1 (1.3 MiB), 2 DXT5 (2.7 MiB).
    /// Read at start.
    WXL_SETTING(range(0, 2)) int PlayerHdSheetActiveFormat = 0;
    /// Every other sheet's format (the other players, dress-up and selection models, NPCs): as above. DXT1: the retail
    /// body's batches (opaque material, one texture) never read the sheet's alpha. Read at start.
    WXL_SETTING(range(0, 2)) int PlayerHdSheetOtherFormat = 1;
    /// The sheet's size: the layout's divided by 1, 2 or 4 (2048x1024, 1024x512, 512x256). Read at start.
    WXL_SETTING(range(1, 4)) int PlayerHdSheetDivisor = 1;
    /// Recipe files (skins, faces, underwear) kept read once no sheet needs them, in MiB. Read at start.
    WXL_SETTING(range(0, 256), step = 8) int PlayerHdFileCacheMb = 32;
    /// Every sheet but the active player's (the other players, the dressed NPCs of a mirror image, dress-up and
    /// selection models) shared by what it is composed of (its size, format, recipe layers and armour layers): one
    /// composition and one texture for all the components of the same look and outfit, let go when none shows it. The
    /// client makes one per component (CCharacterComponent::CreateBaseTexture). Off: one sheet per component. The
    /// active player keeps its own. Read at start.
    WXL_SETTING() bool PlayerHdSheetShare = true;
    /// Shared sheets no component shows any more kept, up to this many MiB (an NPC that comes back into view, a
    /// respawn), the oldest let go first; 0: let go at once. A DXT1 sheet is 1.3 MiB. Read at start.
    WXL_SETTING(range(0, 512), step = 4) int PlayerHdSheetCacheMb = 16;
    /// A sheet's overlay layers (ChrModelTextureLayer.BlendMode 6: the human skin tones, the human woman's makeup, the
    /// night elves' eye glows, the orcs' and night elves' scars) painted as the retail compositor paints them
    /// (texturecompositing.bls, case 6: the skin below decides between darkening and lightening). Off: the plain
    /// reading, where the layer decides (a dark-red tone over a light skin turns it green). Read at start.
    WXL_SETTING() bool RetailSkinOverlay = true;
    /// A worn item drawn with its retail appearance (12.1.7): its ItemID's ItemModifiedAppearance (modifier 0) ->
    /// ItemAppearance -> ItemDisplayInfo, its body textures (ItemDisplayInfoMaterialRes, ComponentTextureFileData by
    /// race, sex and class), its helm, shoulders, weapons and cloak texture (ModelFileData, ComponentModelFileData), its
    /// geosets and its helmet's hidden groups (HelmetGeosetData); an item of no retail row, or a file the client lacks,
    /// keeps its 3.3.5 appearance (a log line each). Needs RetailCharacters. Read at start.
    WXL_SETTING() bool RetailItems = true;
    /// With RetailItems, on the selection and creation screens (which know an item's display, not its ItemID): a 3.3.5
    /// display whose items of Item.dbc all have the same retail appearance takes it (64 displays of 17 309 have
    /// several: they stay 3.3.5). Read at start.
    WXL_SETTING() bool RetailItemsByDisplay = true;
    /// With RetailItems, a new character's outfit on the creation screen: 0 CharStartOutfit (each item drawn retail by
    /// its display), 1 retail's preview gear (CharacterLoadout Purpose 1, Enum.NewCharGear Preview: the race and class
    /// choice), 2 retail's start gear (Purpose 9, Start: the customization). 1 and 2 are the first outfit: retail's
    /// screen then asks Preview or Start itself (C_CharacterCreation.SetSelectedPreviewGearType, through the
    /// wxl.creation-outfit service). Provisional. Read at start.
    WXL_SETTING(range(0, 2)) int RetailCreationOutfit = 1;
    /// With RetailItems, an NPC's weapons drawn by their ItemID's retail display too (its virtual items; weapons are no
    /// race's): the deployment gives 7 613 retail models a 3.3.5 model's path, 356 of them with no texture the 3.3.5
    /// display can replace (one colour for every variant) and 98 whose 3.3.5 texture is not the model's. Off: the 3.3.5
    /// display. Read at start.
    WXL_SETTING() bool RetailItemsNpcWeapons = true;
    /// With RetailItems, a retail belt's buckle (an attached model at BeltBuckle) gets its display's textures past its
    /// object skin (ItemDisplayInfoModelMatRes types 3, 4...), as a weapon's: the type 3 of the goblin warrior's buckle
    /// 228873 is the emissive third layer of its 0x8003 batches, drawn by ThirdLayers. Off: its object skin alone, that
    /// layer left out. Read at start.
    WXL_SETTING() bool RetailBuckleTextures = true;
    /// With RetailItems, a retail buckle shows one variant of its group 18: 1801 + its display's GeosetGroupOverride
    /// (AttachmentGeosetGroup[0] when 0), the group's others hidden. Off: every geoset of the file (the client's
    /// AddLink): a buckle of two variants (1801 and 1802 at the same place on 228873's) draws both. Chosen because the
    /// 12.1.7 displays come in pairs differing by GeosetGroupOverride alone, the mythic look's 1. Read at start.
    WXL_SETTING() bool RetailBuckleGeosets = true;
    /// With RetailItems, a body item's model of ModelType 0 (chest, belt, legs, feet, wrists, hands) whose file is
    /// skinned to the character (key bones, its SpineLow at a character's height: a whole outfit's collection file) is
    /// drawn as the slot's collection, following the bones, its slot's geosets alone (a belt's group 18), never at the
    /// buckle attachment 53 (the belts 173880 and 174049 of dressed Kul Tiras NPCs name
    /// collections_armor_kultirasnpccivilian_c_01 so; laid at the buckle, the whole outfit stood again about the waist,
    /// its collar above the head). Off: such a belt model is laid at attachment 53 whole, the other slots draw none.
    /// Not confirmed: that the retail client reads the file, not ModelType (its code is not read). Read at start.
    WXL_SETTING() bool RetailSkinnedAttachedModels = true;
    /// With RetailItems, a 3D cloak (ModelType 4) whose key bones are a skeleton of its own, about its origin (its
    /// SpineLow below 0.2 yd: wings, a murloc or a chicken on the back; 8 of the 12.1.7 cape files, item 276163's
    /// cape_special_ulatek_d_01_red) is drawn at the back attachment 12, all of its file, its own bones animated by its
    /// own sequences, as a cloak without key bones. Off: it follows the character's bones at its root as a skinned
    /// cloak, its geoset 0 hidden (only its particles drawn). Not confirmed: that retail draws such a file at the back.
    /// Read at start.
    WXL_SETTING() bool RetailCapesOwnSkeleton = true;
    /// With RetailCapesOwnSkeleton, how such a cloak takes its character's animation: 0 its Stand alone (the client
    /// starts any model on it); 1 the character's animation by id, from the sequence's start, blended by its blend
    /// time, the client's AnimationData fallback (Stand at the end) where the file lacks it: a murloc or a chicken on
    /// the back runs; 2 as 1, and a display without flag 0x40 (inherit animation: the wings) whose file lacks the
    /// character's animation plays its CustomSpell03 (215, wings opened) in the air (JumpStart, Jump, Fall) and its
    /// CustomSpell01 (213, its Stand twice as fast) moving (walk, run, sprint, JumpEnd...). 2's substitutes follow the
    /// creatures' AnimReplacement sets 70, 72 and 104 (not confirmed for retail). Read at start.
    WXL_SETTING(range(0, 2)) int RetailCapesAnimations = 2;
    /// With RetailItems, an item the client's Item.dbc lacks (the server's own entries: a generated item takes a retail
    /// item's name and look) drawn with the retail ItemDisplayInfo of its display's id when the client's row of that id
    /// draws nothing (no model, no texture: the icon alone, as with rows at retail ids) and no item of Item.dbc names
    /// it: in the world (armour and weapons), on the selection screen and in the dressing room. The icon stays the
    /// row's. A row that draws is never taken over. Off: such a row draws nothing. Read at start.
    WXL_SETTING() bool RetailItemsIconOnlyRows = true;
    /// With RetailItems, a display known by its id alone (a mirror image, a dressed NPC's items, an NPC's weapon or a
    /// player's item of no retail appearance by its ItemID, a glue screen's display no item of Item.dbc names alone)
    /// whose 3.3.5 row draws is drawn with the retail ItemDisplayInfo of the same id when the deployed retail row draws
    /// too (a model or a body texture), but for the ids of RetailItemsPreferRetailKeep. The two tables' ids name the
    /// same item almost always (31 510 of the 31 597 rows that draw in both). The icon stays the 3.3.5 row's, and a
    /// retail row that draws nothing (an icon, geosets alone) takes nothing. Off: a row that draws is never taken
    /// over. Read at start.
    WXL_SETTING() bool RetailItemsPreferRetail = false;
    /// With RetailItemsPreferRetail, the display ids that keep their 3.3.5 row (decimal numbers separated by spaces or
    /// commas): those whose retail row of the same id names other files, from 5.tools/retail-port/prefer_retail_keep.py
    /// of Ad Honores over the client's ItemDisplayInfo.dbc and the complete 12.1.7 tables. Empty: none. Read at start.
    WXL_SETTING() std::string RetailItemsPreferRetailKeep = "";
    /// With RetailItems, a retail appearance's glow and particle colour are its retail row's: the retail
    /// ItemDisplayInfo's ItemVisual and ParticleColorID, each only when the client's table (ItemVisuals, ParticleColor)
    /// has its row (an unknown particle colour paints every emitter green). A display drawn by the retail row of its id
    /// (RetailItemsIconOnlyRows) takes them as they are, else none; an item drawn by its ItemID's retail appearance (an
    /// imported retail item, a stock one) takes them where it has them, else keeps its 3.3.5 row's. The enchantment's
    /// glow is then left out by the client for an item with a glow of its own, as for any. Off: the 3.3.5 row's columns
    /// (ItemVisual only where the deployed data has it, the particle colour never for a retail display). Read at start.
    WXL_SETTING() bool RetailItemsVisualsFromRetail = true;
    /// With RetailItems, a weapon whose display the client's ItemDisplayInfo.dbc has no row of (a retail item the
    /// server knows and the client does not, e.g. 237739's 709255) drawn on the selection screen, on the creation
    /// screen (an existing character) and in every DressUpModel (the dressing room, the character sheet): their reading
    /// of its row before AddHandItem gets the row of its retail display's tag, as the world's
    /// VisibleItem_C::GetDisplayID does. Off: such a weapon is drawn in the world alone. Read at start.
    WXL_SETTING() bool RetailItemsHandRows = true;
    /// With RetailItems, an attached item model (weapon, shield, helm, shoulder) whose retail display names no object
    /// skin (ModelMaterialResourcesID 0, no ItemDisplayInfoModelMatRes row of type 2) and whose file draws none (its
    /// textures all its own, type 0: e.g. display 184694, knife_1h_stratholme_d_03.m2) drawn with its own textures.
    /// Off: such a model falls back to its 3.3.5 row, which for a display known alone draws nothing: the client's error
    /// cube. Read at start.
    WXL_SETTING() bool RetailItemsOwnTextures = true;
    /// With RetailItems, a retail item's collection model (ModelType 1) and 3D cloak (ModelType 4) take the particle
    /// colour their display's row gives (RetailItemsVisualsFromRetail) on their emitters of colour index 11 to 13, as
    /// the client gives it to the models it attaches itself (helm, shoulders, weapons, belt buckle: AddLink's
    /// ReplaceParticleColor). For example cloak 276163's sparks are red (ParticleColor 2726), not its file's yellow
    /// green. Off: such a model keeps its file's own colours. Read at start.
    WXL_SETTING() bool RetailItemsAttachedParticleColor = true;
};

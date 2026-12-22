// SPDX-License-Identifier: GPL-3.0-or-later
// The native compositor of a retail character's skin sheet (PlayerHdSheet): a component drawn by a chunked model of a
// ChrModel (wxl.appearance) whose skin is not baked gets its sheet at the layout's size (2048x1024,
// CharComponentTextureLayouts), composed on a worker thread from its recipe's layers (ChrModelTextureLayer,
// ChrCustomizationMaterial) and the client's armour layers, instead of the client's 256 or 512 square.
//
// Where the client composes (CCharacterComponent, Wow.exe 3.3.5):
//  - Update (0x004F18F0) takes the queue: a component of a request waits for its flag 2, then ProcessFinishedRequest
//    (0x004F0E80); else, its textures loaded, CreateComponentRequest (0x004F1790, the thread) or RenderPrepSections
//    (0x004F14A0, no thread);
//  - RenderPrep (0x004F1520) composes at once when asked to wait (VariationsLoaded / ItemsLoaded waited for): the
//    selection and creation screens (UpdateModelStreamingState 0x004E6AE0) then draw the model without asking again;
//  - the texture's callback (UpdateBaseTexture 0x004EFDF0) composes everything again at a Lock (RenderPrepAll
//    0x004EE2A0) and marks everything dirty at a Recreate.
// For a retail sheet, all of these are taken over: the request is the compositor's job (its flag 2 set when the worker
// is done), RenderPrep never composes on the main thread (it answers as when not asked to wait; a sheet already made
// keeps the model drawn while the next one composes; before the first, a caller that asked to wait has its model
// hidden by the client's own visibility bits until the first sheet is on it), RenderPrepAll never runs,
// and the texture is the compositor's own (TextureCreate with its own callback): Lock does nothing, Latch hands the
// composed sheet's CPU copy, Recreate keeps it (nothing composed again, no file read). The copy goes with the
// component (FreeComponent 0x004F16C0). Nothing keeps a component's or a model's address past it: the compositor's
// state is keyed by the component and dropped there, the worker's job owns copies of everything it reads. Before each
// request every body section's item textures are asked again (character/sheet/ArmourLayers.hpp): the client keeps
// only the dirty sections' between two sheets, and a sheet composed whole needs them all.
//
// Every sheet but the active player's is shared (PlayerHdSheetShare, character/sheet/SheetCache.hpp): a component whose
// composition request is one already composed, under way or idle shows that sheet's texture (a reference of it), and is
// composed whole; the active player keeps its own sheet (its dirty sections composed again over it).
//
// The recipe's files are read through the client's asynchronous file reads (AsyncFileReadObject), never through its
// texture cache: CACHEENTRY::LoadTexture (0x004F2BE0) allocates m_size & 0xFFFFF bytes (a 20-bit field, 0x004F2C94)
// and reads the whole file into them, so a file of 1 MiB or more (a 1024x1024 DXT5 face) overruns the heap there.

#pragma once

#include <cstddef>
#include <cstdint>

namespace wxl_modern_m2::character::skin
{
    /// The sheet's texture format: 0 A8R8G8B8, 1 DXT1, 2 DXT5.
    struct Config
    {
        bool on = true;             ///< PlayerHdSheet
        uint32_t activeFormat = 0;  ///< the active player's (the component of ComponentData flag 2)
        uint32_t otherFormat = 1;   ///< every other's
        uint32_t divisor = 1;       ///< the layout's size divided by 1, 2 or 4
        uint32_t fileCacheMb = 32;  ///< recipe files kept read once no sheet needs them
        bool share = true;          ///< PlayerHdSheetShare: every sheet but the active player's shared by its request
        uint32_t cacheMb = 16;      ///< PlayerHdSheetCacheMb: shared sheets no component shows kept up to this
    };
    void Configure(const Config& config);
    bool On();
    /// Whether sheets are shared (PlayerHdSheetShare, after Install: off without FreeComponent's hook).
    bool Shares();

    /// PlayerHdKeepHidden (before Install): a model hidden before its first sheet is hidden again when the client
    /// attaches it to another model (CM2Model::AttachToParent sets an attached model's visibility bits: the selection
    /// and creation screens attach the character to their background once it is chosen).
    void ConfigureKeepHidden(bool on);

    /// Lays the hooks (false: not all in, the client's compositor left whole).
    bool Install();

    /// Whether a component's skin sheet is the compositor's (a retail sheet): its look is whole when its sheet is on
    /// its model, not when its geosets are decided.
    bool Composes(const void* component);

    /// One armour texture a later source gives a section (the retail items: ItemDisplayInfoMaterialRes'
    /// ComponentSection 0 to 7 -> TextureFileData -> ComponentTextureFileData); pasted over the client's layers of that
    /// section, in `layer` order, as the client pastes its own.
    struct ArmourTexture
    {
        uint32_t section;    ///< the client's section, 0 to 7 (the sheet's section type of the same number)
        uint32_t fileDataId; ///< a BLP file
        uint32_t layer;      ///< paint order within the section
    };
    /// A source of armour textures for a component (null: none): writes at most `capacity`, returns the count. Called on
    /// the main thread when a composition is requested; the component's address is not to be kept.
    using ArmourSource = size_t (*)(const void* component, ArmourTexture* out, size_t capacity);
    void SetArmourSource(ArmourSource source);

    // The natives (Wow.exe's calling conventions).
    void __fastcall CCharacterComponent_CreateComponentRequest(uint8_t* self, void* edx);
    void __fastcall CCharacterComponent_ProcessFinishedRequest(uint8_t* self, void* edx);
    void __fastcall CCharacterComponent_RenderPrepSections(uint8_t* self, void* edx);
    void __fastcall CCharacterComponent_RenderPrepAll(uint8_t* self, void* edx);
    uint32_t __fastcall CCharacterComponent_RenderPrep(uint8_t* self, void* edx, int32_t wait);
    int32_t __cdecl CCharacterComponent_Update(const void* data, void* param);

    /// From CCharacterComponent::FreeComponent (character/looks/CharacterGeosets.cpp, its one detour): before the client's, a
    /// model this compositor hid shown again while it still lives; after it, the sheet dropped (its job left to finish on
    /// its own copies).
    void BeforeFree(uint8_t* component);
    void AfterFree(const void* component);

    /// The model visibility bits of CM2Model m_fFlags (+0x10) the client clears to hide a character model it draws
    /// without asking (CCharacterCreation::UpdateModelStreamingState 0x004E6AE0, CGDressUpModelFrame::UpdateModel
    /// 0x00597F40): 0x8 and 0x10000, or 0x80 and 0x20000 for a model attached to a parent (m_attachParent +0x48).
    /// HideModel returns the bits it cleared; ShowModel sets them again.
    uint32_t HideModel(void* model);
    void ShowModel(void* model, uint32_t bits);

    /// The retail sheet's texture callback (GxTexUserFunc): Lock and Unlock nothing, Latch the CPU copy's level,
    /// Recreate nothing.
    void __cdecl UpdateSheetTexture(uint32_t command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg,
                                    uint32_t& texelStrideInBytes, const void*& texels);
    /// A shared sheet's texture callback (character/sheet/SheetCache.hpp): its user argument the shared entry's id.
    void __cdecl UpdateSharedTexture(uint32_t command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg,
                                     uint32_t& texelStrideInBytes, const void*& texels);

    // For the tests: a component's sheet set up without the client (its CPU copy), what the callback saw.
    struct Counters
    {
        uint32_t latches = 0, recreates = 0, locks = 0, composed = 0, fileReads = 0, reused = 0;
    };
    Counters Seen();
    bool AdoptForTest(const void* component, uint32_t w, uint32_t h, uint32_t format);
    void ForgetForTest(const void* component);
}

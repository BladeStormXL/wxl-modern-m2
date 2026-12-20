// SPDX-License-Identifier: GPL-3.0-or-later
// A retail belt's buckle on a retail character (character/items/BeltBuckles.hpp): the client's part.

#include "character/items/BeltBuckles.hpp"

#include "character/looks/CharacterGeosets.hpp"
#include "character/items/ItemCollections.hpp"
#include "character/items/ItemTables.hpp"
#include "character/items/RetailItems.hpp"

#include "bind/FileNames.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CCharacterComponent.hpp"
#include "wxl/offsets/CGxTexFlags.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/ItemDisplayInfoRec.hpp"
#include "wxl/offsets/SFile.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/T.hpp"

#include <atomic>
#include <intrin.h>
#include <map>
#include <mutex>
#include <set>
#include <string>

namespace wxl_modern_m2::character::items::buckles
{
    using namespace wxl_modern_m2::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        // The client's functions (Wow.exe 3.3.5a; the conventions as RetailItems.cpp calls them).
        namespace stock
        {
            inline const auto FileExists = reinterpret_cast<int32_t(__stdcall*)(const char*)>(off::SFile::FileExists);
            /// CCharacterComponent::AddLink (0x004EAA70, cdecl: parent, link, model path, texture path, item visual, row).
            inline const auto AddLink = reinterpret_cast<void(__cdecl*)(CM2Model*, uint32_t, const char*, const char*, int32_t, const uint8_t*)>(
                off::CCharacterComponent::AddLink);
            inline const auto IsLoaded = reinterpret_cast<uint32_t(__fastcall*)(CM2Model*, void*, int32_t, int32_t)>(off::CM2Model::IsLoaded);
            inline const auto HasAttachment = reinterpret_cast<int32_t(__fastcall*)(CM2Model*, void*, uint32_t)>(off::CM2Model::HasAttachment);
            /// CM2Model::DetachAllChildrenById (0x00827560, thiscall id): each child at the id unlinked, released, freed
            /// at its last reference.
            inline const auto DetachAllChildrenById = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t)>(off::CM2Model::DetachAllChildrenById);
            /// CM2Model::ReplaceTexture (0x00825260, thiscall: texture type, texture), queued for a model still loading.
            inline const auto ReplaceTexture = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, CTexture*)>(off::CM2Model::ReplaceTexture);
            inline const auto SetGeometryVisible = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, int32_t)>(
                off::CM2Model::SetGeometryVisible);
            inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(HOBJECT__*)>(off::HandleClose);
            inline const auto CGxTexFlags_ctor = reinterpret_cast<void(__fastcall*)(CGxTexFlags*, void*, EGxTexFilter, uint32_t, uint32_t, uint32_t, uint32_t,
                                                                                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(off::CGxTexFlags::ctor);
            inline const auto TextureCreate = reinterpret_cast<CTexture*(__cdecl*)(const char*, CGxTexFlags, CStatus*, uint32_t)>(off::TextureCreate_4B9760);
            inline const auto GetGlobalStatusObj = reinterpret_cast<CStatus&(__cdecl*)()>(off::GetGlobalStatusObj);
        }

        void* const kItemDisplayInfoDb = reinterpret_cast<void*>(off::g_itemDisplayInfoDB);

        wxl::Hook<decltype(&CCharacterComponent_RemoveItem)> g_removeItem;
        wxl::Hook<decltype(&CCharacterComponent_RemoveItemBySlot)> g_removeItemBySlot;
        wxl::Hook<decltype(&CCharacterComponent_RemoveItemByType)> g_removeItemByType;
        bool g_installed = false;
        bool g_emptied = false; ///< RetailItemsEmptiedSlots, its two hooks in
        bool g_textures = true; ///< RetailBuckleTextures
        bool g_geosets = true;  ///< RetailBuckleGeosets
        bool g_skinned = true;  ///< RetailSkinnedAttachedModels

        /// CCharacterComponent::m_itemDisplayID's count (NUM_ITEM_SLOTS: +0x428 to +0x458).
        constexpr uint32_t kItemSlots = 12;

        // The minute's slots emptied by RemoveItemBySlot/ByType and the models taken off with them (main thread).
        std::atomic<uint32_t> g_emptiedSlots{0}, g_emptiedModels{0};

        /// The component's fields (CCharacterComponent: race +0x18, sex +0x1C, class +0x20, model +0x38,
        /// m_itemDisplayID[12] +0x428).
        struct Component
        {
            uint8_t* p;
            uint32_t Race() const { return *reinterpret_cast<const uint32_t*>(p + off::CCharacterComponent::fields::m_data_m_preferences_m_raceID); }
            uint32_t Sex() const { return *reinterpret_cast<const uint32_t*>(p + off::CCharacterComponent::fields::m_data_m_preferences_m_sexID); }
            uint32_t Class() const { return *reinterpret_cast<const uint32_t*>(p + 0x20); }
            CM2Model* Model() const { return *reinterpret_cast<CM2Model**>(p + off::CCharacterComponent::fields::m_data_m_model); }
            uint32_t Item(uint32_t slot) const { return reinterpret_cast<const uint32_t*>(p + off::CCharacterComponent::fields::m_itemDisplayID)[slot]; }
        };

        /// One line per key and kind, at most 256 of a kind.
        void Tell(bool warn, const char* kind, uint64_t key, const std::string& line)
        {
            static std::mutex lock;
            static std::set<std::pair<std::string, uint64_t>> told;
            static std::map<std::string, uint32_t> perKind;
            std::lock_guard<std::mutex> guard(lock);
            uint32_t& count = perKind[kind];
            if (count >= 256 || !told.insert({kind, key}).second)
                return;
            ++count;
            if (warn)
                wxl::Log::Warn("items: {}", line.c_str());
            else
                wxl::Log::Info("items: {}", line.c_str());
        }

        bool FileOf(uint32_t fdid, const char* extension, char (&out)[bind::kNameSize])
        {
            return fdid && bind::NameOf(fdid, extension, out) && stock::FileExists(out);
        }

        CM2Model* ChildAt(CM2Model* parent, uint32_t link)
        {
            for (CM2Model* child = parent ? parent->m_attachList : nullptr; child; child = child->m_attachNext)
                if (child->m_attachmentId == link)
                    return child;
            return nullptr;
        }

        bool HasChildAt(CM2Model* parent, uint32_t link) { return ChildAt(parent, link) != nullptr; }

        /// A texture as the client makes a model's (CM2Shared::Initialize: linear, mipmapped, wrapped), null when not made.
        CTexture* MakeTexture(const char* path)
        {
            CGxTexFlags flags;
            stock::CGxTexFlags_ctor(&flags, nullptr, GxTex_Linear, 0, 0, 0, 0, 0, 1, 0, 0, 0);
            flags.m_filter = GxTex_LinearMipLinear;
            flags.m_wrapU = 1;
            flags.m_wrapV = 1;
            return stock::TextureCreate(path, flags, &stock::GetGlobalStatusObj(), 0);
        }

        /// The buckle's textures past its object skin (its display's ItemDisplayInfoModelMatRes types 3, 4...), bound by
        /// type as RetailItems binds a weapon's (CM2Model::ReplaceTexture, queued while the model loads). The buckle is a
        /// new model each time (AddLink after Detach): nothing of a former display to undo. Unbound, a runtime texture
        /// is the shared model's solid white (CM2Shared::Initialize, TextureCreateSolid 0xFFFFFFFF), whose third layer
        /// render/TextureMatrices leaves out; bound, that layer is drawn (ThirdLayers): on
        /// belt_plate_raidwarriorgoblin_d_01 the type 3 is the emissive t2 of its two 0x8003 batches (texture combo
        /// [type 2, armorreflect4, type 3]), added after the light. What the item's line says is returned.
        std::string BindTextures(CM2Model* child, const Model& model, uint32_t item, uint64_t key)
        {
            std::string bound, missing;
            for (const Model::Texture& t : model.textures)
            {
                if (t.type == 2)
                    continue;
                char path[bind::kNameSize];
                CTexture* texture = FileOf(t.fdid, "blp", path) ? MakeTexture(path) : nullptr;
                if (!texture)
                {
                    missing += " " + std::to_string(t.type) + " (file " + std::to_string(t.fdid) + ")";
                    continue;
                }
                stock::ReplaceTexture(child, nullptr, t.type, texture);
                stock::HandleClose(reinterpret_cast<HOBJECT__*>(texture));
                bound += " " + std::to_string(t.type) + " (" + path + ")";
            }
            if (!missing.empty())
                Tell(true, "buckle-texture", key,
                     "item " + std::to_string(item) + ": belt buckle texture type" + missing +
                         " not in the client's files: not bound (the shared model's white; a third layer of it left out)");
            return bound.empty() ? std::string() : ", texture types" + bound + " bound (ItemDisplayInfoModelMatRes, RetailBuckleTextures)";
        }

        /// The buckle's group 18 shown by ShownGeoset (RetailBuckleGeosets): the client's AddLink shows every geoset of
        /// an attached model, so a file of two variants drew both, at the same place on the goblin warrior's. Hidden
        /// first, then the one shown (CM2Model::SetGeometryVisible keeps the calls of a model still loading). What the
        /// item's line says is returned.
        std::string ShowGeosets(CM2Model* child, const Display& display)
        {
            const uint16_t shown = ShownGeoset(display);
            stock::SetGeometryVisible(child, nullptr, 1800, 1899, 0);
            if (shown)
                stock::SetGeometryVisible(child, nullptr, shown, shown, 1);
            return ", group 18: " + (shown ? std::to_string(shown) : std::string("none")) + " shown (GeosetGroupOverride " +
                   std::to_string(display.geosetOverride) + ", RetailBuckleGeosets; 1801 + the override, not confirmed against retail)";
        }

        /// The buckle a model wears, detached (true: there was one).
        bool Detach(CM2Model* model)
        {
            if (!HasChildAt(model, kLink))
                return false;
            stock::DetachAllChildrenById(model, nullptr, kLink);
            return true;
        }

        std::string Who(const Wearer& w)
        {
            return "race " + std::to_string(w.race) + " sex " + std::to_string(w.sex);
        }
    }

    void AfterAddItem(uint8_t* component, int32_t slot, int32_t visual)
    {
        if (!g_installed || slot != static_cast<int32_t>(kWaistSlot) || !component || !items::On())
            return;
        const Component c{component};
        CM2Model* model = c.Model();
        if (!model)
            return;
        // The former belt's buckle goes first: the new belt may have none.
        Detach(model);
        const uint32_t tag = c.Item(kWaistSlot);
        Display display;
        if (!RetailDisplay(tag, display))
            return; // a 3.3.5 belt: no model (the 3.3.5 client has none for a belt)
        const uint32_t item = ItemOfTag(tag);
        const Wearer w{c.Race(), c.Sex(), c.Class()};
        const Choice choice = Choose(Tables(), display, w, g_skinned ? &collections::SkinnedToCharacter : nullptr, nullptr);
        const uint64_t key = (uint64_t{item} << 16) | (w.race << 1) | (w.sex & 1);
        if (choice.skinnedIndex >= 0)
        {
            char skinnedPath[bind::kNameSize];
            Tell(false, "buckle-skinned", (uint64_t{display.id} << 16) | (w.race << 1) | (w.sex & 1),
                 "item " + std::to_string(item) + " (" + Who(w) + "): belt ItemDisplayInfo " + std::to_string(display.id) + " model " +
                     std::to_string(choice.skinnedIndex) + " (ModelType 0, resource " + std::to_string(display.modelRes[choice.skinnedIndex]) +
                     ") " + (FileOf(choice.skinnedFile, "m2", skinnedPath) ? std::string(skinnedPath) : std::to_string(choice.skinnedFile)) +
                     " is skinned to the character (key bones, its SpineLow at a character's height): no buckle of it at attachment " +
                     std::to_string(kLink) + ", drawn as the belt's collection (RetailSkinnedAttachedModels)");
        }
        if (choice.kind == Kind::None)
            return;
        if (choice.otherLeft)
            Tell(false, "buckle-second", item,
                 "item " + std::to_string(item) + ": belt models " + std::to_string(display.modelRes[0]) + " and " + std::to_string(display.modelRes[1]) +
                     " both of ModelType 0: the first one alone at the buckle (not confirmed against retail)");
        if (!RetailBody(component))
        {
            Tell(false, "buckle-body", key,
                 "item " + std::to_string(item) + " (" + Who(w) + "): belt buckle not drawn: not a retail body (the 3.3.5 models have no "
                 "BeltBuckle attachment)");
            return;
        }
        if (choice.kind == Kind::NoFile)
        {
            Tell(true, "buckle-file", key,
                 "item " + std::to_string(item) + " (" + Who(w) + "): belt buckle resource " + std::to_string(display.modelRes[choice.modelIndex]) +
                     ": no ModelFileData file fits: no buckle");
            return;
        }
        uint32_t skin = 0;
        for (const Model::Texture& t : choice.model.textures)
            if (t.type == 2)
                skin = t.fdid;
            else if (!g_textures)
                Tell(false, "buckle-texture", (uint64_t{item} << 8) | t.type,
                     "item " + std::to_string(item) + ": belt buckle texture type " + std::to_string(t.type) + " (file " + std::to_string(t.fdid) +
                         ") not bound (RetailBuckleTextures off: its object skin alone)");
        char modelPath[bind::kNameSize], texturePath[bind::kNameSize];
        const bool haveModel = FileOf(choice.model.fdid, "m2", modelPath);
        const bool haveSkin = FileOf(skin, "blp", texturePath);
        if (!haveModel || !haveSkin)
        {
            Tell(true, "buckle-file", key,
                 "item " + std::to_string(item) + " (" + Who(w) + "): belt buckle " + (haveModel ? "" : "model " + std::to_string(choice.model.fdid) + " ") +
                     (haveSkin ? "" : "texture " + std::to_string(skin) + " ") + "not in the client's files: no buckle");
            return;
        }
        // The parent's attachment: a loaded model without it (no BeltBuckle in its skeleton) would drop the buckle;
        // a model still loading attaches it once its attachments are read, as the client does a helm.
        if (stock::IsLoaded(model, nullptr, 0, 0) && !stock::HasAttachment(model, nullptr, kLink))
        {
            Tell(true, "buckle-link", key,
                 "item " + std::to_string(item) + " (" + Who(w) + "): the character's model has no attachment " + std::to_string(kLink) +
                     " (BeltBuckle): no buckle");
            return;
        }
        uint8_t row[off::ItemDisplayInfoRec::fields::kSize];
        if (!ItemDisplayInfo_GetRecord(kItemDisplayInfoDb, nullptr, static_cast<int32_t>(tag), row))
            return;
        stock::AddLink(model, kLink, modelPath, texturePath, visual, row);
        CM2Model* child = ChildAt(model, kLink);
        std::string more;
        if (child && g_textures)
            more += BindTextures(child, choice.model, item, key);
        if (child && g_geosets)
            more += ShowGeosets(child, display);
        Tell(false, "buckle", key,
             "item " + std::to_string(item) + " (" + Who(w) + "): belt buckle " + modelPath + " (ItemDisplayInfo " + std::to_string(display.id) +
                 " model " + std::to_string(choice.modelIndex) + ", texture " + texturePath + ") at attachment " + std::to_string(kLink) +
                 " (BeltBuckle)" + (child ? more : std::string(": not attached")));
    }

    // CCharacterComponent::RemoveItem, Wow.exe 0x004EE460 (thiscall: item slot): a belt taken off takes its buckle, an
    // item its collection model (character/items/ItemCollections.hpp).
    void __fastcall CCharacterComponent_RemoveItem(uint8_t* self, void* edx, int32_t slot)
    {
        if (self && slot == static_cast<int32_t>(kWaistSlot))
            Detach(Component{self}.Model());
        collections::BeforeRemoveItem(self, slot);
        g_removeItem(self, edx, slot);
    }

    namespace
    {
        struct Displays
        {
            uint32_t id[kItemSlots] = {};
        };

        Displays DisplaysOf(uint8_t* component)
        {
            Displays d;
            for (uint32_t s = 0; s < kItemSlots; ++s)
                d.id[s] = Component{component}.Item(s);
            return d;
        }

        /// After RemoveItemBySlot or RemoveItemByType (`what`, its argument `arg`): each item slot they emptied (its
        /// display set before, 0 after) loses what RemoveItem's hook takes off, its buckle, its collection, its 3D
        /// cloak. Their switch carries RemoveItem inlined for item slots 2 to 10 (Wow.exe 0x004EE71B to 0x004EEAD8:
        /// m_itemDisplayID[slot] zeroed, g_removeItemHandlerTable's eight section functions run, no call to
        /// 0x004EE460; the head and the shoulders alone call it, 0x004EE6FD and 0x004EE70D): the world's way to take an
        /// item off (CGPlayer_C::UpdateInventoryComponent 0x006E1E10 -> RemoveItemBySlot), and HideCloak's.
        void AfterEmptied(uint8_t* self, const Displays& before, const char* what, uint32_t arg, uintptr_t from)
        {
            if (!self)
                return;
            CM2Model* model = Component{self}.Model();
            uint32_t emptied = 0;
            for (uint32_t s = 0; s < kItemSlots; ++s)
                if (before.id[s] && !Component{self}.Item(s))
                    emptied |= 1u << s;
            // Who took the armour off (RetailItemsPendingSlots' line, one a call).
            items::TellRemoval(self, what, arg, emptied, from);
            for (uint32_t s = 0; s < kItemSlots; ++s)
            {
                if (!before.id[s] || Component{self}.Item(s))
                    continue;
                uint32_t detached = s == kWaistSlot && Detach(model) ? 1 : 0;
                detached += collections::BeforeRemoveItem(self, static_cast<int32_t>(s));
                g_emptiedSlots.fetch_add(1, std::memory_order_relaxed);
                g_emptiedModels.fetch_add(detached, std::memory_order_relaxed);
                if (items::Tracing())
                {
                    static uint32_t n = 0;
                    Tell(false, "trace-emptied", ++n,
                         "trace: " + std::string(what) + "(" + std::to_string(arg) + ") emptied item slot " + std::to_string(s) + " (display id " +
                             std::to_string(before.id[s]) + ") of component " + std::to_string(reinterpret_cast<uintptr_t>(self)) + ": " +
                             std::to_string(detached) + " retail model(s) taken off (RetailItemsTrace)");
                }
            }
        }
    }

    // CCharacterComponent::RemoveItemBySlot, Wow.exe 0x004EE6D0 (thiscall: inventory slot).
    void __fastcall CCharacterComponent_RemoveItemBySlot(uint8_t* self, void* edx, uint32_t invSlot)
    {
        const Displays before = self ? DisplaysOf(self) : Displays{};
        g_removeItemBySlot(self, edx, invSlot);
        AfterEmptied(self, before, "RemoveItemBySlot", invSlot, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    }

    // CCharacterComponent::RemoveItemByType, Wow.exe 0x004EEB30 (thiscall: inventory type): the same inlined switch.
    void __fastcall CCharacterComponent_RemoveItemByType(uint8_t* self, void* edx, uint32_t invType)
    {
        const Displays before = self ? DisplaysOf(self) : Displays{};
        g_removeItemByType(self, edx, invType);
        AfterEmptied(self, before, "RemoveItemByType", invType, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    }

    void Configure(bool textures, bool geosets, bool skinnedModels)
    {
        g_textures = textures;
        g_geosets = geosets;
        g_skinned = skinnedModels;
    }

    bool SkinnedModels() { return g_skinned; }

    void TakeEmptiedCounts(uint32_t& slots, uint32_t& models)
    {
        slots = g_emptiedSlots.exchange(0, std::memory_order_relaxed);
        models = g_emptiedModels.exchange(0, std::memory_order_relaxed);
    }

    bool Install()
    {
        if (!g_removeItem.Attach("CCharacterComponent::RemoveItem", off::CCharacterComponent::RemoveItem, &CCharacterComponent_RemoveItem))
        {
            wxl::Log::Warn("items: CCharacterComponent::RemoveItem not hooked: no belt buckles (RetailItems)");
            return false;
        }
        g_installed = true;
        wxl::Log::Info("items: retail belts' buckles attached at the character's attachment {} (BeltBuckle) (RetailItems); their textures past the "
                       "object skin {} (RetailBuckleTextures); their group 18 {} (RetailBuckleGeosets)",
                       kLink, g_textures ? "bound from their display (a 0x8003 batch's emissive third layer drawn)" : "not bound (the third layer left out)",
                       g_geosets ? "shows 1801 + the display's GeosetGroupOverride alone (not confirmed against retail)" : "shows every variant (the client's AddLink)");
        wxl::Log::Info("items: {} (RetailSkinnedAttachedModels)",
                       g_skinned ? "a body item's model of ModelType 0 whose file is skinned to the character (key bones, its SpineLow at a "
                                   "character's height: a whole outfit's collection file) drawn as the slot's collection, following the bones, "
                                   "its slot's geosets alone; never at the belt's buckle attachment 53"
                                 : "a body item's model of ModelType 0 is a buckle on a belt (laid at attachment 53 whatever its file: a "
                                   "skinned collection file stands there whole, in its rest pose), none elsewhere");
        if (items::EmptiedSlots())
        {
            g_emptied = g_removeItemBySlot.Attach("CCharacterComponent::RemoveItemBySlot", off::CCharacterComponent::RemoveItemBySlot,
                                                  &CCharacterComponent_RemoveItemBySlot) &&
                        g_removeItemByType.Attach("CCharacterComponent::RemoveItemByType", off::CCharacterComponent::RemoveItemByType,
                                                  &CCharacterComponent_RemoveItemByType);
            if (g_emptied)
                wxl::Log::Info("items: an item slot emptied by RemoveItemBySlot or RemoveItemByType (an item taken off in the world, the "
                               "cloak hidden) takes off its retail models, collection, buckle and 3D cloak; their minute on the \"slots "
                               "emptied\" line (RetailItemsEmptiedSlots)");
            else
                wxl::Log::Warn("items: CCharacterComponent::RemoveItemBySlot/ByType not hooked: a retail model stays on once its item is "
                               "taken off in the world (RetailItemsEmptiedSlots)");
        }
        else
            wxl::Log::Info("items: RetailItemsEmptiedSlots off: a retail model stays on once its item is taken off in the world, until the "
                           "character is made again");
        return true;
    }
}

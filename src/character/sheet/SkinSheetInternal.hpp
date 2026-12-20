// SPDX-License-Identifier: GPL-3.0-or-later
// What the pieces of the retail skin sheet compositor share (SkinSheet.cpp, SkinSheetFrame.cpp, SkinSheetInputs.cpp,
// SkinSheetJobs.cpp, SkinSheetRecipe.cpp): the client's natives it calls, the component and sheet records, the state the
// hooks keep.

#pragma once

#include "character/sheet/SheetCache.hpp"
#include "character/sheet/SkinSheet.hpp"
#include "client/Types.hpp"

#include "wxl/Hook.hpp"
#include "wxl/abi/Appearance.h"
#include "wxl/offsets/CCharacterComponent.hpp"
#include "wxl/offsets/CGUnit_C.hpp"
#include "wxl/offsets/CGxTexFlags.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/SFile.hpp"
#include "wxl/offsets/free/A.hpp"
#include "wxl/offsets/free/C.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace wxl_modern_m2::character::skin
{
    namespace detail
    {
        namespace off = ::wxl::offsets;

        // ---- the client ----

        namespace stock
        {
            inline const auto GeosRenderPrep = reinterpret_cast<void(__fastcall*)(uint8_t*, void*)>(off::CCharacterComponent::GeosRenderPrep);
            inline const auto DestroyRenderTextures = reinterpret_cast<void(__fastcall*)(uint8_t*, void*)>(off::CCharacterComponent::DestroyRenderTextures);
            /// ItemsLoaded(wait), 0x004ED6D0 (thiscall, its result in al): the dirty sections' item textures asked and
            /// their m_layerMask bits set by whether each is read.
            inline const auto ItemsLoaded = reinterpret_cast<uint32_t(__fastcall*)(uint8_t*, void*, int32_t)>(off::CCharacterComponent::ItemsLoaded);
            inline const auto ReplaceTexture = reinterpret_cast<void(__fastcall*)(client::CM2Model*, void*, uint32_t, void*)>(off::CM2Model::ReplaceTexture);
            inline const auto CGxTexFlags_ctor = reinterpret_cast<void(__fastcall*)(client::CGxTexFlags*, void*, client::EGxTexFilter, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(off::CGxTexFlags::ctor);
            using TexFunc = void(__cdecl*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, void*, uint32_t&, const void*&);
            /// TextureCreate(width, height, format, dataFormat, flags, userArg, userFunc, name, defaultFilter), Wow.exe
            /// 0x004B9200 (cdecl): the overload CCharacterComponent::CreateBaseTexture calls.
            inline const auto TextureCreate = reinterpret_cast<void*(__cdecl*)(uint32_t, uint32_t, client::EGxTexFormat, client::EGxTexFormat, client::CGxTexFlags, void*, TexFunc, const char*, int32_t)>(off::TextureCreate_4B9200);
            inline const auto TextureGetGxTex = reinterpret_cast<void*(__cdecl*)(void*, int32_t, void*)>(off::TextureGetGxTex);
            /// GxTexUpdate(tex, minX, minY, maxX, maxY, immediate), 0x00681F20.
            inline const auto GxTexUpdate = reinterpret_cast<void(__cdecl*)(void*, int32_t, int32_t, int32_t, int32_t, int32_t)>(off::GxTexUpdate_681F20);
            inline const auto GxTexSetCannotUpdate = reinterpret_cast<void(__cdecl*)(void*)>(off::GxTexSetCannotUpdate);
            inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(void*)>(off::HandleClose);
            /// HandleDuplicate(handle), Wow.exe 0x0047BF70: one more reference (m_refcount + 1), the handle returned.
            inline const auto HandleDuplicate = reinterpret_cast<void*(__cdecl*)(void*)>(off::HandleDuplicate);
            inline const auto SFileOpenEx = reinterpret_cast<int32_t(__stdcall*)(void*, const char*, uint32_t, void**)>(off::SFile::OpenEx);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(void*, uint32_t*)>(off::SFileGetFileSize);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(void*)>(off::SFileCloseFile);
            inline const auto AsyncFileReadAllocObject = reinterpret_cast<void*(__cdecl*)()>(off::AsyncFileReadAllocObject);
            inline const auto AsyncFileReadObject = reinterpret_cast<void(__cdecl*)(void*, int32_t)>(off::AsyncFileReadObject);
            inline const auto AsyncFileReadDestroyObject = reinterpret_cast<void(__cdecl*)(void*)>(off::AsyncFileReadDestroyObject);
            inline const auto ActivePlayer = reinterpret_cast<uint8_t*(__cdecl*)()>(off::ClntObjMgrGetActivePlayerObj);
        }

        /// The component's fields (CCharacterComponent; atlas fields).
        struct Component
        {
            uint8_t* p;
            void* LinkNext() const { return *reinterpret_cast<void**>(p + 0x04); }
            uint32_t& Flags() const { return *reinterpret_cast<uint32_t*>(p + off::CCharacterComponent::fields::m_flags); }
            uint32_t& Dirty() const { return *reinterpret_cast<uint32_t*>(p + off::CCharacterComponent::fields::m_dirtySections); }
            uint32_t Race() const { return *reinterpret_cast<const uint32_t*>(p + off::CCharacterComponent::fields::m_data_m_preferences_m_raceID); }
            uint32_t Sex() const { return *reinterpret_cast<const uint32_t*>(p + off::CCharacterComponent::fields::m_data_m_preferences_m_sexID); }
            client::CM2Model* Model() const { return *reinterpret_cast<client::CM2Model**>(p + off::CCharacterComponent::fields::m_data_m_model); }
            uint32_t DataFlags() const { return *reinterpret_cast<const uint32_t*>(p + 0x3C); } // ComponentData m_flags
            void*& BaseTexture() const { return *reinterpret_cast<void**>(p + off::CCharacterComponent::fields::m_baseSkinTexture); }
            /// m_section[s] (0x3C bytes from +0x1D0): m_layerTex[7], m_layerItemDisplayId[7], m_layerMask.
            const uint8_t* LayerTex(uint32_t s, uint32_t l) const { return *reinterpret_cast<const uint8_t* const*>(p + 0x1D0 + s * 0x3C + l * 4); }
            uint32_t LayerMask(uint32_t s) const { return *reinterpret_cast<const uint32_t*>(p + 0x1D0 + s * 0x3C + 0x38); }
            void*& Request() const { return *reinterpret_cast<void**>(p + off::CCharacterComponent::fields::m_request); }
        };

        /// One composition handed to the worker (character/sheet/SheetCache.hpp): owned whole by it and by the sheet, or the
        /// shared entry, that asked.
        using Job = sheet::Job;
        using Entry = sheet::SharedSheets::Entry;

        /// What the client's CCharacterComponent::m_request reads of a request: its flags at +0 (bit 0 wanted, bit 1
        /// done; Update 0x004F18F0, SetDirtySections 0x004E8E20, the destructor 0x004EFCA0). The size of a
        /// CComponentRequest (0x108), zeroed, so no read past it finds anything.
        struct FakeRequest
        {
            uint32_t flags = 0;
            uint8_t rest[0x104] = {};
        };

        /// A component's retail sheet.
        struct Sheet
        {
            bool decided = false, retail = false;
            FakeRequest request;
            std::shared_ptr<const sheet::Mips> current; ///< the texture's CPU copy (Latch), its own or its shared entry's
            void* texture = nullptr;                    ///< the CTexture it made (the component's m_baseSkinTexture), not shared
            std::shared_ptr<Job> job;                   ///< its own composition (the active player's, PlayerHdSheetShare off)
            Entry* entry = nullptr;                     ///< the shared sheet it shows (one of its holders)
            Entry* wanted = nullptr;                    ///< the shared sheet it waits for (one of its holders)
            /// The look the asked sheet was built from: its subject's revision (character/looks/Looks.hpp), when it has one.
            bool askSubject = false;
            uint32_t askRevision = 0;
            std::vector<sheet::Rect> jobDirty;
            uint32_t chrModel = 0, extra = 0;
            uint32_t composed = 0;
            std::chrono::steady_clock::time_point asked{};
            bool waiting = false;
            void* hiddenModel = nullptr; ///< the model hidden until the first sheet (its component holds it)
            uint32_t hidden = 0;         ///< the visibility bits cleared on it
        };

        struct Layout
        {
            uint32_t w = 0, h = 0;
            std::vector<WXL_TextureSection> sections;
            sheet::Rect Of(uint32_t type) const
            {
                for (const WXL_TextureSection& s : sections)
                    if (s.sectionType == type)
                        return {s.x, s.y, s.width, s.height};
                return {};
            }
            /// A recipe layer's rectangle: the whole sheet for the mask -1, else the first section (table order) whose
            /// type's bit the mask has.
            sheet::Rect ForMask(uint32_t mask) const
            {
                if (mask == 0xFFFFFFFFu)
                    return {0, 0, w, h};
                for (const WXL_TextureSection& s : sections)
                    if (s.sectionType < 32 && (mask >> s.sectionType) & 1)
                        return {s.x, s.y, s.width, s.height};
                return {};
            }
        };

        /// A recipe file the jobs read (SkinSheetInputs.cpp).
        struct File
        {
            std::string name;
            std::shared_ptr<std::vector<uint8_t>> bytes;
            void* async = nullptr;
            bool ready = false, failed = false;
            uint64_t used = 0;
        };

        // ---- state ----

        extern Config g_config;
        extern ArmourSource g_armour;
        extern Counters g_seen;

        extern wxl::Hook<decltype(&CCharacterComponent_CreateComponentRequest)> g_create;
        extern wxl::Hook<decltype(&CCharacterComponent_ProcessFinishedRequest)> g_finished;
        extern wxl::Hook<decltype(&CCharacterComponent_RenderPrepSections)> g_sections;
        extern wxl::Hook<decltype(&CCharacterComponent_RenderPrepAll)> g_all;
        extern wxl::Hook<decltype(&CCharacterComponent_RenderPrep)> g_prep;
        extern wxl::Hook<decltype(&CCharacterComponent_Update)> g_update;

        /// The sheets shared between components (PlayerHdSheetShare), the main thread's.
        extern sheet::SharedSheets g_shared;
        extern std::unordered_map<const void*, std::unique_ptr<Sheet>> g_sheets; // the main thread's

        // ---- small helpers ----

        inline sheet::Mips::Format FormatOf(uint32_t setting)
        {
            return setting == 1 ? sheet::Mips::Dxt1 : setting == 2 ? sheet::Mips::Dxt5 : sheet::Mips::Argb;
        }
        inline const char* FormatName(sheet::Mips::Format f) { return f == sheet::Mips::Dxt1 ? "DXT1" : f == sheet::Mips::Dxt5 ? "DXT5" : "A8R8G8B8"; }

        /// The active player's component: ComponentData flag 2 (CGUnit_C::BuildComponentObject 0x0071D010, its guid the
        /// active player's), or the one its unit holds now (CGUnit_C +0xB4C: the character selection's component handed
        /// on, CGUnit_C::InitializeActivePlayerComponent 0x0071CFA0). The player read, not kept.
        inline bool Active(const Component& c)
        {
            if (c.DataFlags() & 2)
                return true;
            const uint8_t* player = stock::ActivePlayer();
            return player && *reinterpret_cast<void* const*>(player + off::CGUnit_C::fields::m_characterComponent) == c.p;
        }

        inline Sheet* Find(const void* component)
        {
            const auto it = g_sheets.find(component);
            return it != g_sheets.end() && it->second->retail ? it->second.get() : nullptr;
        }

        // ---- the pieces ----

        /// The layout of a ChrModel's sheet (SkinSheetInputs.cpp); false when it has none.
        bool LayoutOf(uint32_t chrModel, Layout& out);
        /// A warning told once for a (what, key) pair, at most 256 pairs (SkinSheetJobs.cpp).
        void LogOnce(const char* what, uint32_t key, const std::string& line);
        /// Read files no job holds dropped past the budget (SkinSheetInputs.cpp).
        void Trim();
        /// A recipe file, its read started the first time it is asked (SkinSheetInputs.cpp).
        File* Want(const std::string& name);
        /// Asks a component's composition (SkinSheetJobs.cpp).
        bool Ask(const Component& c, Sheet& s);
        /// The model hidden before the first sheet shown again (SkinSheetFrame.cpp).
        void Unhide(const Component& c, Sheet& s);
        /// The composed sheet put on the component's own texture, or a shared sheet on the component (SkinSheetRecipe.cpp).
        void Upload(const Component& c, Sheet& s, std::shared_ptr<const sheet::Mips> mips, const std::vector<sheet::Rect>& dirty);
        void UploadShared(const Component& c, Sheet& s, Entry* e);
        /// An entry let go by the cache: its texture let go (SkinSheetRecipe.cpp).
        void EvictShared(Entry& e);
    }
}

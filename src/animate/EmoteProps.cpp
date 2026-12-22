// SPDX-License-Identifier: GPL-3.0-or-later
// The props of a unit's emote (animate/EmoteProps.hpp).

#include "animate/EmoteProps.hpp"

#include "animate/AnimateSettings.hpp"

#include "bind/FileNames.hpp"
#include "client/Types.hpp"

#include "wxl/Db2.hpp"
#include "wxl/Log.hpp"
#include "wxl/Service.hpp"
#include "wxl/db2/Emotes.h"
#include "wxl/db2/SpellVisualAnim.h"
#include "wxl/db2/SpellVisualEffectName.h"
#include "wxl/db2/SpellVisualKitEffect.h"
#include "wxl/game/World.hpp"
#include "wxl/offsets/CGObject_C.hpp"
#include "wxl/offsets/CGUnitData.hpp"
#include "wxl/offsets/CGUnit_C.hpp"
#include "wxl/offsets/CGxTexFlags.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/SFile.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace wxl_modern_m2::animate::props
{
    using namespace wxl_modern_m2::client;

    namespace
    {
        namespace off = ::wxl::offsets;
        namespace world = ::wxl::game::world;

        // ---- The client -------------------------------------------------------------------------------------------
        /// CGObject_C::PlaySpellVisualKit(const PlaySpellVisuaKitData&), thiscall (0x00745230).
        using PlayKitFn = void(__fastcall*)(void* object, void* edx, const void* data);
        /// CGObject_C::ClearSpellEffect(uint32_t spellId, int32_t all), thiscall, `ret 8` (0x00743B40: the effect list
        /// +0xA8, an effect's spell id +0x18, the next +0x108).
        using ClearFn = void(__fastcall*)(void* object, void* edx, uint32_t spellId, int32_t all);
        /// SpellVisualsGetModelAttachRecCount(kitId), cdecl (0x007FA9F0; 0 past s_modelAttachRecByKitRecID's size).
        using AttachCountFn = int32_t(__cdecl*)(uint32_t kitId);
        /// SpellVisualsGetModelAttachRec(kitId, index), cdecl (0x007FAA20, unchecked: index < the count).
        using AttachRecFn = const uint8_t*(__cdecl*)(uint32_t kitId, int32_t index);
        /// CGUnit_C::IsInCombat(), thiscall, its answer in al (0x0071AFB0).
        using InCombatFn = bool(__fastcall*)(void* unit, void* edx);

        /// SpellVisualKitModelAttachRec +0x0C m_attachmentID (SpellVisualKitModelAttach.dbc: id, kit, effect
        /// name, attachment; -1 the model's base position).
        constexpr size_t kAttachAttachment = 0x0C;

        /// PlaySpellVisuaKitData, 0x34 bytes, as PH_SMSG_PLAY_SPELL_IMPACT 0x008006C0 lays it on its stack (0x0080072D-
        /// 0x0080075D: spell, kit, type, position, transport GUID, play animation 1, harmful, 0, -1, GUID, fade time).
        struct KitData
        {
            const void* spell = nullptr;    // +0x00 const SpellRec*
            const void* kit = nullptr;      // +0x04 const SpellVisualKitRec*
            uint32_t type = 0;              // +0x08 SPELL_VISUAL_KIT_TYPE: 2 an aura's state kit
            const void* position = nullptr; // +0x0C
            uint64_t transport = 0;         // +0x10
            uint32_t playAnim = 0;          // +0x18 0: PlaySpellVisualKit_PlayAnims plays nothing at once (but see BareKit)
            uint32_t harmful = 0;           // +0x1C
            uint32_t unused20 = 0;          // +0x20
            int32_t unused24 = -1;          // +0x24
            uint64_t someGuid = 0;          // +0x28
            uint32_t fadeTime = 0;          // +0x30
        };
        static_assert(sizeof(KitData) >= 0x34, "PlaySpellVisuaKitData");
        static_assert(offsetof(KitData, transport) == 0x10 && offsetof(KitData, playAnim) == 0x18 &&
                          offsetof(KitData, someGuid) == 0x28 && offsetof(KitData, fadeTime) == 0x30,
                      "PlaySpellVisuaKitData offsets");

        /// The client's spell record size (SpellRec 0x2A8): the stand-in record each emote's props are played under,
        /// zeroed but its id (no visual, no aura, no missile, no attribute: PlaySpellVisualKit reads only those).
        constexpr size_t kSpellRecSize = 0x2A8;
        // CEffect (CGObject_C::ClearSpellEffect 0x00743B4E-0x00743B63): +0x18 its spell id, +0x108 the next effect;
        // +0x00 its model, +0x20 its SpellVisualEffectNameRec (CEffect::InitFromUnit 0x006F7C40).
        constexpr size_t kEffectSpellId = 0x18, kEffectNext = 0x108, kEffectModel = 0x00, kEffectName = 0x20;

        // The client's texture calls, as character/items/BeltBuckles.cpp makes a model's.
        namespace stock
        {
            inline const auto FileExists = reinterpret_cast<int32_t(__stdcall*)(const char*)>(off::SFile::FileExists);
            inline const auto IsLoaded = reinterpret_cast<uint32_t(__fastcall*)(void*, void*, int32_t, int32_t)>(off::CM2Model::IsLoaded);
            inline const auto HasAttachment = reinterpret_cast<int32_t(__fastcall*)(void*, void*, uint32_t)>(off::CM2Model::HasAttachment);
            inline const auto ReplaceTexture = reinterpret_cast<void(__fastcall*)(void*, void*, uint32_t, CTexture*)>(off::CM2Model::ReplaceTexture);
            inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(HOBJECT__*)>(off::HandleClose);
            inline const auto CGxTexFlags_ctor = reinterpret_cast<void(__fastcall*)(CGxTexFlags*, void*, EGxTexFilter, uint32_t, uint32_t, uint32_t, uint32_t,
                                                                                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(off::CGxTexFlags::ctor);
            inline const auto TextureCreate = reinterpret_cast<CTexture*(__cdecl*)(const char*, CGxTexFlags, CStatus*, uint32_t)>(off::TextureCreate_4B9760);
            inline const auto GetGlobalStatusObj = reinterpret_cast<CStatus&(__cdecl*)()>(off::GetGlobalStatusObj);
            inline const auto PlayKit = reinterpret_cast<PlayKitFn>(off::CGObject_C::PlaySpellVisualKit);
            inline const auto Clear = reinterpret_cast<ClearFn>(off::CGObject_C::ClearSpellEffect);
            inline const auto AttachCount = reinterpret_cast<AttachCountFn>(off::SpellVisualsGetModelAttachRecCount);
            inline const auto AttachRec = reinterpret_cast<AttachRecFn>(off::SpellVisualsGetModelAttachRec);
            inline const auto InCombat = reinterpret_cast<InCombatFn>(off::CGUnit_C::IsInCombat);
            inline const auto TorsoAnim = reinterpret_cast<off::CGUnit_C::GetCurrentTorsoAnimIdFn>(off::CGUnit_C::GetCurrentTorsoAnimId);
        }

        // GUESSED: a quarter of a second between two reads of the units in view (a state shows its prop within it).
        constexpr ULONGLONG kScanMs = 250;
        constexpr ULONGLONG kSummaryMs = 60 * 1000;
        // A one-shot's prop: kept at least this long (its animation set), at most this long (GUESSED both).
        constexpr ULONGLONG kOneShotMinMs = 250, kOneShotMaxMs = 30 * 1000;
        // A held prop the client dropped (its effect gone: a display change, another kit's matching effect) is played
        // again at most this many times (GUESSED).
        constexpr uint32_t kRetries = 3;

        // The rules, checked at build time.
        static_assert(RoleKitOf(900) && RoleKitOf(900)->kit == 84024 && RoleKitOf(909)->kit == 84020 && RoleKitOf(69)->kit == 29521 &&
                          !RoleKitOf(1110) && !RoleKitOf(886) && !RoleKitOf(234) && RoleKitOf(1071)->kit == 216802,
                      "the role table, emote by emote");
        static_assert(Wanted(900, 84024, true, false, true) == 84024 && Wanted(900, 84024, false, false, true) == 0 &&
                          Wanted(900, 84024, true, true, true) == 0 && Wanted(900, 84024, true, false, false) == 0 &&
                          Wanted(0, 84024, true, false, true) == 0,
                      "a prop only on a living unit out of combat, its model loaded, in a state of a kit");
        static_assert(Reason(900, 908, true, false) == Off::Changed && Reason(900, 0, true, false) == Off::Ended &&
                          Reason(900, 900, false, false) == Off::Dead && Reason(900, 900, true, true) == Off::Combat &&
                          Reason(900, 900, true, false) == Off::Count,
                      "why a prop goes");
        static_assert(kSpellBase + 0xFFFF < 0x80000000u, "the props' spell ids stay positive");
        static_assert(HandSlot(1) == 0 && HandSlot(22) == 0 && HandSlot(2) == 1 && HandSlot(21) == 1 && HandSlot(19) == -1 && HandSlot(-1) == -1,
                      "the hands a kit's attaches hold in");
        static_assert(KitLoop(true, true, 1742, true) == 1742 && KitLoop(false, true, 1772, true) == -1 &&
                          KitLoop(true, false, 1742, true) == -1 && KitLoop(true, true, 1742, false) == -1 &&
                          KitLoop(true, true, -1, true) == -1,
                      "a kit's animation only for the emote's own kit, with EmotePropsKitAnims, a loop its model has");

        // ---- Settings ---------------------------------------------------------------------------------------------
        std::atomic<bool> g_enabled{true}, g_fill{true}, g_kitAnims{true}, g_freeHands{true};
        std::atomic<uint32_t> g_configSeq{1};
        uint32_t g_configSeen = 0;
        bool g_configured = false;
        bool g_inWorld = false;

        // ---- Retail's Emotes rows (wxl.db2) -----------------------------------------------------------------------
        struct EmoteRow
        {
            uint32_t kit = 0;
            int32_t anim = -1;
            std::string name;
        };
        const wxl::Service<wxl::Db2> g_db2;
        bool g_tablesTried = false;
        std::unordered_map<uint32_t, EmoteRow> g_emotes;
        /// Retail's SpellVisualEffectName.TextureFileDataID by name id, when set: the texture retail gives the model's
        /// object skin (type 2), which the client's SpellVisualEffectNameRec has no field for (the herbalism scythe
        /// axe_1h_herbalism_b_01, name 43731 -> 4533624, drawn the shared model's solid white without it).
        std::unordered_map<uint32_t, uint32_t> g_nameTextures;

        enum class Source : uint8_t { None, Own, Role };
        struct Resolved
        {
            uint32_t kit = 0;
            Source source = Source::None;
            const RoleKit* role = nullptr;
        };
        std::unordered_map<uint32_t, Resolved> g_resolved;

        // ---- Held props -------------------------------------------------------------------------------------------
        struct Held
        {
            uint32_t emote = 0, kit = 0;
            int32_t anim = -1;
            ULONGLONG since = 0;
            uint32_t effects = 0, retries = 0, scan = 0;
            bool posed = false; // false: its model had none of the kit's attachments
        };
        std::unordered_map<uint64_t, Held> g_states, g_oneShots;
        std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>> g_spells;
        // The kit rows played without their animation (BareKit) or with their retail loop (LoopKit), by kit: never freed,
        // the client's effects keep a pointer to them (CEffect +0x1C) for as long as they live.
        std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>> g_bareKits, g_loopKits;
        /// A kit's retail loop animation (its SpellVisualKitEffect of type 6, SpellVisualAnim: LoopAnimID), -1 none.
        std::unordered_map<uint32_t, int32_t> g_kitLoops;
        uint32_t g_scan = 0;
        ULONGLONG g_nextScan = 0, g_nextSummary = 0;

        // ---- Counts -----------------------------------------------------------------------------------------------
        enum Count : uint32_t
        {
            kPosedState,
            kPosedOneShot,
            kOneShotEnded,
            kReposed,
            kNoAttachment, // the unit's model has none of the kit's attachments: not played
            kHandsTaken,   // a role kit on a hand the unit's own item fills: not played (EmotePropsFreeHands)
            kTextured,     // an effect's model given its effect name's texture
            kOffFirst,     // + Off
            kCounts = kOffFirst + static_cast<uint32_t>(Off::Count)
        };
        uint32_t g_count[kCounts] = {}, g_last[kCounts] = {};
        double g_scanUsMax = 0.0, g_scanUsSum = 0.0;
        uint32_t g_scans = 0;
        std::unordered_set<uint64_t> g_seen;
        constexpr size_t kSeenMax = 4096; // GUESSED

        bool First(uint64_t key)
        {
            if (g_seen.size() >= kSeenMax)
                return false;
            return g_seen.insert(key).second;
        }

        uint32_t NameHash(const char* name)
        {
            uint32_t h = 2166136261u; // FNV-1a
            for (; name && *name; ++name)
                h = (h ^ static_cast<uint8_t>(*name)) * 16777619u;
            return h;
        }

        // ---- Reads ------------------------------------------------------------------------------------------------
        void* Model(void* unit) { return wxl::game::At<void*>(unit, off::CGObject_C::fields::m_worldModel); }

        bool Loaded(void* model) { return model && stock::IsLoaded(model, nullptr, 0, 0) != 0; }

        const char* ModelName(void* model)
        {
            const auto* m = static_cast<const CM2Model*>(model);
            return m && m->m_shared ? m->m_shared->m_fileName : "(no model)";
        }

        /// The client's SpellVisualKit row (g_spellVisualKitDB 0x00AD4A3C: m_maxID its last id, m_minID its first,
        /// m_recordsById its rows by id; as PH_SMSG_PLAY_SPELL_IMPACT reads it, 0x008006E4-0x008006FE).
        const void* KitRow(uint32_t id)
        {
            namespace table = off::WowClientDB_T::fields;
            const auto* db = reinterpret_cast<const uint8_t*>(off::g_spellVisualKitDB);
            const int32_t last = *reinterpret_cast<const int32_t*>(db + table::m_maxID);
            const int32_t first = *reinterpret_cast<const int32_t*>(db + table::m_minID);
            const auto* const* rows = *reinterpret_cast<const void* const* const*>(db + table::m_recordsById);
            const auto i = static_cast<int32_t>(id);
            if (!id || !rows || i < first || i > last)
                return nullptr;
            return rows[i - first];
        }

        int32_t KitAnim(const void* row, size_t at) { return row ? *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(row) + at) : -1; }

        /// A copy of a kit row (kKitRecSize bytes) with its start and loop animations set; kept in `store` for good.
        const void* KitCopy(std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>>& store, uint32_t id, const void* row, int32_t start,
                            int32_t loop, bool& made)
        {
            auto& copy = store[id];
            made = !copy;
            if (made)
            {
                copy = std::make_unique<uint8_t[]>(kKitRecSize);
                std::memcpy(copy.get(), row, kKitRecSize);
                std::memcpy(copy.get() + kKitStartAnim, &start, sizeof start);
                std::memcpy(copy.get() + kKitAnim, &loop, sizeof loop);
            }
            return copy.get();
        }

        /// The row a prop kit is played with when it plays no animation. An effect of an aura's state kit (type 2:
        /// effect flag 0x1000, from PlaySpellVisualKit's flags |= 0x21000) whose kit has an animation (SpellVisualKitRec
        /// +0x08 > 0) overrides the unit's base and torso animation for as long as it lives, whatever m_playAnim says:
        /// CGUnit_C::ApplyAttachmentAnimOverride 0x0071E400 walks the unit's effect list (+0xA8; CEffect +0x48 flags, +0x1C
        /// its kit, +0x108 the next) for the first such effect (0x0071E420-0x0071E444), from PlayBaseAnimation 0x007385C0
        /// and OnKeyBoneAnimEnd 0x00737BD0. A role table's kit carries the animation of the spell it comes from (wxl-db2
        /// RetailSpellAnimations: an AnimKit's first segment, past 505 its fallback; where the client's tables held
        /// their SpellVisualAnim rows, 16419's high chair 104 sat a drinking unit down, 84023's 1272 -> 188 LootHold
        /// knelt a scrubbing one, 46964's 38 Jump made a fishing one fall): a copy of the row, its start and loop
        /// animations -1, the emote's own animation left to play.
        const void* BareKit(uint32_t id)
        {
            const void* row = KitRow(id);
            if (!row)
                return row;
            const int32_t start = KitAnim(row, kKitStartAnim), loop = KitAnim(row, kKitAnim);
            if (start == -1 && loop == -1)
                return row; // nothing to set aside
            bool made = false;
            const void* bare = KitCopy(g_bareKits, id, row, -1, -1, made);
            if (made)
                wxl::Log::Info("emote props: kit {} played without the animation the client's row gives it, {} (start {}): the emote's "
                               "own plays in its place",
                               id, loop, start);
            return bare;
        }

        /// A kit's retail loop animation: its first SpellVisualKitEffect of type 6 (animation; wxl-db2's
        /// SpellVisualBuilder kAnim) names a SpellVisualAnim, whose LoopAnimID (int16, -1 none) is the id retail loops
        /// while the kit lives. Read once a kit through wxl.db2 (the Patch-DB rows); -1 when a row is missing or the kit
        /// animates by an AnimKit alone.
        int32_t RetailKitLoop(uint32_t kit)
        {
            if (const auto it = g_kitLoops.find(kit); it != g_kitLoops.end())
                return it->second;
            int32_t loop = -1;
            const wxl::Db2* db2 = g_db2.Get();
            const auto* effects = db2 && *db2 ? db2->Get<WXL_Db2SpellVisualKitEffectApi>() : nullptr;
            const auto* anims = db2 && *db2 ? db2->Get<WXL_Db2SpellVisualAnimApi>() : nullptr;
            if (effects && anims && effects->Status() == 1 && anims->Status() == 1)
            {
                WXL_Db2SpellVisualKitEffectRow e{};
                e.structSize = sizeof e;
                for (uint32_t i = 0, n = effects->ChildCount(kit); i < n; ++i)
                {
                    if (!effects->ChildAt(kit, i, &e) || e.effectType != 6)
                        continue;
                    WXL_Db2SpellVisualAnimRow a{};
                    a.structSize = sizeof a;
                    if (anims->Find(e.effect, &a))
                        loop = static_cast<int16_t>(a.loopAnimId & 0xFFFF);
                    else if (First((uint64_t(7) << 60) | e.effect))
                        wxl::Log::Info("emote props: kit {}: its animation effect {} names SpellVisualAnim {}, which the client's "
                                       "Patch-DB lacks: no animation",
                                       kit, e.id, e.effect);
                    break;
                }
            }
            return g_kitLoops[kit] = loop;
        }

        /// The kit row with its retail loop animation (start -1: the client's kit has one start animation, played once,
        /// and the override reads the loop alone, 0x0071E49C).
        const void* LoopKit(uint32_t id, int32_t loop)
        {
            const void* row = KitRow(id);
            if (!row)
                return row;
            bool made = false;
            const void* copy = KitCopy(g_loopKits, id, row, -1, loop, made);
            if (made)
                wxl::Log::Info("emote props: kit {} played with its retail loop animation {} (its SpellVisualAnim), over the "
                               "emote's own, as retail plays the kit an Emotes row names (EmotePropsKitAnims)",
                               id, loop);
            return copy;
        }

        /// CM2Model::HasSequence 0x00825EE0 (CM2Model_HasSequenceId 0x00825E00, no cap at 505), as RetailAnimIds reads it.
        bool ModelHas(void* model, int32_t anim)
        {
            return model && anim >= 0 &&
                   reinterpret_cast<off::CM2Model::HasSequence_825EE0Fn>(off::CM2Model::HasSequence_825EE0)(model, nullptr,
                                                                                                         static_cast<uint32_t>(anim)) != 0;
        }

        int32_t Attaches(uint32_t kit) { return stock::AttachCount(kit); }

        /// How many of the kit's model attaches the model has the attachment of (-1, the unit's place, counts).
        int32_t AttachesOn(void* model, uint32_t kit, int32_t& total)
        {
            total = Attaches(kit);
            int32_t on = 0;
            for (int32_t i = 0; i < total; ++i)
            {
                const uint8_t* rec = stock::AttachRec(kit, i);
                if (!rec)
                    continue;
                const int32_t attachment = *reinterpret_cast<const int32_t*>(rec + kAttachAttachment);
                if (attachment == -1 || stock::HasAttachment(model, nullptr, static_cast<uint32_t>(attachment)))
                    ++on;
            }
            return on;
        }

        /// The unit's effects played under `spellId` (its effect list, CGObject_C +0xA8).
        uint32_t Effects(void* unit, uint32_t spellId)
        {
            uint32_t n = 0;
            for (auto* e = wxl::game::At<uint8_t*>(unit, off::CGObject_C::fields::m_effectList); e;
                 e = *reinterpret_cast<uint8_t**>(e + kEffectNext))
                n += *reinterpret_cast<const uint32_t*>(e + kEffectSpellId) == spellId;
            return n;
        }

        /// The first of the kit's attachments whose hand holds one of the unit's own items (UNIT_VIRTUAL_ITEM_SLOT_ID,
        /// CGUnitData +0xC8), that item in `item`; -1 when none.
        int32_t HandTaken(void* unit, uint32_t kit, uint32_t& item)
        {
            const auto* data = wxl::game::At<const uint8_t*>(unit, off::CGUnit_C::fields::m_unit);
            if (!data)
                return -1;
            const auto* slots = reinterpret_cast<const uint32_t*>(data + off::CGUnitData::fields::m_unitVirtualItemSlotId);
            for (int32_t i = 0, n = Attaches(kit); i < n; ++i)
            {
                const uint8_t* rec = stock::AttachRec(kit, i);
                if (!rec)
                    continue;
                const int32_t attachment = *reinterpret_cast<const int32_t*>(rec + kAttachAttachment);
                const int32_t slot = HandSlot(attachment);
                if (slot >= 0 && slots[slot])
                {
                    item = slots[slot];
                    return attachment;
                }
            }
            return -1;
        }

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

        /// The unit's effects played under `spellId` whose effect name retail gives a texture: that texture bound to their
        /// model's object skin (CM2Model::ReplaceTexture 0x00825260, type 2, queued while the model loads), as retail
        /// draws an item model a kit attaches. Unbound, a type 2 texture is the shared model's solid white
        /// (CM2Shared::Initialize, TextureCreateSolid 0xFFFFFFFF; character/items/BeltBuckles.cpp). Returns how many were
        /// bound.
        uint32_t BindNameTextures(void* unit, uint32_t spellId)
        {
            uint32_t bound = 0;
            for (auto* e = wxl::game::At<uint8_t*>(unit, off::CGObject_C::fields::m_effectList); e;
                 e = *reinterpret_cast<uint8_t**>(e + kEffectNext))
            {
                if (*reinterpret_cast<const uint32_t*>(e + kEffectSpellId) != spellId)
                    continue;
                void* model = *reinterpret_cast<void**>(e + kEffectModel);
                const auto* name = *reinterpret_cast<const uint8_t* const*>(e + kEffectName);
                if (!model || !name)
                    continue;
                const uint32_t nameId = *reinterpret_cast<const uint32_t*>(name);
                const auto it = g_nameTextures.find(nameId);
                if (it == g_nameTextures.end())
                    continue;
                char path[bind::kNameSize] = {};
                const bool named = bind::NameOf(it->second, "blp", path);
                const bool exists = named && stock::FileExists(path);
                CTexture* texture = exists ? MakeTexture(path) : nullptr;
                if (texture)
                {
                    stock::ReplaceTexture(model, nullptr, 2, texture);
                    stock::HandleClose(reinterpret_cast<HOBJECT__*>(texture));
                    ++bound;
                    ++g_count[kTextured];
                }
                if (First((uint64_t(5) << 60) | nameId))
                    wxl::Log::Info("emote props: effect name {}: its object skin (type 2) {} texture {} ({}){}", nameId,
                                   texture ? "given" : "not given", it->second, named ? path : "no file name for it",
                                   texture ? ", retail's SpellVisualEffectName.TextureFileDataID"
                                   : named ? ": not in the client's files, the shared model's white stays"
                                           : ": the shared model's white stays");
            }
            return bound;
        }

        const void* SpellFor(uint32_t emote)
        {
            auto& rec = g_spells[emote];
            if (!rec)
            {
                rec = std::make_unique<uint8_t[]>(kSpellRecSize);
                std::memset(rec.get(), 0, kSpellRecSize);
                const uint32_t id = kSpellBase + emote;
                std::memcpy(rec.get(), &id, sizeof id); // SpellRec +0 m_id
            }
            return rec.get();
        }

        const char* EmoteName(uint32_t emote)
        {
            const auto it = g_emotes.find(emote);
            return it != g_emotes.end() && !it->second.name.empty() ? it->second.name.c_str() : "?";
        }

        /// A kit the client can show: its row, and at least one model attach.
        bool Shows(uint32_t kit) { return kit && KitRow(kit) && Attaches(kit) > 0; }

        // ---- Retail's Emotes, read once ---------------------------------------------------------------------------
        void ReadTables()
        {
            if (g_tablesTried)
                return;
            const wxl::Db2* db2 = g_db2.Get();
            if (!db2 || !*db2)
                return;
            g_tablesTried = true;
            // Emotes 12.1.7 (wxl/db2/Emotes.h, layout 0A598B68): the same file wxl-db2 serves the client's EmotesRec
            // from. Only its rows are read: an emote of the client's own Emotes.dbc with no row there names no kit.
            const auto* emotes = db2->Get<WXL_Db2EmotesApi>();
            const int status = emotes ? emotes->Status() : 0;
            if (status != 1)
            {
                wxl::Log::Warn("emote props: Emotes.db2 not read ({}): no emote names a kit, only the role table's give a prop",
                               status < 0 ? "the file does not match the declaration" : "absent");
            }
            else
            {
                uint32_t withKit = 0;
                WXL_Db2EmotesRow r{};
                r.structSize = sizeof r;
                for (uint32_t i = 0, n = emotes->Count(); i < n; ++i)
                {
                    if (!emotes->At(i, &r))
                        continue;
                    EmoteRow e;
                    e.kit = r.spellVisualKitId;
                    e.anim = static_cast<int16_t>(r.animId & 0xFFFF);
                    if (r.emoteSlashCommand)
                        e.name = r.emoteSlashCommand;
                    withKit += e.kit != 0;
                    g_emotes[r.id] = std::move(e);
                }
                wxl::Log::Info("emote props: Emotes.db2 read through wxl.db2: {} emotes, {} naming a SpellVisualKitID", g_emotes.size(),
                               withKit);
            }
            // SpellVisualEffectName 12.1.7 (wxl/db2/SpellVisualEffectName.h): the textures retail gives a name's model.
            const auto* names = db2->Get<WXL_Db2SpellVisualEffectNameApi>();
            if (names && names->Status() == 1)
            {
                WXL_Db2SpellVisualEffectNameRow r{};
                r.structSize = sizeof r;
                for (uint32_t i = 0, n = names->Count(); i < n; ++i)
                    if (names->At(i, &r) && r.textureFileDataId)
                        g_nameTextures[r.id] = r.textureFileDataId;
                wxl::Log::Info("emote props: SpellVisualEffectName.db2 read through wxl.db2: {} effect names give their model a texture",
                               g_nameTextures.size());
            }
            else
                wxl::Log::Warn("emote props: SpellVisualEffectName.db2 not read: a prop's object skin stays the shared model's white");
            // The role table, one line a choice (EmotePropsFill).
            for (const RoleKit& role : kRoleKits)
            {
                const auto row = g_emotes.find(role.emote);
                const bool own = row != g_emotes.end() && Shows(row->second.kit);
                const void* kitRow = KitRow(role.kit);
                const int32_t kitAnim = KitAnim(kitRow, kKitAnim);
                wxl::Log::Info("emote props: role table: emote {} {} -> kit {}, {}, from {}{}: {}", role.emote, EmoteName(role.emote), role.kit,
                               role.prop, role.from,
                               kitAnim > 0 ? std::string(", its animation ") + std::to_string(kitAnim) +
                                                 " set aside (a role kit's is another spell's: the emote's own plays)"
                                           : std::string(),
                               own ? "not used (the emote's own kit shows a model)"
                               : !kitRow ? "not in the client's SpellVisualKit (export, RetailLoneKits)"
                               : Attaches(role.kit) <= 0 ? "no model attach in the client"
                               : g_fill.load(std::memory_order_relaxed) ? "in the client, used"
                                                                        : "in the client, EmotePropsFill off");
            }
        }

        const Resolved& Resolve(uint32_t emote)
        {
            if (const auto it = g_resolved.find(emote); it != g_resolved.end())
                return it->second;
            Resolved r;
            const auto row = g_emotes.find(emote);
            const uint32_t own = row != g_emotes.end() ? row->second.kit : 0;
            if (Shows(own))
                r = {own, Source::Own, nullptr};
            else if (g_fill.load(std::memory_order_relaxed))
            {
                // The role table alone: never another emote's kit by a shared animation (69 STATE_USESTANDING shares
                // animation 63 with 873, whose kit 39610 is the skinning knife and sound).
                if (const RoleKit* role = RoleKitOf(emote); role && Shows(role->kit))
                    r = {role->kit, Source::Role, role};
                else if (role && First((uint64_t(4) << 60) | emote))
                    wxl::Log::Info("emote props: emote {} {}: the role table's kit {} ({}) {}: no prop", emote, EmoteName(emote), role->kit,
                                   role->prop, !KitRow(role->kit) ? "is not in the client's SpellVisualKit (not exported, or RetailLoneKits off)"
                                                                  : "shows no model in the client");
            }
            if (r.source != Source::Own && own && First((uint64_t(3) << 60) | own))
                wxl::Log::Info("emote props: emote {} {} names kit {}, which {}{}", emote, EmoteName(emote), own,
                               !KitRow(own) ? "the client's SpellVisualKit lacks (not exported, or wxl-db2's RetailLoneKits off)"
                                            : "shows no model in the client (its props: a procedure, an item in hand, not carried)",
                               r.source == Source::Role ? ": the role table's kit instead" : ": no prop");
            return g_resolved[emote] = r;
        }

        const char* SourceText(const Resolved& r)
        {
            switch (r.source)
            {
                case Source::Own: return "its Emotes row's SpellVisualKitID";
                case Source::Role: return "the role table's (EmotePropsFill)";
                default: return "none";
            }
        }

        // ---- Posing -----------------------------------------------------------------------------------------------
        void TakeOff(void* unit, uint32_t emote) { stock::Clear(unit, nullptr, kSpellBase + emote, 1); }

        /// Plays the emote's kit on the unit; false when its model has none of the kit's attachments.
        bool Pose(void* unit, uint64_t guid, uint32_t emote, uint32_t kit, bool oneShot, Held& held)
        {
            void* model = Model(unit);
            // A role kit leaves a hand the unit's own item fills to that item (EmotePropsFreeHands): the server often
            // gives a working unit its tool (creature_equip_template), which the work animations hold (136
            // EmoteWorkNoSheathe).
            if (g_freeHands.load(std::memory_order_relaxed) && Resolve(emote).source == Source::Role)
            {
                uint32_t item = 0;
                if (const int32_t hand = HandTaken(unit, kit, item); hand >= 0)
                {
                    ++g_count[kHandsTaken];
                    if (First((uint64_t(6) << 60) | (uint64_t(emote) << 32) | item))
                        wxl::Log::Info("emote props: emote {} {} of unit 0x{:016X} ({}): the role table's kit {} not played: its attachment {} "
                                       "is the hand of the unit's own item {} (EmotePropsFreeHands)",
                                       emote, EmoteName(emote), guid, ModelName(model), kit, hand, item);
                    return false;
                }
            }
            int32_t total = 0;
            const int32_t on = AttachesOn(model, kit, total);
            if (on == 0)
            {
                ++g_count[kNoAttachment];
                if (First((uint64_t(1) << 60) | (uint64_t(NameHash(ModelName(model))) << 24) | kit))
                    wxl::Log::Info("emote props: emote {} {} of unit 0x{:016X} ({}): kit {} not played: the model has none of its {} "
                                   "attachments",
                                   emote, EmoteName(emote), guid, ModelName(model), kit, total);
                return false;
            }
            // The kit's own animation: only for the kit the emote's own Emotes row names, a loop the model has (KitLoop),
            // on a state (a one-shot's kit lasts while the torso plays the emote's animation, which a loop would replace).
            const bool own = !oneShot && Resolve(emote).source == Source::Own;
            const int32_t retailLoop = own ? RetailKitLoop(kit) : -1;
            const bool modelHas = ModelHas(model, retailLoop);
            const int32_t loop = KitLoop(own, g_kitAnims.load(std::memory_order_relaxed), retailLoop, modelHas);
            if (own && retailLoop >= 0 && !modelHas && First((uint64_t(8) << 60) | (uint64_t(NameHash(ModelName(model))) << 24) | kit))
                wxl::Log::Info("emote props: emote {} {} of unit 0x{:016X} ({}): kit {}'s loop animation {} not played: the model has "
                               "no such sequence (the emote's own plays)",
                               emote, EmoteName(emote), guid, ModelName(model), kit, retailLoop);
            KitData data;
            data.spell = SpellFor(emote);
            data.kit = loop >= 0 ? LoopKit(kit, loop) : BareKit(kit);
            data.type = 2;
            stock::PlayKit(unit, nullptr, &data);
            held.emote = emote;
            held.kit = kit;
            held.since = GetTickCount64();
            held.effects = Effects(unit, kSpellBase + emote);
            BindNameTextures(unit, kSpellBase + emote);
            held.posed = true;
            ++g_count[oneShot ? kPosedOneShot : kPosedState];
            if (First((uint64_t(emote) << 32) | kit))
            {
                const Resolved& r = Resolve(emote);
                const std::string role = r.role ? std::string(": ") + r.role->prop + ", from " + r.role->from : std::string();
                wxl::Log::Info("emote props: emote {} {} ({}, animation {}) of unit 0x{:016X} ({}): kit {} played, {}{}; {} of its {} model "
                               "attaches on the model, {} effects; {}",
                               emote, EmoteName(emote), oneShot ? "one-shot" : "state", held.anim, guid, ModelName(model), kit, SourceText(r),
                               role.c_str(), on, total, held.effects,
                               loop >= 0 ? "its retail loop animation " + std::to_string(loop) + " over the emote's"
                                         : std::string("the emote's own animation"));
            }
            return true;
        }

        void Drop(Off why) { ++g_count[kOffFirst + static_cast<uint32_t>(why)]; }

        bool InCombat(void* unit) { return stock::InCombat(unit, nullptr); }

        // ---- The scan ---------------------------------------------------------------------------------------------
        void Visit(uint64_t guid, void* unit)
        {
            const auto* data = wxl::game::At<const uint8_t*>(unit, off::CGUnit_C::fields::m_unit);
            if (!data)
                return;
            const uint32_t state = *reinterpret_cast<const uint32_t*>(data + off::CGUnitData::fields::m_unitNpcEmotestate);
            const auto it = g_states.find(guid);
            if (!state && it == g_states.end())
                return;
            const bool alive = *reinterpret_cast<const int32_t*>(data + off::CGUnitData::fields::m_unitFieldHealth) > 0;
            const bool combat = InCombat(unit);
            const bool ready = Loaded(Model(unit));
            const uint32_t kit = state ? Resolve(state).kit : 0;
            const uint32_t want = Wanted(state, kit, alive, combat, ready);
            if (it != g_states.end())
            {
                Held& held = it->second;
                held.scan = g_scan;
                if (held.emote == state && held.kit == want)
                {
                    // Still held: played again when the client dropped its effects (a display change...).
                    if (held.effects && !Effects(unit, kSpellBase + held.emote) && held.retries < kRetries)
                    {
                        ++held.retries;
                        ++g_count[kReposed];
                        Held again = held;
                        if (Pose(unit, guid, held.emote, held.kit, false, again))
                            again.retries = held.retries, held = again;
                    }
                    return;
                }
                const Off why = Reason(held.emote, state, alive, combat);
                if (held.posed)
                {
                    TakeOff(unit, held.emote);
                    // Off::Count: the same state, its model not loaded any more (a display change): as a change.
                    Drop(why == Off::Count ? Off::Changed : why);
                }
                g_states.erase(it);
            }
            if (!want)
                return;
            Held held;
            const auto row = g_emotes.find(state);
            held.anim = row != g_emotes.end() ? row->second.anim : -1;
            held.scan = g_scan;
            if (Pose(unit, guid, state, want, false, held))
                g_states[guid] = held;
            else
            {
                // Not playable on this model: remembered as held with no effect, not tried again each scan.
                held.emote = state, held.kit = want, held.effects = 0, held.retries = kRetries;
                g_states[guid] = held;
            }
        }

        void Scan()
        {
            const auto start = std::chrono::steady_clock::now();
            ++g_scan;
            world::ForEachObject(world::kTypeMaskUnit, [](unsigned long long guid, void* unit) {
                Visit(guid, unit);
                return true;
            });
            for (auto it = g_states.begin(); it != g_states.end();)
                if (it->second.scan != g_scan)
                {
                    // Out of view: the client released the unit, its effects with it.
                    if (it->second.posed)
                        Drop(Off::Gone);
                    it = g_states.erase(it);
                }
                else
                    ++it;
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            g_scanUsMax = us > g_scanUsMax ? us : g_scanUsMax;
            g_scanUsSum += us;
            ++g_scans;
        }

        void OneShots(ULONGLONG now)
        {
            for (auto it = g_oneShots.begin(); it != g_oneShots.end();)
            {
                void* unit = world::ResolveObject(it->first, world::kTypeMaskUnit);
                if (!unit)
                {
                    Drop(Off::Gone);
                    it = g_oneShots.erase(it);
                    continue;
                }
                const Held& h = it->second;
                const uint32_t torso = stock::TorsoAnim(unit, nullptr);
                const ULONGLONG age = now - h.since;
                if ((age >= kOneShotMinMs && torso != static_cast<uint32_t>(h.anim)) || age >= kOneShotMaxMs)
                {
                    TakeOff(unit, h.emote);
                    ++g_count[kOneShotEnded];
                    it = g_oneShots.erase(it);
                }
                else
                    ++it;
            }
        }

        void TakeAllOff()
        {
            for (auto* map : {&g_states, &g_oneShots})
            {
                for (const auto& [guid, h] : *map)
                    if (void* unit = world::ResolveObject(guid, world::kTypeMaskUnit); unit && h.posed)
                    {
                        TakeOff(unit, h.emote);
                        Drop(Off::Setting);
                    }
                map->clear();
            }
        }

        void Write(const char* when)
        {
            uint32_t d[kCounts];
            bool any = false;
            for (uint32_t i = 0; i < kCounts; ++i)
            {
                d[i] = g_count[i] - g_last[i];
                any |= d[i] != 0;
                g_last[i] = g_count[i];
            }
            if (!any && g_states.empty() && g_oneShots.empty())
                return;
            const auto off = [&](Off o) { return d[kOffFirst + static_cast<uint32_t>(o)]; };
            const uint32_t taken = off(Off::Changed) + off(Off::Ended) + off(Off::Dead) + off(Off::Combat) + off(Off::Gone) + off(Off::Setting);
            wxl::Log::Info("emote props ({}): {} posed ({} states, {} one-shots), {} taken off ({} state changed, {} state ended, {} dead, "
                           "{} in combat, {} out of view, {} EmoteProps off; a model reloaded counts as a change), {} one-shots ended, {} played "
                           "again after the client dropped them, {} not played (no attachment of the kit on the model), {} left to the unit's own "
                           "item (EmotePropsFreeHands), {} effects given their effect name's texture; held now: {} states, {} one-shots; "
                           "{} scans, {:.0f} us on average, {:.0f} us at most",
                           when, d[kPosedState] + d[kPosedOneShot], d[kPosedState], d[kPosedOneShot], taken, off(Off::Changed),
                           off(Off::Ended), off(Off::Dead), off(Off::Combat), off(Off::Gone), off(Off::Setting), d[kOneShotEnded],
                           d[kReposed], d[kNoAttachment], d[kHandsTaken], d[kTextured], g_states.size(), g_oneShots.size(), g_scans,
                           g_scans ? g_scanUsSum / g_scans : 0.0, g_scanUsMax);
            g_scans = 0;
            g_scanUsSum = g_scanUsMax = 0.0;
        }
    }

    void Configure(const ModernM2AnimateSettings& settings)
    {
        const bool enabled = settings.EmoteProps, fill = settings.EmotePropsFill, kitAnims = settings.EmotePropsKitAnims,
                   freeHands = settings.EmotePropsFreeHands;
        const bool was = g_enabled.exchange(enabled), wasFill = g_fill.exchange(fill), wasAnims = g_kitAnims.exchange(kitAnims),
                   wasHands = g_freeHands.exchange(freeHands);
        const bool first = !g_configured;
        g_configured = true;
        if (!first && was == enabled && wasFill == fill && wasAnims == kitAnims && wasHands == freeHands)
            return;
        g_configSeq.fetch_add(1, std::memory_order_release);
        wxl::Log::Info("emote props: {}{}{}{}{}", first ? "" : "from now ",
                       enabled ? "a unit in an emote of a kit holds its props (EmoteProps)" : "no prop (EmoteProps off)",
                       enabled ? (fill ? ", an emote without a kit taking the role table's (EmotePropsFill)" : ", only the kits the rows name") : "",
                       enabled ? (kitAnims ? ", the retail loop animation of a kit the emote's own row names over the emote's, when the "
                                             "model has it (EmotePropsKitAnims; a role kit's set aside)"
                                           : ", the emote's own animation (every kit's set aside)")
                               : "",
                       enabled && fill ? (freeHands ? ", a role kit only in hands the unit's own items leave free (EmotePropsFreeHands)"
                                                    : ", a role kit even in a hand holding the unit's own item")
                                       : "");
    }

    void WorldEntered()
    {
        g_inWorld = true;
        g_states.clear();
        g_oneShots.clear();
        g_resolved.clear();
        g_nextScan = 0;
    }

    void WorldLeft()
    {
        if (g_inWorld)
            Summary("world leave");
        g_inWorld = false;
        // The client releases every object, their effects with them.
        g_states.clear();
        g_oneShots.clear();
    }

    void Frame()
    {
        if (!g_inWorld || !g_configured)
            return;
        const ULONGLONG now = GetTickCount64();
        if (const uint32_t seq = g_configSeq.load(std::memory_order_acquire); seq != g_configSeen)
        {
            const bool first = g_configSeen == 0;
            g_configSeen = seq;
            g_resolved.clear();
            if (!first)
                TakeAllOff(); // the next scan poses again what the settings now give
        }
        if (!g_enabled.load(std::memory_order_relaxed))
            return;
        ReadTables();
        if (!g_tablesTried)
            return;
        if (!g_oneShots.empty())
            OneShots(now);
        if (now >= g_nextScan)
        {
            g_nextScan = now + kScanMs;
            Scan();
        }
        if (now >= g_nextSummary)
        {
            const bool first = g_nextSummary == 0;
            g_nextSummary = now + kSummaryMs;
            if (!first)
                Write("the last minute");
        }
    }

    void OneShot(void* unit, uint32_t emote, int32_t anim)
    {
        if (!g_inWorld || !g_configured || !unit || !g_enabled.load(std::memory_order_relaxed))
            return;
        ReadTables();
        if (!g_tablesTried)
            return;
        const uint32_t kit = Resolve(emote).kit;
        if (!kit || !Loaded(Model(unit)))
            return;
        const uint64_t guid = world::Guid(unit);
        if (const auto it = g_oneShots.find(guid); it != g_oneShots.end())
        {
            TakeOff(unit, it->second.emote);
            ++g_count[kOneShotEnded];
            g_oneShots.erase(it);
        }
        Held held;
        held.anim = anim;
        if (Pose(unit, guid, emote, kit, true, held))
            g_oneShots[guid] = held;
    }

    void Summary(const char* when) { Write(when); }
}

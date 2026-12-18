// SPDX-License-Identifier: GPL-3.0-or-later
// A unit's animation past the client's 506 played when its model has it (animate/RetailAnimIds.hpp).

#include "animate/RetailAnimIds.hpp"

#include "animate/AnimateSettings.hpp"
#include "animate/EmoteProps.hpp"

#include "client/Types.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CGObject_C.hpp"
#include "wxl/offsets/CGUnitData.hpp"
#include "wxl/offsets/CGUnit_C.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/EmotesRec.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_set>

namespace wxl_modern_m2::animate
{
    namespace
    {
        namespace off = wxl::offsets;

        /// CGUnit_C::ResolveAnimForModel(uint32_t animId, CM2Model* model), thiscall (0x007176F0, `ret 8`).
        using ResolveFn = uint32_t(__fastcall*)(void* unit, void* edx, uint32_t animId, void* model);
        /// CGUnit_C::PlayEmoteAnimation(uint32_t emote), thiscall (0x0073AB90, `ret 4`).
        using EmoteFn = void(__fastcall*)(void* unit, void* edx, uint32_t emote);
        /// CGUnit_C::IsInCombat(), thiscall, its answer in al (0x0071AFB0).
        using InCombatFn = bool(__fastcall*)(void* unit, void* edx);
        /// The unit's object model, CGObject_C's virtual at +0xD4 (what ResolveAnimForModel calls, 0x00717724).
        using ObjectModelFn = void*(__fastcall*)(void* unit, void* edx);

        wxl::Hook<ResolveFn> g_resolve;
        wxl::Hook<EmoteFn> g_emote;

        std::atomic<bool> g_enabled{true};

        // Counts since start, and at the last summary.
        enum Count : uint32_t
        {
            kKept,
            kNotInModel,
            kOtherTier,
            kNotReady,
            kOff,
            kEmotePlayed,
            kEmoteNotInModel,
            kEmoteRefused, // its model had it, the client's own tests (same anim, channel, cast, combat) said no
            kCounts
        };
        std::atomic<uint32_t> g_count[kCounts] = {};
        uint32_t g_lastSummary[kCounts] = {};
        ULONGLONG g_nextSummary = 0;
        constexpr ULONGLONG kSummaryMs = 60 * 1000; // a minute, as the module's other summaries

        // The first time of each (model, id, verdict, path): its log line.
        std::mutex g_seenLock;
        std::unordered_set<uint64_t> g_seen;
        constexpr size_t kSeenMax = 4096;
        bool g_seenFull = false;

        void* ObjectModel(void* unit)
        {
            auto** vtable = *static_cast<void***>(unit);
            return reinterpret_cast<ObjectModelFn>(vtable[0xD4 / 4])(unit, nullptr);
        }

        bool Loaded(void* model)
        {
            return model && reinterpret_cast<off::CM2Model::IsLoadedFn>(off::CM2Model::IsLoaded)(model, nullptr, 0, 0) != 0;
        }

        /// CM2Model::HasSequence 0x00825EE0: the model's sequence lookup (CM2Model_HasSequenceId 0x00825E00), no cap.
        bool Has(void* model, uint32_t id)
        {
            return reinterpret_cast<off::CM2Model::HasSequence_825EE0Fn>(off::CM2Model::HasSequence_825EE0)(model, nullptr, id) != 0;
        }

        int32_t Tier(void* unit) { return *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(unit) + off::CGUnit_C::fields::m_animTier); }

        uint64_t Guid(void* unit)
        {
            const auto* obj = *reinterpret_cast<const uint64_t* const*>(static_cast<const uint8_t*>(unit) + off::CGObject_C::fields::m_obj);
            return obj ? *obj : 0;
        }

        const char* ModelName(void* model)
        {
            const auto* m = static_cast<const client::CM2Model*>(model);
            return m && m->m_shared ? m->m_shared->m_fileName : "(no model)";
        }

        uint32_t NameHash(const char* name)
        {
            uint32_t h = 2166136261u; // FNV-1a
            for (; *name; ++name)
                h = (h ^ static_cast<uint8_t>(*name)) * 16777619u;
            return h;
        }

        const char* Text(Verdict v)
        {
            switch (v) {
                case Verdict::Kept: return "kept: the model has it";
                case Verdict::NotInModel: return "not in the model: the client's fallback (its tier's default, Stand)";
                case Verdict::OtherTier: return "on another tier than the ground's: the client's fallback";
                case Verdict::NotReady: return "the model not loaded: the client's walk";
                case Verdict::Off: return "RetailAnimationIds off: the client's fallback";
                default: return "the client's";
            }
        }

        /// True the first time of this key: its line is to be written.
        bool First(void* model, uint32_t id, uint32_t kind)
        {
            const uint64_t key = (uint64_t(NameHash(ModelName(model))) << 32) | (uint64_t(kind) << 16) | (id & 0xFFFF);
            std::lock_guard lock(g_seenLock);
            if (g_seen.size() >= kSeenMax) {
                if (!g_seenFull)
                    wxl::Log::Info("retail animation ids: {} first cases logged: the next ones counted only", kSeenMax);
                g_seenFull = true;
                return false;
            }
            return g_seen.insert(key).second;
        }

        void Note(Verdict v, void* unit, void* model, uint32_t id, bool givenModel)
        {
            Count c = kKept;
            switch (v) {
                case Verdict::Kept: c = kKept; break;
                case Verdict::NotInModel: c = kNotInModel; break;
                case Verdict::OtherTier: c = kOtherTier; break;
                case Verdict::NotReady: c = kNotReady; break;
                case Verdict::Off: c = kOff; break;
                default: return;
            }
            g_count[c].fetch_add(1, std::memory_order_relaxed);
            if (v == Verdict::NotReady || !First(model, id, static_cast<uint32_t>(v)))
                return;
            const uint64_t guid = Guid(unit);
            wxl::Log::Info("retail animation ids: {} animation {} of unit 0x{:016X} (tier {}, {}): {}", ModelName(model), id, guid,
                           Tier(unit), givenModel ? "its mount or another model given" : "its own model", Text(v));
        }

        /// The Emotes row's AnimID, read as PlayEmoteAnimation reads it (0x0073AB99-0x0073ABBA): g_emotesDB
        /// (0x00AD3764) m_maxID its last id, m_minID its first, m_recordsById its rows by id; EmotesRec m_animID.
        bool EmoteAnim(uint32_t emote, int32_t& anim)
        {
            namespace table = off::WowClientDB_T::fields;
            const auto* db = reinterpret_cast<const uint8_t*>(off::g_emotesDB);
            const int32_t last = *reinterpret_cast<const int32_t*>(db + table::m_maxID);
            const int32_t first = *reinterpret_cast<const int32_t*>(db + table::m_minID);
            const auto* const* rows = *reinterpret_cast<const uint8_t* const* const*>(db + table::m_recordsById);
            const auto e = static_cast<int32_t>(emote);
            if (e < first || e > last || !rows)
                return false;
            const uint8_t* row = rows[e - first];
            if (!row)
                return false;
            anim = *reinterpret_cast<const int32_t*>(row + off::EmotesRec::fields::m_animID);
            return true;
        }

        uint32_t __fastcall hkResolve(void* unit, void* edx, uint32_t animId, void* model)
        {
            if (ResolverDecides(animId) && unit) {
                const bool on = g_enabled.load(std::memory_order_relaxed);
                void* m = model ? model : (on ? ObjectModel(unit) : nullptr);
                const bool ready = on && Loaded(m);
                const Verdict v = Decide(on, animId, on ? Tier(unit) : 0, ready, ready && Has(m, animId));
                Note(v, unit, m, animId, model != nullptr);
                if (v == Verdict::Kept)
                    return animId;
            }
            return g_resolve(unit, edx, animId, model);
        }

        void __fastcall hkEmote(void* unit, void* edx, uint32_t emote)
        {
            int32_t anim = 0;
            if (unit && g_enabled.load(std::memory_order_relaxed) && EmoteAnim(emote, anim) && anim > static_cast<int32_t>(kClientAnimLast) &&
                anim <= 0xFFFF) {
                void* model = ObjectModel(unit);
                const auto id = static_cast<uint32_t>(anim);
                const bool ready = Loaded(model);
                const Verdict v = Decide(true, id, Tier(unit), ready, ready && Has(model, id));
                if (v != Verdict::Kept) {
                    // The client's: it returns for an AnimID past 505, nothing played.
                    g_count[kEmoteNotInModel].fetch_add(1, std::memory_order_relaxed);
                    if (v != Verdict::NotReady && First(model, id, 0x100 | static_cast<uint32_t>(v)))
                        wxl::Log::Info("retail animation ids: {} one-shot emote {} (animation {}) of unit 0x{:016X} (tier {}): not played, as the "
                                       "client: {}",
                                       ModelName(model), emote, id, Guid(unit), Tier(unit),
                                       v == Verdict::OtherTier ? "on another tier than the ground's" : "not in the model");
                    g_emote(unit, edx, emote);
                    return;
                }
                // The rest of PlayEmoteAnimation as the client runs it for its own ids (0x0073ABCA-0x0073AC19): not again
                // when the torso already plays it, not while channelling (m_unit +0x40) or casting (m_animationState
                // 0x400), not in combat (the flight exception, ids 192 and 200, is under 505); then PlayBaseAnimation, with
                // its flag 4 (0x0073875F: the resolution skipped) where the client passes 0: the answer is known (the model
                // has the id, on the ground), and 506 (ONESHOT_SNIFF) is the resolver's "no animation".
                const auto* self = static_cast<const uint8_t*>(unit);
                const auto* unitData = *reinterpret_cast<const uint8_t* const*>(self + off::CGUnit_C::fields::m_unit);
                const bool refused =
                    reinterpret_cast<off::CGUnit_C::GetCurrentTorsoAnimIdFn>(off::CGUnit_C::GetCurrentTorsoAnimId)(unit, nullptr) == id ||
                    (unitData && *reinterpret_cast<const uint32_t*>(unitData + off::CGUnitData::fields::m_unitChannelSpell) != 0) ||
                    (*reinterpret_cast<const uint32_t*>(self + off::CGUnit_C::fields::m_animationState) & 0x400) != 0 ||
                    reinterpret_cast<InCombatFn>(off::CGUnit_C::IsInCombat)(unit, nullptr);
                g_count[refused ? kEmoteRefused : kEmotePlayed].fetch_add(1, std::memory_order_relaxed);
                if (First(model, id, refused ? 0x200 : 0x300))
                    wxl::Log::Info("retail animation ids: {} one-shot emote {} (animation {}) of unit 0x{:016X}: {}", ModelName(model), emote, id,
                                   Guid(unit), refused ? "the model has it, the client's tests refused it (same animation, channel, cast or combat)"
                                                       : "played (the model has it)");
                if (!refused)
                {
                    reinterpret_cast<off::CGUnit_C::PlayBaseAnimationFn>(off::CGUnit_C::PlayBaseAnimation)(unit, nullptr, id, 4);
                    props::OneShot(unit, emote, anim); // its kit's props for the animation's time (animate/EmoteProps.hpp)
                }
                return;
            }
            g_emote(unit, edx, emote);
            // A one-shot the client played (its torso now plays the emote's animation) holds its kit's props.
            if (unit && EmoteAnim(emote, anim) && anim >= 0 &&
                reinterpret_cast<off::CGUnit_C::GetCurrentTorsoAnimIdFn>(off::CGUnit_C::GetCurrentTorsoAnimId)(unit, nullptr) ==
                    static_cast<uint32_t>(anim))
                props::OneShot(unit, emote, anim);
        }

        void Write(const char* when)
        {
            uint32_t now[kCounts], delta[kCounts];
            bool any = false;
            for (uint32_t i = 0; i < kCounts; ++i) {
                now[i] = g_count[i].load(std::memory_order_relaxed);
                delta[i] = now[i] - g_lastSummary[i];
                any |= delta[i] != 0;
            }
            if (!any)
                return;
            size_t cases = 0;
            {
                std::lock_guard lock(g_seenLock);
                cases = g_seen.size();
            }
            wxl::Log::Info("retail animation ids ({}): animations past 505 resolved {} times ({} since start): {} kept, {} not in their model, "
                           "{} on another tier, {} of a model not loaded, {} with RetailAnimationIds off; one-shot emotes past 505: {} played, "
                           "{} not in their model, {} refused by the client's tests; {} distinct cases logged",
                           when, delta[kKept] + delta[kNotInModel] + delta[kOtherTier] + delta[kNotReady] + delta[kOff],
                           now[kKept] + now[kNotInModel] + now[kOtherTier] + now[kNotReady] + now[kOff], delta[kKept], delta[kNotInModel],
                           delta[kOtherTier], delta[kNotReady], delta[kOff], delta[kEmotePlayed], delta[kEmoteNotInModel], delta[kEmoteRefused],
                           cases);
            for (uint32_t i = 0; i < kCounts; ++i)
                g_lastSummary[i] = now[i];
        }
    }

    bool Install(const ModernM2AnimateSettings& settings)
    {
        const bool enabled = settings.RetailAnimationIds;
        g_enabled = enabled;
        const bool resolve = g_resolve.Attach("CGUnit_C::ResolveAnimForModel", off::CGUnit_C::ResolveAnimForModel, &hkResolve);
        const bool emote = g_emote.Attach("CGUnit_C::PlayEmoteAnimation", off::CGUnit_C::PlayEmoteAnimation, &hkEmote);
        if (!resolve)
            wxl::Log::Warn("retail animation ids: CGUnit_C::ResolveAnimForModel not hooked: an animation past 505 plays as its tier's default");
        if (!emote)
            wxl::Log::Warn("retail animation ids: CGUnit_C::PlayEmoteAnimation not hooked: a one-shot emote past 505 is not played");
        wxl::Log::Info("retail animation ids: a unit's animation past 505 (state emotes, one-shot emotes, every base sequence's end) {}",
                       enabled ? "kept when its model has the sequence, on the ground tier (RetailAnimationIds)"
                               : "played as the client plays it: its tier's default, Stand (RetailAnimationIds off)");
        // A unit in an emote of a kit holds its props (animate/EmoteProps.hpp), followed live; its one-shots come
        // through the PlayEmoteAnimation hook above.
        props::Configure(settings);
        return resolve && emote;
    }

    void Configure(const ModernM2AnimateSettings& settings)
    {
        props::Configure(settings);
        const bool enabled = settings.RetailAnimationIds;
        if (g_enabled.exchange(enabled) == enabled)
            return;
        wxl::Log::Info("retail animation ids: from now {}", enabled ? "kept when the model has them (RetailAnimationIds)"
                                                                    : "played as the client plays them (RetailAnimationIds off)");
    }

    void Frame()
    {
        const ULONGLONG now = GetTickCount64();
        if (now < g_nextSummary)
            return;
        const bool first = g_nextSummary == 0;
        g_nextSummary = now + kSummaryMs;
        if (!first)
            Write("the last minute");
    }

    void Summary(const char* when) { Write(when); }
}

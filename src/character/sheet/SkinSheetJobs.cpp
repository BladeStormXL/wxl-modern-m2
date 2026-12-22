// SPDX-License-Identifier: GPL-3.0-or-later
// The composition jobs of the retail skin sheet compositor (character/sheet/SkinSheet.hpp): the worker, the sheet's
// rectangles, the job built from a component's recipe and armour layers, and the composition asked. The files read and
// the layout are SkinSheetInputs.cpp.

#include "character/sheet/SkinSheet.hpp"

#include "bind/FileNames.hpp"
#include "character/looks/CharacterGeosets.hpp"
#include "character/sheet/ArmourLayers.hpp"
#include "character/sheet/SheetCache.hpp"
#include "character/sheet/SheetCompose.hpp"
#include "character/sheet/SheetRecipe.hpp"
#include "character/sheet/SkinSheetInternal.hpp"
#include "character/sheet/SpawnFade.hpp"
#include "render/Configuration.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CACHEENTRY.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace wxl_modern_m2::character::skin
{
    using namespace detail;

    namespace
    {
        // ---- the worker ----

        std::mutex g_queueLock;
        std::condition_variable g_queueWake;
        std::deque<std::shared_ptr<Job>> g_queue;
        bool g_workerUp = false;

        void Worker()
        {
            for (;;)
            {
                std::shared_ptr<Job> job;
                {
                    std::unique_lock<std::mutex> lock(g_queueLock);
                    g_queueWake.wait(lock, [] { return !g_queue.empty(); });
                    job = std::move(g_queue.front());
                    g_queue.pop_front();
                }
                sheet::Run(*job);
            }
        }

        void Submit(std::shared_ptr<Job> job)
        {
            std::lock_guard<std::mutex> lock(g_queueLock);
            if (!g_workerUp)
            {
                // Like the client's "Component" thread (CCharacterComponent::ThreadInitialize 0x004F16F0): one worker, for
                // the process's life (detached: never joined at exit).
                std::thread(Worker).detach();
                g_workerUp = true;
            }
            g_queue.push_back(std::move(job));
            g_queueWake.notify_one();
        }

        // ---- the layout ----

        sheet::Rect Scaled(sheet::Rect r, uint32_t div) { return {r.x / div, r.y / div, r.w / div, r.h / div}; }

        bool Pow2(uint32_t v) { return v && !(v & (v - 1)); }

        /// The sheet's rectangles of the client's dirty sections: types 0 to 7 the same numbers (the 3.3.5 sections at
        /// twice their size), the faces (8, 9) the head's sections (types 9 and 10).
        std::vector<sheet::Rect> DirtyRects(uint32_t dirty, const Layout& layout, uint32_t div)
        {
            std::vector<sheet::Rect> out;
            for (uint32_t s = 0; s < 8; ++s)
                if ((dirty >> s) & 1)
                    if (const sheet::Rect r = layout.Of(s); !r.Empty())
                        out.push_back(Scaled(r, div));
            if (dirty & 0x300)
                for (uint32_t type : {9u, 10u})
                    if (const sheet::Rect r = layout.Of(type); !r.Empty())
                        out.push_back(Scaled(r, div));
            return out;
        }

        /// A texture cache entry's BLP bytes (CACHEENTRY: async object +0x18, data +0xAC,
        /// size:20 and loadFailed:1 at +0xB0), copied; empty when not read.
        std::vector<uint8_t> CacheEntryBytes(const uint8_t* entry)
        {
            if (!entry)
                return {};
            const void* asyncObject = *reinterpret_cast<void* const*>(entry + off::CACHEENTRY::fields::m_asyncObject);
            const auto* data = *reinterpret_cast<const uint8_t* const*>(entry + off::CACHEENTRY::fields::m_data);
            const uint32_t bits = *reinterpret_cast<const uint32_t*>(entry + 0xB0);
            const uint32_t size = bits & 0xFFFFF;
            if (!data || asyncObject || (bits >> 20) & 1 || size < 0x94)
                return {};
            return std::vector<uint8_t>(data, data + size);
        }

        /// A texture cache entry's file name (CACHEENTRY m_fileName, +0x24, 128 bytes: the cache's key, so one name is
        /// one file's bytes), empty when there is none.
        std::string CacheEntryName(const uint8_t* entry)
        {
            if (!entry)
                return {};
            const char* name = reinterpret_cast<const char*>(entry + 0x24);
            size_t n = 0;
            while (n < 128 && name[n])
                ++n;
            return std::string(name, n);
        }

        /// FNV-1a over bytes (a cache entry of no name: its bytes are its identity).
        uint64_t Fnv(const std::vector<uint8_t>& bytes)
        {
            uint64_t h = 0xCBF29CE484222325ull;
            for (const uint8_t b : bytes)
                h = (h ^ b) * 0x100000001B3ull;
            return h;
        }

        void KeyRect(std::string& key, const sheet::Rect& r)
        {
            key += '|' + std::to_string(r.x) + ',' + std::to_string(r.y) + ',' + std::to_string(r.w) + ',' + std::to_string(r.h) + ';';
        }

        enum class Built { Ready, Pending, Failed };

        /// Builds the job of a composition, its files read: Pending while a file is being read (asked again at the next
        /// Update), Failed when the sheet cannot be made (logged). `key` is the request written out (SheetCache.hpp): the
        /// size and format, each recipe layer's file, blend and rectangle in paint order, each armour layer's file (the
        /// client's texture cache entry's name and size; a retail item's file) and rectangle in paste order. A shared
        /// sheet is always composed whole (its key the whole of what it is made of).
        Built BuildJob(const Component& c, Sheet& s, bool share, std::shared_ptr<Job>& out, std::string& key)
        {
            Look look;
            Layout layout;
            if (!ComponentLook(c.p, look) || !LayoutOf(look.chrModel, layout))
                return Built::Failed;
            const uint32_t div = std::clamp<uint32_t>(g_config.divisor, 1, 4);
            const uint32_t w = layout.w / div, h = layout.h / div;
            if (!Pow2(w) || !Pow2(h))
            {
                LogOnce("size", look.chrModel, "ChrModel " + std::to_string(look.chrModel) + ": sheet " + std::to_string(w) + "x" +
                                                   std::to_string(h) + " is not a power of two: the client's sheet kept");
                return Built::Failed;
            }
            auto job = std::make_shared<Job>();
            sheet::Request& rq = job->request;
            rq.w = w, rq.h = h;
            const bool hostCompose = render::configuration::NativeRenderer();
            rq.format = hostCompose ? sheet::Mips::Argb : FormatOf(Active(c) ? g_config.activeFormat : g_config.otherFormat);
            key = std::to_string(w) + 'x' + std::to_string(h) + ' ' + FormatName(rq.format) + ';';
            sheet::RecipeBuilder recipeBuilder(w, h, sheet::RetailOverlay());

            // The recipe's layers of the skin sheet (texture type 1), in paint order (ChrModelTextureLayer.Layer).
            bool pending = false;
            for (const WXL_TextureLayer& layer : look.layers)
            {
                if (layer.textureType != 1)
                    continue;
                const sheet::Rect rect = Scaled(layout.ForMask(layer.sectionMask), div);
                const char* name = bind::MaterialTexture(layer.materialResourceId);
                if (rect.Empty() || !name || !*name)
                {
                    LogOnce("layer", layer.materialResourceId, "ChrModel " + std::to_string(look.chrModel) + " material " +
                                                                   std::to_string(layer.materialResourceId) +
                                                                   (rect.Empty() ? ": no section of its mask" : ": no file (wxl.fdid)") + ": left out");
                    continue;
                }
                const sheet::Blend blend = sheet::BlendOf(layer.blendMode);
                if (hostCompose)
                {
                    recipeBuilder.AddLayer(0, static_cast<uint8_t>(blend), rect, name);
                    ++job->stats.layers;
                }
                else
                {
                    File* file = Want(name);
                    if (file->failed)
                        continue;
                    if (!file->ready)
                    {
                        pending = true;
                        continue;
                    }
                    rq.layers.push_back({file->bytes, blend, rect});
                }
                key += 'L' + std::string(name) + '|' + std::to_string(static_cast<uint32_t>(blend));
                KeyRect(key, rect);
                const char* slash = std::strrchr(name, '\\');
                job->recipe += (job->recipe.empty() ? "" : ", ") + std::string(slash ? slash + 1 : name) + " (mode " +
                               std::to_string(layer.blendMode) + ")";
            }

            // The client's armour, section by section (types 0 to 7 the client's sections; the faces have none): every
            // section's, its textures asked again before (Ask, sheet::LoadEveryBodySection).
            sheet::ForEachArmourLayer(c, [&](uint32_t section, const uint8_t* entry) {
                const sheet::Rect rect = Scaled(layout.Of(section), div);
                if (rect.Empty())
                    return;
                const std::string name = CacheEntryName(entry);
                if (hostCompose && !name.empty())
                {
                    key += 'I' + name;
                    KeyRect(key, rect);
                    recipeBuilder.AddLayer(1, 0, rect, name);
                    ++job->stats.items;
                }
                else if (std::vector<uint8_t> bytes = CacheEntryBytes(entry); !bytes.empty())
                {
                    key += 'I' + (name.empty() ? '#' + std::to_string(Fnv(bytes)) : name) + '|' + std::to_string(bytes.size());
                    KeyRect(key, rect);
                    if (hostCompose)
                    {
                        recipeBuilder.AddLayer(1, 0, rect, {}, bytes.data(), bytes.size());
                        ++job->stats.items;
                    }
                    else
                        rq.items.push_back({std::move(bytes), rect});
                }
            });
            // A later source's armour (the retail items), over the client's.
            if (g_armour)
            {
                ArmourTexture given[64];
                const size_t n = std::min<size_t>(g_armour(c.p, given, 64), 64);
                std::stable_sort(given, given + n, [](const ArmourTexture& a, const ArmourTexture& b) { return a.layer < b.layer; });
                for (size_t i = 0; i < n; ++i)
                {
                    char path[bind::kNameSize];
                    const sheet::Rect rect = given[i].section < 8 ? Scaled(layout.Of(given[i].section), div) : sheet::Rect{};
                    if (rect.Empty() || !bind::NameOf(given[i].fileDataId, "blp", path))
                        continue;
                    if (hostCompose)
                    {
                        recipeBuilder.AddLayer(1, 0, rect, path);
                        ++job->stats.items;
                    }
                    else
                    {
                        File* file = Want(path);
                        if (!file->ready)
                        {
                            pending = pending || !file->failed;
                            continue;
                        }
                        rq.items.push_back({*file->bytes, rect});
                    }
                    key += 'R' + std::string(path);
                    KeyRect(key, rect);
                }
            }
            if (pending)
                return Built::Pending;

            if (hostCompose)
            {
                job->out = std::make_shared<sheet::Mips>();
                job->out->w = w;
                job->out->h = h;
                job->out->format = rq.format;
                job->out->hostRecipe = recipeBuilder.Finish();
                job->done.store(true);
            }
            else
            {
                // A sheet already on the texture: only the dirty sections composed again over it.
                const bool full = share || (c.Flags() & 1) || c.Dirty() == 0xFFFFFFFFu || !s.current || s.current->w != w ||
                                  s.current->h != h || s.current->format != rq.format;
                if (!full)
                {
                    rq.dirty = DirtyRects(c.Dirty(), layout, div);
                    rq.previous = s.current;
                }
            }
            s.chrModel = look.chrModel;
            s.extra = look.extra;
            s.askSubject = look.hasSubject;
            s.askRevision = look.revision;
            out = std::move(job);
            return Built::Ready;
        }

        /// Whether a component's sheet is shared (PlayerHdSheetShare): every one but the active player's, which keeps its
        /// own (its dirty sections composed again over it, its format PlayerHdSheetActiveFormat).
        bool Shares(const Component& c) { return g_config.share && !Active(c); }
    }

    namespace detail
    {
        void LogOnce(const char* what, uint32_t key, const std::string& line)
        {
            static std::mutex lock;
            static std::set<std::pair<std::string, uint32_t>> told;
            std::lock_guard<std::mutex> guard(lock);
            if (told.size() < 256 && told.insert({what, key}).second)
                wxl::Log::Warn("characters: {}", line.c_str());
        }

        /// Asks a component's composition: its job to the worker, or the shared sheet of the same request (made once:
        /// composed, under way, or idle), the component's request the sheet's own (flag 1). False when the sheet cannot
        /// be made: the component is no retail sheet's any more (the client composes it).
        bool Ask(const Component& c, Sheet& s)
        {
            if (!s.waiting)
                s.asked = std::chrono::steady_clock::now(), s.waiting = true;
            // Every worn item's texture, not the dirty sections' alone: the client let them all go after the last sheet
            // (DestroyRenderTextures) and reloads only what changed (ArmourLayers.hpp). Still reading: asked again at the
            // next Update.
            if (!sheet::LoadEveryBodySection(c.Dirty(), [&] { return (stock::ItemsLoaded(c.p, nullptr, 0) & 0xFF) != 0; }))
                return true;
            const bool share = Shares(c);
            std::shared_ptr<Job> job;
            std::string key;
            const Built built = BuildJob(c, s, share, job, key);
            if (built == Built::Failed)
            {
                LogOnce("failed", s.chrModel, "ChrModel " + std::to_string(s.chrModel) + ": no retail sheet can be made: the client's composition");
                Unhide(c, s);
                if (c.Model())
                    spawnfade::Cancel(c.Model());
                s.retail = false;
                return false;
            }
            if (built == Built::Pending)
                return true;
            if (s.job)
                s.job->dropped = true; // a job the client dropped (SetDirtySections, SetTexturesDirty): its result unused
            s.job.reset();
            if (s.wanted)
                g_shared.Release(s.wanted); // a shared sheet waited for and no longer wanted
            s.wanted = nullptr;
            if (share)
            {
                bool submit = false;
                s.wanted = g_shared.Acquire(key, job, submit);
                s.jobDirty.clear();
                if (submit && !job->done.load())
                    Submit(std::move(job));
            }
            else
            {
                s.job = job;
                s.jobDirty = job->request.dirty;
                if (!job->done.load())
                    Submit(std::move(job));
            }
            s.request.flags = 1;
            c.Request() = &s.request;
            return true;
        }
    }
}

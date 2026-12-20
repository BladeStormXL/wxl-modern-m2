// SPDX-License-Identifier: GPL-3.0-or-later
// The client's armour layers a retail skin sheet holds, client-free (the component read through a view, the client's
// ItemsLoaded through a callable).
//
// The client paints only its dirty sections over the sheet it already has, so it keeps the textures of those alone:
// after each composition CCharacterComponent::ProcessFinishedRequest (0x004F0E80) calls DestroyRenderTextures
// (0x004E7650), which lets go of every item layer's texture (m_layerTex[l] = null wherever m_layerItemDisplayId[l] is
// set) and leaves m_layerMask as it was; the next change marks its sections dirty and CCharacterComponent::Update
// (0x004F18F0) calls ItemsLoaded(0) (0x004ED6D0), which loads the textures of the dirty sections alone. A retail sheet
// composed whole from the component then found every other section's layers without a texture: taking off the gloves
// (sections 1 and 2 dirty) left the chest, legs and boots off the sheet.

#pragma once

#include <cstdint>

namespace wxl_modern_m2::character::sheet
{
    /// The body sections (0 to 7) whose item layers a sheet holds; the faces (8, 9) have none.
    inline constexpr uint32_t kBodySections = 0xFFu;

    /// The client's armour layers of a section, as its RenderPrepAU..FO paste them (0x004F09D0..0x004F0E40): the layers
    /// [first, last) of m_layerMask; the legs' range narrowed by the component's flag 0x20.
    inline void LayerRange(uint32_t section, uint32_t flags, uint32_t& first, uint32_t& last)
    {
        const bool f20 = (flags & 0x20) != 0;
        static constexpr uint32_t kLast[8] = {2, 7, 1, 5, 7, 3, 6, 1};
        first = 0, last = section < 8 ? kLast[section] : 0;
        if (section == 5)
            first = f20 ? 1 : 0, last = f20 ? 2 : 3;
        else if (section == 6)
            first = f20 ? 1 : 0, last = f20 ? 4 : 6;
    }

    /// The client's ItemsLoaded(0) run with every body section dirty, so that each worn item's texture is asked again
    /// whatever changed; the dirty mask given back after, untouched for the client and for a partial composition. True
    /// when every layer's texture is read (ItemsLoaded's answer): until then the sheet waits, as the client does.
    template <class ItemsLoaded>
    bool LoadEveryBodySection(uint32_t& dirty, ItemsLoaded&& itemsLoaded)
    {
        const uint32_t before = dirty;
        dirty = before | kBodySections;
        const bool loaded = itemsLoaded();
        dirty = before;
        return loaded;
    }

    /// Each armour layer of a component in paste order (section 0 to 7, then layer): `view` answers Flags(),
    /// LayerMask(section) and LayerTex(section, layer); `take(section, texture)` is called for each layer shown, its
    /// texture null when the client holds none for it.
    template <class View, class Take>
    void ForEachArmourLayer(const View& view, Take&& take)
    {
        for (uint32_t section = 0; section < 8; ++section)
        {
            uint32_t first = 0, last = 0;
            LayerRange(section, view.Flags(), first, last);
            for (uint32_t l = first; l < last; ++l)
                if ((view.LayerMask(section) >> l) & 1)
                    take(section, view.LayerTex(section, l));
        }
    }
}

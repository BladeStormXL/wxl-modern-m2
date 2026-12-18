// SPDX-License-Identifier: GPL-3.0-or-later
// UnseenDoodadLights: a doodad with point lights keeps them while the camera looks away from it.
//
// A model's point light lights the world (a map object group's local lights, CWorldScene::RenderMapObjDefGroups 0x007964A0
// through CM2Scene::SelectLights 0x0081E400, and every other model) only on the frames its model is animated: the grid's
// lights are taken when their stamp is the scene's frame (CM2Light::m_stamp, set by CM2Model::AnimateST 0x00828A00), the
// others made invisible and unlinked. CM2Scene::Animate empties its animation list each frame, and the doodad culls fill
// it again (CWorldScene::CullDoodads 0x007987A0, CullDoodadsExterior 0x00799980, CullDoodadsInterior 0x00799B70): a doodad
// outside the view is animated only within 10 yards of the camera or with MAP_STATIC_FLAG_ALWAYS_ANIMATE (0x400), which
// no map doodad carries; else CM2Model::SetAnimating(0). So a torch the camera turns from takes its light off the walls
// and the models around it, and gives it back once in view again: the lights go on and off as the camera turns (Black
// Rook Hold's 7ne_blackrook_torch01 and 02, braziers; four lights at most a group, the nearest of those animated, so
// another torch's light may take the place of the one gone). Retail lights the world by every light whatever is seen.
//
// With UnseenDoodadLights (yards, 0 off), a SetAnimating(0) the doodad culls make for a model with point lights whose
// position is within that many yards of the camera is made SetAnimating(1): the model is animated (not drawn: its
// draw and particle flags are set only by CWorldScene::AddDoodadDefModelToModelScene), its lights stamped, and the
// world keeps them. A doodad in a list the culls do not walk this frame (an interior group no portal reaches) keeps
// the client's way. Followed at once; the minute's line counts the doodads kept animated.

#pragma once

namespace wxl_modern_m2::render::unseenlights
{
    /// The reach in yards around the camera (0: the client's way); followed live.
    void Configure(float yards);

    /// The hooks on the three doodad culls and on CM2Model::SetAnimating; false when one is refused (the client's way).
    bool Install();
}

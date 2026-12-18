// SPDX-License-Identifier: GPL-3.0-or-later
// The model draw's hooks and switches from its settings, in the order the extension's start calls them.

#pragma once

struct ModernM2DepthFadeSettings;
struct ModernM2DiagnosticsSettings;
struct ModernM2RenderSettings;

namespace wxl_modern_m2::render
{
    /// The hooks taken whatever Enabled: the wide indices (WideIndices), the blend states and modes, the blend add of
    /// newer particles (ParticleBlendAdd, BlendAddRule), any model's particle budget and z source (ParticleBudget,
    /// ParticleZSource). Logs what is not in.
    void Install(const ModernM2RenderSettings& settings);

    /// The newer models' switches the native functions read, set before they go in; logs the opaque ribbons' draw.
    void InstallSwitches(const ModernM2RenderSettings& settings);

    /// The draws of newer models once the native load is in (`loaded`): several textures, ribbon curves, the projected
    /// batches' query, the depth fade, the ground conform, the texture matrices, the particle scratch. Logs each.
    void InstallDraws(const ModernM2RenderSettings& settings, const ModernM2DepthFadeSettings& depthFade,
                      const ModernM2DiagnosticsSettings& diagnostics, bool loaded);

    /// The fog trace, the late fog, the screen-door fade of opaque batches, the instanced runs and the doodads' lights
    /// outside the view (UnseenDoodadLights); logs each.
    void InstallRuns(const ModernM2RenderSettings& settings, const ModernM2DiagnosticsSettings& diagnostics);

    /// The draw statistics (DrawStats).
    void InstallStats(const ModernM2DiagnosticsSettings& diagnostics);

    /// Takes the settings that apply while the game runs; logs a change.
    void Configure(const ModernM2RenderSettings& settings, const ModernM2DepthFadeSettings& depthFade,
                   const ModernM2DiagnosticsSettings& diagnostics);
}

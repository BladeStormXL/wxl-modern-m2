# SPDX-License-Identifier: GPL-3.0-or-later
# ctest: the readers on made-up files and over a corpus of real ones, the native functions beside Wow.exe's
# own, and the wide-index arithmetic (Windows executables, under wine).

set(src "${PROJECT_SOURCE_DIR}/src")
wxl_add_unit_test(wxl-modern-m2-readers SOURCES FormatTest.cpp LINK wxl-modern-m2-format)
wxl_add_unit_test(wxl-modern-m2-skin-layout SOURCES SkinLayoutTest.cpp "${src}/render/wide/SkinLayout.cpp"
    INCLUDE "${src}" LINK WarcraftXL::sdk)
# A device Draw routed through its vtable (render/wide/DeviceDraw.hpp): left alone on the D3D9 one, swapped and kept on
# another, given back, on a read-only vtable too.
wxl_add_unit_test(wxl-modern-m2-device-draw SOURCES DeviceDrawTest.cpp "${src}/render/wide/DeviceDraw.cpp" INCLUDE "${src}")
# The configuration at load (render/Configuration.hpp) through a made-up core and made-up services, one run a
# configuration: no service, wxl.host alone, wxl.host and wxl.gxnative on Direct3D 9, wxl.gxnative drawing the stream.
foreach(kind d3d9 host host-gxnative native)
    wxl_add_unit_test(wxl-modern-m2-configuration-${kind} SOURCES ConfigurationTest.cpp "${src}/render/Configuration.cpp"
        INCLUDE "${src}" LINK WarcraftXL::sdk ARGS ${kind})
endforeach()
# Which doodads the occlusion may leave out, device-free: the verdict, the misses, the sphere's box, the client's camera.
wxl_add_unit_test(wxl-modern-m2-occlusion-rule SOURCES OcclusionRuleTest.cpp INCLUDE "${src}")
# Which animation ids past the client's 505 are kept at its resolution (animate/RetailAnimIds.hpp), device-free.
wxl_add_unit_test(wxl-modern-m2-retail-anim-ids SOURCES RetailAnimIdsTest.cpp INCLUDE "${src}")
# The animation pool on real threads (animate/AnimatePool.hpp): every item of a job run once, all before Run returns, jobs
# one after the other, the workers taking part at the caller's x87 precision, a fault on the calling thread closing the
# job, idle workers costing no processor time.
wxl_add_unit_test(wxl-modern-m2-animate-pool SOURCES AnimatePoolTest.cpp "${src}/animate/AnimatePool.cpp" INCLUDE "${src}"
    LINK WarcraftXL::sdk synchronization)
# The bone poses another extension gives a model (native/BonePoses.hpp), device-free, with a made-up provider: none asked
# without one, the request, the entries met in bone order, a replacing and an additive pose's transform.
wxl_add_unit_test(wxl-modern-m2-bone-poses SOURCES BonePoseTest.cpp "${src}/native/BonePoses.cpp" INCLUDE "${src}"
    LINK WarcraftXL::sdk)
# A ribbon's curve without the client: through every edge, straight on a straight trail, by the circle on a turning one.
wxl_add_unit_test(wxl-modern-m2-ribbon-curve SOURCES RibbonCurveTest.cpp INCLUDE "${src}")
wxl_add_unit_test(wxl-modern-m2-skin-split SOURCES SkinSplitTest.cpp "${src}/bind/SkinSplit.cpp" INCLUDE "${src}"
    LINK WarcraftXL::sdk)
# The newer models' side table read without a lock: models kept are always found while others go in and out of their
# probe chains on another thread.
wxl_add_unit_test(wxl-modern-m2-model-side SOURCES ModelSideTest.cpp "${src}/bind/ModelSide.cpp" "${src}/bind/SkinSplit.cpp"
    INCLUDE "${src}" LINK WarcraftXL::sdk)

# The skin sheet compositor without the client: BLP decoding, the blends, the armour paste, the levels and DXT blocks,
# a partial composition; with WXL_SHEET_DIR (the deployment's character\humanemale), a human woman's real sheet, timed.
wxl_add_unit_test(wxl-modern-m2-sheet-compose SOURCES SheetComposeTest.cpp "${src}/character/sheet/SheetCompose.cpp" "${src}/character/sheet/SheetComposeBlend.cpp" INCLUDE "${src}")
wxl_add_unit_test(wxl-modern-m2-sheet-cache SOURCES SheetCacheTest.cpp "${src}/character/sheet/SheetCache.cpp" "${src}/character/sheet/SheetCompose.cpp" "${src}/character/sheet/SheetComposeBlend.cpp" INCLUDE "${src}")
# With WXL_SLOT_DIR (patch-deployment): the human man's eye colour under a blind eye (a slot of several layers).
set_tests_properties(wxl-modern-m2-sheet-compose PROPERTIES ENVIRONMENT
    "WXL_SHEET_DIR=$ENV{WXL_SHEET_DIR};WXL_SHEET_OUT=$ENV{WXL_SHEET_OUT};WXL_SLOT_DIR=$ENV{WXL_SLOT_DIR};WXL_SHEET_MANIFEST=$ENV{WXL_SHEET_MANIFEST};WXL_SHEET_SIZE=$ENV{WXL_SHEET_SIZE}")

# A worn item's retail appearance without the client: the files picked for a wearer (race, sex, class, position), a
# model's textures by type, a section's first material, the geosets past group 20, rows missing.
wxl_add_unit_test(wxl-modern-m2-item-appearance SOURCES ItemAppearanceTest.cpp "${src}/character/items/ItemAppearance.cpp" INCLUDE "${src}")
# A waist display's buckle: the model slot drawn at the BeltBuckle attachment, its file and object skin, none.
wxl_add_unit_test(wxl-modern-m2-belt-buckle SOURCES BeltBuckleTest.cpp "${src}/character/items/BeltBuckleRule.cpp" "${src}/character/items/ItemAppearance.cpp"
    INCLUDE "${src}")
# An item's collection model: its file by race and sex (and fallback race), its object skin, the geosets of its slot.
wxl_add_unit_test(wxl-modern-m2-item-collection SOURCES ItemCollectionTest.cpp "${src}/character/items/ItemCollectionRule.cpp"
    "${src}/character/items/ItemAppearance.cpp" INCLUDE "${src}")
# The retail item tables' joins through the typed tables of wxl.db2, client-free, on a made-up wxl.db2: the tables asked,
# an item's appearance (modifier 0, else its lowest), a display's row, materials and files, a helmet, a race's fallbacks,
# an inventory type and a creation outfit by race bit, the tables missing or refused.
wxl_add_unit_test(wxl-modern-m2-item-tables SOURCES ItemTablesTest.cpp "${src}/character/items/ItemTables.cpp" INCLUDE "${src}")

# A display known alone (an item the client's Item.dbc lacks): the retail ItemDisplayInfo of its id when the client has no
# row of it, or one that draws nothing and no item names; a row that draws, never.
wxl_add_unit_test(wxl-modern-m2-retail-display-rule SOURCES RetailDisplayRuleTest.cpp "${src}/character/items/RetailDisplayRule.cpp" INCLUDE "${src}")

# A player's armour EquipVisibleItem left off (its display unknown yet), laid once it can; GetDisplayID's answer of a
# display still 0 for an item of a retail appearance.
wxl_add_unit_test(wxl-modern-m2-pending-slots SOURCES PendingSlotsTest.cpp INCLUDE "${src}")

# A shoulder model's group 26 variant a display shows (made-up files; the deployed goblin raid shoulders too).
wxl_add_unit_test(wxl-modern-m2-shoulder-geosets SOURCES ShoulderGeosetsTest.cpp "${src}/character/items/ShoulderGeosets.cpp" INCLUDE "${src}")

# A model file's texture table: an attached item model of no object skin named, drawn with its own.
wxl_add_unit_test(wxl-modern-m2-own-textures SOURCES OwnTexturesTest.cpp "${src}/character/sheet/OwnTextures.cpp" INCLUDE "${src}")
# A newer model's point light given its file's reach: the client's terms, the curve, the reaches refused.
wxl_add_unit_test(wxl-modern-m2-light-attenuation SOURCES LightAttenuationTest.cpp INCLUDE "${src}")
# Any model's particle pools (render/particles/Budget.hpp), device-free: rounded up with a spare slot, a child's by its
# parent's under the ceiling, the falloff lifted under one particle.
wxl_add_unit_test(wxl-modern-m2-particle-budget SOURCES ParticleBudgetTest.cpp INCLUDE "${src}")
# A bone emitter's particle place (render/particles/BoneGenerator.hpp), client-free: the affine inverse, a joint, a point
# along a bone, the bones drawn, a point into the emitter's frame and back.
wxl_add_unit_test(wxl-modern-m2-bone-generator SOURCES BoneGeneratorTest.cpp INCLUDE "${src}")

# Every chunk and header array of every model file of a corpus has a named handler and fits its layout
# (WXL_CORPUS_DIR, folders separated by ';'; skipped without).
add_executable(wxl-modern-m2-corpus CorpusCoverage.cpp)
set_target_properties(wxl-modern-m2-corpus PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_definitions(wxl-modern-m2-corpus PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_libraries(wxl-modern-m2-corpus PRIVATE wxl-modern-m2-format)
set(WXL_CORPUS_DIR "$ENV{WXL_CORPUS_DIR}" CACHE STRING "Folders of model files (';' between them) for the corpus tests")
string(REPLACE ";" "|" WXL_CORPUS_DIRS "${WXL_CORPUS_DIR}") # one argument: CMake splits a list on ';'
add_test(NAME wxl-modern-m2-corpus COMMAND wxl-modern-m2-corpus "${WXL_CORPUS_DIRS}")
set_tests_properties(wxl-modern-m2-corpus PROPERTIES SKIP_RETURN_CODE 77 LABELS corpus)

set(WXL_STOCK_MODELS "$ENV{WXL_STOCK_MODELS}" CACHE PATH "A folder of the client's own models for the stock test")
# The native model functions beside Wow.exe's own, through Wow.exe's entry points: the client's models byte for
# byte (WXL_STOCK_MODELS), newer models loaded within their budget (WXL_NEWER_MODELS; skipped without $WXL_WOW_EXE).
file(GLOB WXL_MODERN_M2_NATIVE CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/native/*.cpp" "${PROJECT_SOURCE_DIR}/src/bind/*.cpp"
     "${PROJECT_SOURCE_DIR}/src/lod/*.cpp" "${PROJECT_SOURCE_DIR}/src/character/sheet/*.cpp"
     "${PROJECT_SOURCE_DIR}/src/character/items/*.cpp" "${PROJECT_SOURCE_DIR}/src/character/looks/*.cpp" "${PROJECT_SOURCE_DIR}/src/physics/*.cpp"
     "${PROJECT_SOURCE_DIR}/src/wind/*.cpp")
list(FILTER WXL_MODERN_M2_NATIVE EXCLUDE REGEX "/Install.cpp$")
list(APPEND WXL_MODERN_M2_NATIVE "${PROJECT_SOURCE_DIR}/src/animate/AnimatePool.cpp" "${PROJECT_SOURCE_DIR}/src/animate/AnimateThreads.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/Configuration.cpp" "${PROJECT_SOURCE_DIR}/src/render/DrawTag.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/Programs.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/ProgramFamilies.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/LateFog.cpp" "${PROJECT_SOURCE_DIR}/src/render/SceneStats.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/wide/DeviceDraw.cpp" "${PROJECT_SOURCE_DIR}/src/render/wide/DrawWiden.cpp"
     "${PROJECT_SOURCE_DIR}/src/render/wide/SkinLayout.cpp"
     "${PROJECT_SOURCE_DIR}/src/diagnostics/RibbonTrace.cpp")
wxl_add_stock_test(wxl-modern-m2-native SOURCES NativeStockTest.cpp ${WXL_MODERN_M2_NATIVE}
                   LINK WarcraftXL::sdk wxl-modern-m2-format synchronization)
target_include_directories(wxl-modern-m2-native PRIVATE "${PROJECT_SOURCE_DIR}/src")
if(MSVC)
    target_compile_options(wxl-modern-m2-native PRIVATE /FIcstring /wd4068)
endif()
set(WXL_NEWER_MODELS "$ENV{WXL_NEWER_MODELS}" CACHE STRING "Folders of newer models (';' between them) for the native test")
string(REPLACE ";" "|" WXL_NEWER_MODEL_DIRS "${WXL_NEWER_MODELS}")
set_tests_properties(wxl-modern-m2-native PROPERTIES
                     ENVIRONMENT "WXL_STOCK_MODELS=${WXL_STOCK_MODELS};WXL_NEWER_MODELS=${WXL_NEWER_MODEL_DIRS}")

# The blend-mode read of the material setup in Wow.exe's own image, and the table that replaces it (skipped without
# $WXL_WOW_EXE).
wxl_add_stock_test(wxl-modern-m2-blend-modes SOURCES BlendModesTest.cpp LINK WarcraftXL::sdk)
target_include_directories(wxl-modern-m2-blend-modes PRIVATE "${PROJECT_SOURCE_DIR}/src")

# The GetRecord calls that gate AddHandItem on a display alone (character/items/HandRowCallers.hpp), in Wow.exe's
# own image (skipped without $WXL_WOW_EXE).
wxl_add_stock_test(wxl-modern-m2-hand-rows SOURCES HandRowCallersTest.cpp LINK WarcraftXL::sdk)
target_include_directories(wxl-modern-m2-hand-rows PRIVATE "${PROJECT_SOURCE_DIR}/src")

# What RetailItemsPendingSlots hooks and calls (EquipVisibleItem, RefreshComponentItem), in Wow.exe's own image
# (skipped without $WXL_WOW_EXE).
wxl_add_stock_test(wxl-modern-m2-pending-slots-stock SOURCES PendingSlotsStockTest.cpp LINK WarcraftXL::sdk)

# What the AnimateMT phase on the animation pool rests on (animate/AnimateThreads.hpp), in Wow.exe's own image: the
# client's threaded branch, the early return of a model already stamped, the closure of AnimateMT's calls and the
# texture transform pivot as its only writable address (skipped without $WXL_WOW_EXE).
wxl_add_stock_test(wxl-modern-m2-animate-threads SOURCES AnimateThreadsStockTest.cpp LINK WarcraftXL::sdk)

# The model programs (ModelProgramsTest.cpp, ModelPrograms*.inl, ProgramMachine.hpp): the family table, the compiled
# code's form and the cache on disk, then every family compiled from programs/*.hlsl as the extension compiles them (with
# the tests' copies of the client's combiners) and run; given the client's Shaders folder (WXL_STOCK_SHADERS: its
# vertex\vs_3_0 and pixel\ps_3_0), each held to the client's own programs. Skipped (77) without d3dcompiler_47.dll or
# without the client's programs.
set(WXL_STOCK_SHADERS "$ENV{WXL_STOCK_SHADERS}" CACHE PATH "The client's Shaders folder for the model programs test")
wxl_add_unit_test(wxl-modern-m2-programs SOURCES ModelProgramsTest.cpp "${src}/render/ProgramBuild.cpp"
    "${src}/render/ProgramCache.cpp" "${src}/render/ProgramCode.cpp" "${src}/render/ProgramFamilies.cpp" "${src}/lod/Fade.cpp"
    "${src}/render/DrawTag.cpp" INCLUDE "${src}" ARGS "${WXL_STOCK_SHADERS}")
wxl_modern_m2_embed_programs(wxl-modern-m2-programs)
set_tests_properties(wxl-modern-m2-programs PROPERTIES SKIP_RETURN_CODE 77)

# The depth fade's rules, device-free: the batches faded and how, the pixel family for a vertex program and a combiner,
# the twin's vertex permutations and its hold on the programs, the depth's row against a projection.
wxl_add_unit_test(wxl-modern-m2-depth-fade SOURCES DepthFadeTest.cpp INCLUDE "${src}")

# The scene's fog state on a made-up wxl.scene.fog (present, absent, neutral, an older provider): where the view's fog
# starts for the levels' fog rule, what a late batch is given in place of the client's fog, the colour as the client packs it.
wxl_add_unit_test(wxl-modern-m2-scene-fog SOURCES SceneFogTest.cpp "${src}/lod/ViewFog.cpp" INCLUDE "${src}")

# The ground conform's rules and geometry, device-free: the spell sheets taken and left, the blends carried over, the
# offscreen projection and the lay frame against each other, the box's faces covering each ray once.
wxl_add_unit_test(wxl-modern-m2-ground-conform SOURCES GroundConformTest.cpp INCLUDE "${src}")

# The device-free twin of the native ground-conform program (shaders/native/groundconform.hlsl): rebuilt from the real
# deployed model's box, checks the eye-ray reconstruction and both blends against the Direct3D 9 pass (no game, no device).
add_executable(wxl-modern-m2-native-twin NativeGroundConformTwin.cpp)
target_include_directories(wxl-modern-m2-native-twin PRIVATE "${src}")
set_target_properties(wxl-modern-m2-native-twin PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
add_test(NAME wxl-modern-m2-native-twin COMMAND wxl-modern-m2-native-twin)

# The edge-fade effects' programs and the numbers read from EDGF chunks, on made-up ones and on those of
# WXL_NEWER_MODELS' files.
wxl_add_unit_test(wxl-modern-m2-edge-fade SOURCES EdgeFadeTest.cpp INCLUDE "${src}" ARGS "${WXL_NEWER_MODEL_DIRS}")

# The physics reader (PHYS v6 and older: bodies, shapes, joints) on made-up chunks, then every PFDC chunk and .phys
# file of WXL_NEWER_MODELS' folders read and held to its model's bones; the two test capes field by field.
wxl_add_unit_test(wxl-modern-m2-phys SOURCES PhysTest.cpp INCLUDE "${src}" LINK wxl-modern-m2-format ARGS "${WXL_NEWER_MODEL_DIRS}")
# The physics solver, device-free: a made-up pendant (it hangs, trails its anchor, keeps to its joint, cone and twist),
# then the two test capes of WXL_PHYSICS_CAPES (the folder holding cape_special_revendreth_d_01.m2 and
# cape_special_soulbinder_d_01.m2) and every model with physics under WXL_PHYSICS_MODELS (the deployed creatures)
# through a run with turns, a jump and a stop, timed.
set(WXL_PHYSICS_CAPES "$ENV{WXL_PHYSICS_CAPES}" CACHE PATH "The folder of the two test capes for the physics solver test")
set(WXL_PHYSICS_MODELS "$ENV{WXL_PHYSICS_MODELS}" CACHE PATH "A folder of more models with physics for the physics solver test")
set(WXL_PHYSICS_CHAINS "$ENV{WXL_PHYSICS_CHAINS}" CACHE FILEPATH "A model of chains (a helmet's) for the physics solver test")
wxl_add_unit_test(wxl-modern-m2-physics-solver SOURCES PhysicsSolverTest.cpp "${src}/physics/Solver.cpp"
                  "${src}/physics/SolverContacts.cpp" "${src}/physics/SolverJoints.cpp" "${src}/physics/SolverMath.cpp"
                  "${src}/physics/SolverShapes.cpp" "${src}/physics/SolverStep.cpp" INCLUDE "${src}"
                  LINK wxl-modern-m2-format ARGS "${WXL_PHYSICS_CAPES}" "${WXL_PHYSICS_MODELS}" "${WXL_PHYSICS_CHAINS}")

# The wind field (wind/Field.hpp), device-free: a WindSettings row walked within its variances and steps, the
# travelling gusts.
wxl_add_unit_test(wxl-modern-m2-wind-field SOURCES WindFieldTest.cpp "${src}/wind/Field.cpp" INCLUDE "${src}")
# The wind's retail tables read through the typed tables of wxl.db2, client-free, on a made-up wxl.db2: the tables asked,
# the row picked (weather, area and parents, default, built-in breeze), the line (read, not deployed, refused).
wxl_add_unit_test(wxl-modern-m2-wind-tables SOURCES WindTablesTest.cpp "${src}/wind/Tables.cpp" "${src}/wind/Field.cpp" INCLUDE "${src}"
                  LINK WarcraftXL::sdk)

# Model levels of detail, device-free: the level rule, the cross-fade rule and a model's track over made-up walks, the
# batches' tag, LDV1 and distance skins held to their profile on made-up files.
wxl_add_unit_test(wxl-modern-m2-lod-select SOURCES LodTest.cpp "${src}/lod/Select.cpp" "${src}/lod/Fade.cpp" "${src}/lod/Track.cpp"
                  "${src}/render/DrawTag.cpp" INCLUDE "${src}" LINK wxl-modern-m2-format)
# The doodads' fade distances against the far clip (lod/DoodadFadeScale.hpp), device-free: the client's own without a
# reference or past it, brought down by the exponent, the band widened, the end kept past the band.
wxl_add_unit_test(wxl-modern-m2-doodad-fade SOURCES DoodadFadeTest.cpp INCLUDE "${src}")

# The distance skins of every newer model of WXL_LOD_MODELS (folders separated by ';', the exported files with their
# names): LDV1, the levels, each _lodNN.skin found and held to the model's first profile, the missing ones named (skipped
# without).
add_executable(wxl-modern-m2-lod-corpus LodCorpus.cpp)
set_target_properties(wxl-modern-m2-lod-corpus PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_definitions(wxl-modern-m2-lod-corpus PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_libraries(wxl-modern-m2-lod-corpus PRIVATE wxl-modern-m2-format)
set(WXL_LOD_MODELS "$ENV{WXL_LOD_MODELS}" CACHE STRING "Folders of exported newer models with their skins (';' between them) for the LOD corpus test")
string(REPLACE ";" "|" WXL_LOD_MODEL_DIRS "${WXL_LOD_MODELS}")
add_test(NAME wxl-modern-m2-lod-corpus COMMAND wxl-modern-m2-lod-corpus "${WXL_LOD_MODEL_DIRS}")
set_tests_properties(wxl-modern-m2-lod-corpus PROPERTIES SKIP_RETURN_CODE 77 LABELS corpus)

# The guard before the client's parse of a newer model (streamed sequences, a skeleton file, tracks past the sequences),
# on made-up blocks and on the models of WXL_LOD_MODELS.
wxl_add_unit_test(wxl-modern-m2-sequence-guard SOURCES SequenceGuardTest.cpp INCLUDE "${src}" LINK wxl-modern-m2-format
                  ARGS "${WXL_LOD_MODEL_DIRS}")

# A retail face's bone set file (.bone) and the pose it gives a model's bones, device-free: made-up files and bones, and
# every .bone file of WXL_LOD_MODELS' folders read.
wxl_add_unit_test(wxl-modern-m2-face-bones SOURCES FaceBonesTest.cpp "${src}/character/looks/FaceBoneFile.cpp" INCLUDE "${src}"
                  LINK WarcraftXL::sdk ARGS "${WXL_LOD_MODEL_DIRS}")

# The lists of the wxl.character-look service kept by subject (set, set again unchanged, cleared, the revisions, the
# refusals, the subjects forgotten past the room), device-free.
wxl_add_unit_test(wxl-modern-m2-look-store SOURCES LookStoreTest.cpp "${src}/character/looks/LookStore.cpp" INCLUDE "${src}")

# A skeleton's parent's sequences made the model's too (bind/SkeletonParent.hpp), device-free, on made-up arrays: the
# merged sequences, tables, links, lookup, bounds and events, and what is refused.
wxl_add_unit_test(wxl-modern-m2-skeleton-parent SOURCES SkeletonParentTest.cpp "${src}/bind/SkeletonParent.cpp"
                  "${src}/bind/SkeletonParentTracks.cpp" INCLUDE "${src}" LINK WarcraftXL::sdk)

# A newer model's streamed sequences that no key file names (bind/Skeleton.hpp), device-free, on made-up arrays: which
# hold keys, and those that hold none marked as held, an alias with its source.
wxl_add_unit_test(wxl-modern-m2-streamed-sequences SOURCES StreamedSequencesTest.cpp "${src}/bind/Skeleton.cpp" INCLUDE "${src}"
                  LINK WarcraftXL::sdk)

# A character's skinned model's bones as its character's (by name, nearest pivot, nearest named ancestor) and the
# matrices copied, device-free, on made-up bones.
wxl_add_unit_test(wxl-modern-m2-skinned-bones SOURCES SkinnedBonesTest.cpp "${src}/character/looks/SkinnedBones.cpp" INCLUDE "${src}"
                  LINK WarcraftXL::sdk)

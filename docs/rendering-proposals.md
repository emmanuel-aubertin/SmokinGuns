# Rendering proposals for Smokin' Guns on Dæmon

Status: research and pitch only. No code was changed, nothing was built or run in-engine.
Audited tree: `daemon/` submodule at `f3e1b4d3c` (Dæmon `v0.56.2` plus seven Smokin' Guns commits and one upstream build fix).
Upstream state checked on 2026-12-15 through the GitHub REST API (`gh` is not installed on this machine).

Conventions used below:

- Paths are relative to the repository root. `R/` stands for `daemon/src/engine/renderer/`.
- "Unverified" means I did not confirm it in code or by experiment. All performance figures are estimates, none were measured.
- Effort: S = days, M = 1–2 weeks, L = 3–6 weeks, XL = more than that, for one person who knows the renderer.
- "Naive" and "linear" are the two blend regimes of the engine (see 1.2). SG 1.1 maps are naive. This matters for almost every proposal.

---

## 1. Architecture overview

### 1.1 Frame pipeline

The renderer is a **forward renderer with a depth pre-pass and tiled dynamic lights**. There is no G-buffer, no normal buffer, no velocity buffer, and no shadow pass.

Front end (`R/tr_scene.cpp` `RE_RenderScene`, `R/tr_main.cpp` `R_RenderView`, `R_SortDrawSurfs`) emits these commands; the back end (`R/tr_backend.cpp`) executes them:

| # | Pass | Function | Target |
|---|------|----------|--------|
| 1 | Clear, upload dynamic lights to a UBO | `ClearBufferCommand`, `SetupLightsCommand::ExecuteSelf` | `tr.dlightUBO` |
| 2 | Depth pre-pass (`SS_DEPTH`) | `RB_RenderView( true )` | main or MSAA FBO, depth only |
| 3 | Occlusion queries for flares | `RB_RunVisTests` | — |
| 4 | Light tiles: min/max depth reduction in two steps, then light binning drawn as points, one draw per layer | `RenderDepthTiles`, `RB_RenderPostDepthLightTile` | `_depthtile1`, `_depthtile2`, `_lighttile` |
| 5 | Portal and mirror views, recursively | `R_MirrorViewBySurface`, `PreparePortalCommand` | main FBO |
| 6 | Copy depth to a sampleable copy (only when needed) | `RB_RenderView( false )`, top | `_depthReadonly` |
| 7 | Opaque surfaces, `SS_ENVIRONMENT_FOG`..`SS_OPAQUE`. One pass does lightmap or grid + deluxe + dynamic lights + glow | `RB_RenderDrawSurfaces`, `materialSystem.RenderMaterials`; shader `R/glsl_source/lightMapping_fp.glsl` | main or MSAA FBO |
| 7b | Camera motion blur, between world and view weapon, only when the game sets `blurVec` | `RB_RenderMotionBlur` | main FBO ping-pong |
| 8 | MSAA resolve, then SSAO multiplied onto the colour buffer | `TransitionMSAAToMain`, `RB_RenderSSAO` | main FBO |
| 9 | Translucent surfaces, `SS_ENVIRONMENT_NOFOG`..`SS_POST_PROCESS`: fog brushes, heat haze, liquid, soft particles | `RB_RenderDrawSurfaces`; `Render_fog` in `R/tr_shade.cpp` | main or MSAA FBO |
| 10 | Bloom: threshold + downsample to 1/4, separable blur, additive composite | `RB_RenderBloom` | `_contrastRender`, `_bloomRender0/1` |
| 11 | Camera effects: exposure, tone map, clamp, sRGB encode, colour grading LUT, gamma | `RB_CameraPostFX`; `R/glsl_source/cameraEffects_fp.glsl` | backbuffer, or main FBO if FXAA follows |
| 12 | FXAA | `RB_FXAA` | backbuffer |
| 13 | 2D and UI | `StretchPicCommand` etc. via `RB_SetGL2D` | backbuffer (unverified that it never touches the main FBO) |

Two renderer back ends share this pipeline: the classic CPU-driven path (`RB_RenderDrawSurfaces`) and the optional GPU-driven **material system** (`R/Material.cpp`, `r_materialSystem`, off by default, needs roughly GL 4.6-class features, see `glConfig.materialSystemAvailable` in `daemon/src/engine/sys/sdl_glimp.cpp`). **Any new geometry pass has to work in both**, or be explicitly disabled under the material system.

### 1.2 Render targets and HDR

Created in `R/tr_image.cpp` (`R_CreateCurrentRenderImage`, `R_CreateDepthRenderImage`, `R_CreateBloomRenderFBOImages`, `R_CreateColorGradeImage`) and attached in `R/tr_fbo.cpp` `R_InitFBOs`.

| Target | Size | Format |
|--------|------|--------|
| `_main[0]`, `_main[1]` (`*currentRender0/1`) | full | RGBA16F when `r_highPrecisionRendering` is on and `ARB_texture_float` exists, otherwise 8-bit |
| `*currentDepth`, `*readonlyDepth` | full | D24S8 |
| `msaa` colour and depth | full, N samples | same as main, GL ≥ 3.2 only |
| `_depthtile1`, `_depthtile2` | reduced, reduced again to 16 px tiles | RG16F or RG32F |
| `_lighttile` | 16 px tiles × `r_realtimeLightLayers` | 3D RGBA32UI, 16 light indices per layer |
| `_contrastRender`, `_bloomRender0/1` | 1/4 | **8-bit** (no float flag is set) |
| `$colorGrade` | 16×16×64 | 3D RGBA8, four 16³ LUT slots |
| cube probes `_autoCube%d` | `r_cubeProbeSize` = 32 | RGBA8 |

So: **the scene buffer is float, but the content is only mildly HDR.** Light comes from 8-bit lightmaps scaled by `1 << overbrightBits` (at most ×4 for linear maps, ×2 for legacy maps with the default `r_overbrightBits 1`, see `RE_LoadWorldMap` in `R/tr_bsp.cpp`), plus additive dynamic lights and glow maps. Bloom is LDR. The tone mapper white point defaults to 2.0 (`r_toneMappingHDRMax`).

Blend regime is chosen **per map** in `R_LoadEntities` (`R/tr_bsp.cpp`) from the `_q3map2_cmdline` worldspawn key:

- map compiled with `-sRGB`: `tr.worldLinearizeTexture` and `tr.worldLinearizeLightMap` are set, textures are decoded, shading and blending happen in linear light, `cameraEffects_fp.glsl` encodes to sRGB at the end. This is the "linear pipeline".
- otherwise ("naive"): everything is blended in gamma space like Quake 3. The tone map curve is still applied, on gamma-space values.

All SG 1.1 maps are naive. The current SG build menu (`misc/radiant/gamepack/smokinguns.game/default_build_menu.xml`) also produces naive maps.

### 1.3 Lighting

- **Lightmaps**: `R_LoadLightmaps` (`R/tr_bsp.cpp`). Internal 128×128 lumps, or external images in `maps/<name>/` when the lump is empty. `.hdr` RGBE files are accepted when worldspawn has `hdrRGBE 1`, but are converted to **8-bit** on load (`LoadRGBEToBytes`, log line "loading external lightmap as RGB8 LDR").
- **Deluxe maps** (world-space light direction): enabled by the worldspawn key `deluxeMapping 1` or `-deluxe` in `_q3map2_cmdline`. Loaded only on the external path, interleaved with lightmaps. The internal-lump path has no deluxe handling (behaviour of an internal-lump `-deluxe` BSP is unverified).
- **Without deluxe maps, world surfaces ignore normal, specular and PBR maps for baked light**: `lightMapping_fp.glsl` falls back to `computeLight`, a plain multiply. `SetWorldLight` (`R/tr_bsp.cpp`) explains why deluxe is not emulated from the grid on world surfaces. This is the situation of every SG map today.
- **Light grid**: `R_LoadLightGrid` builds two 3D textures (colour, direction). Models are lit from it with emulated deluxe mapping and half-Lambert (`ReadLightGrid` in `R/glsl_source/computeLight_fp.glsl`).
- **Dynamic lights**: tiled forward. Up to 1024 lights (`MAX_REF_LIGHTS`), `r_realtimeLightLayers` × 16 per tile. Evaluated in `computeDynamicLights` (`computeLight_fp.glsl`). The shader knows point, spot and directional types, but `RE_AddDynamicLightToScene` (`R/tr_scene.cpp`) only ever creates point lights (see the FIXME on `refLightType_t` in `R/tr_local.h`). The game cannot create a sun.
- **Sun**: `q3map_sun` is parsed into `tr.sunLight` / `tr.sunDirection` (`R/tr_shader.cpp`), with a hard-coded default in `RE_LoadWorldMap`. I found no reader of either value: the sun direction is known but unused.
- **Shadows**: none at run time. `cg_shadows` only accepts 0 or 1 (blob). The `SHADOWING_ESM16..EVSM32` enum values in `R/tr_types.h` and the `r_evsmPostProcess` cvar are leftovers; shadow mapping and the forward light renderer were deleted upstream in PR #1670.

### 1.4 Post-processing

| Effect | Where | Notes |
|--------|-------|-------|
| SSAO | `RB_RenderSSAO`, `R/glsl_source/ssao_fp.glsl` | HDAO-like, depth only, no normals, full resolution, no blur, checkerboard pattern. Multiplied over the whole opaque colour, direct light and glow included. Needs `ARB_texture_gather` |
| Bloom | `RB_RenderBloom`, `contrast_fp.glsl`, `blur_fp.glsl` | Hard-coded luminance threshold 0.71, single 1/4 level, 8-bit, off by default and off in every SG preset |
| Tone mapping | `RB_CameraPostFX`, `ComputeTonemapParams` | Lottes 2016 curve. Requires the float buffer |
| Exposure | `r_exposure` | Manual constant. No auto exposure |
| Colour grading | `SetColorGradingCommand::ExecuteSelf`, `cameraEffects_fp.glsl` | 4 slots of 16³, blended by `refdef.gradingWeights`, applied **after** tone map and sRGB encode. Fed by `trap_SetColorGrading` (`daemon/src/shared/client/cg_api.h`). **SG's cgame never calls it** |
| FXAA | `RB_FXAA`, `fxaa3_11_fp.glsl` | Disabled when MSAA is on |
| MSAA | `r_MSAA`, GL ≥ 3.2 | Resolved before tone mapping |
| Motion blur | `RB_RenderMotionBlur` | Camera-only, from a game-supplied vector and depth. Not per-object, no velocity buffer |
| Heat haze | `heathazeMap` stage, `heatHaze_fp.glsl` | Exists, per-surface |
| Soft particles | `depthFade` stage keyword | Exists |
| Fog | `Render_fog`, `fog_fp.glsl`, `fogEquation_fp.glsl` | Quake 3 fog brushes only, analytic. No height fog, no scattering |

### 1.5 Material features

Shader stage keywords parsed in `R/tr_shader.cpp`: `diffuseMap`, `normalMap`, `normalHeightMap`, `heightMap`, `specularMap`, `physicalMap`, `glowMap`, `reflectionMap`, `liquidMap`, `heathazeMap`, `depthFade`.

- **PBR**: `physicalMap` in glTF ORM packing, Cook-Torrance-style in `computeDeluxeLight`. Direct light only, no image-based lighting.
- **Specular (non-PBR)**: Blinn-Phong with `specularExponentMin/Max`.
- **Relief**: `R/glsl_source/reliefMapping_fp.glsl`, off by default.
- **Static reflections**: cube probes auto-built at map load by `R_BuildCubeMaps` (`R/tr_bsp.cpp`), two nearest probes blended (`R_GetNearestCubeMaps`, `EnvironmentalSpecularFactor`). `tr_init.cpp` **disables them when `r_physicalMapping` is on**. Capture is 32 px, 8-bit, post tone map, and the lookup for world surfaces uses the camera position (see the `FIXME position` in `R/tr_shade.cpp`).
- **Liquid**: `liquid_fp.glsl` exists but is known broken upstream (issues #850, #645).

### 1.6 Cvars

Defined in `R/tr_init.cpp` unless noted. Most are latched: they need `vid_restart`.

| Area | Cvars |
|------|-------|
| Pipeline | `r_highPrecisionRendering`, `r_materialSystem`, `r_gpuFrustumCulling`, `r_gpuOcclusionCulling`, `r_readonlyDepthBuffer`, `r_depthShaders` (in `tr_shader.cpp`), `r_smp` |
| Baked light | `r_lightMode`, `r_precomputedLighting`, `r_deluxeMapping`, `r_lightStyles`, `r_overbrightBits`, `r_overbrightDefaultExponent`, `r_overbrightQ3`, `r_overbrightIgnoreMapSettings`, `r_forceBlendRegime`, `r_accurateSRGB`, `r_forceAmbient`, `r_ambientScale`, `r_halfLambertLighting`, `r_rimLighting` |
| Dynamic light | `r_realtimeLighting`, `r_realtimeLightLayers`, `r_showLightTiles` |
| Shadows | `cg_shadows` (0 or 1) |
| Materials | `r_normalMapping`, `r_normalScale`, `r_specularMapping`, `r_specularScale`, `r_physicalMapping`, `r_reliefMapping`, `r_reliefDepthScale`, `r_glowMapping`, `r_heatHaze`, `r_liquidMapping` |
| Reflections | `r_reflectionMapping`, `r_autoBuildCubeMaps`, `r_cubeProbeSize`, `r_cubeProbeSpacing`, `r_showCubeProbes`, `r_showCubeProbeFace`, `r_showReflectionMaps`, command `buildcubemaps` |
| Post | `r_SSAO` (−1 shows the AO buffer), `r_bloom`, `r_bloomBlur`, `r_bloomPasses`, `r_toneMapping`, `r_toneMappingContrast`, `r_toneMappingHighlightsCompressionSpeed`, `r_toneMappingHDRMax`, `r_toneMappingDarkAreaPointHDR`, `r_toneMappingDarkAreaPointLDR`, `r_exposure`, `r_gamma`, `r_colorGrading`, `r_FXAA`, `r_FXAASubPix`, `r_FXAAEdgeThreshold`, `r_FXAAEdgeThresholdMin`, `r_MSAA` |
| Debug | `r_showLightMaps`, `r_showDeluxeMaps`, `r_showNormalMaps`, `r_showMaterialMaps`, `r_showLightGrid`, `r_showVertexColors`, `r_showLuma`, `r_showFXAA`, `r_speeds`, `r_showImages`, commands `listFBOs`, `listImages` |

SG presets live in `pkg/smokinguns/sgpx_src.dpkdir/presets/graphics/*.cfg`. `code/cgame/cg_cvarrange.cpp` lets a server bound `r_*` cvars, which matters for any feature with gameplay impact (shadows, exposure).

---

## 2. Upstream state

| Topic | Upstream | Status | Consequence |
|-------|----------|--------|-------------|
| Auto exposure | PR #1559 (VReaperV, closed), rebased as draft PR #1914 (illwieckz) | **In progress, stalled.** Compute-shader luminance reduction. Review blockers: exposure flickers because there is no temporal smoothing, muzzle flashes darken the scene, screenshots hang about 2 s, #1914 currently renders black or white | Do not write a new one. Help finish this one (proposal P4) |
| Tone mapper tuning | PR #1915 "Beautifying the tone mapped render", issue #1913 | Open. Low-light restoration and dithering on top of the Lottes curve | Do not pitch a competing curve now |
| Shadow maps | Issue #1209 (tracking, all boxes unchecked, last activity 2024-12), issue #241 "realtime sun light on tiled renderer" (open since 2019), `Daemon-vulkan` issue #45 (design note, 2026-03) | **Wanted, not started in GL.** Old implementation removed in PR #1670 | Free to take, but agree on the design in #1209/#241 first (P5) |
| Directional light | PR #1908, merged to `for-0.57.0/sync`: fixes directional lights, adds debug cvars for a fake sun and a spot light | Done for 0.57, unshadowed | P5 should build on it after rebasing to 0.57 |
| Static reflections | Issue #1310, PRs #1311, #1355 | Probe grid and caching done. "Doesn't work with PBR at all" still open | P8 is that open item |
| Fog | Issue #1795 "Reworking the fog" | Actively discussed, slipher has a local branch | Coordinate before touching fog (P7) |
| Liquid shader | Issues #850, #645, #261 | Broken, nobody on it | P11 |
| HDR lightmaps | Issue #239 | Open since 2019, idle | P6 |
| Linear pipeline migration | Issue #1717 | Ongoing project | Affects P1 |
| GPU timer queries | Draft PR #1239 | Idle draft | Would give us the perf numbers every validation plan below needs |
| Particles slow under MSAA | Issue #1949 | Open | **SG already has a fix**: commit `28ec61e74` in our fork ("no full screen MSAA copies for each depthFade draw"). This is a ready upstream PR |
| TAA, motion vectors, GTAO/HBAO, volumetrics, SSR, atmospheric sky, LUT workflow | — | Nothing found in issues or PRs | Open ground |
| `Daemon-vulkan` | Separate repository `DaemonEngine/Daemon-vulkan`, branch `master-vulkan`; PR #1845 brings its infrastructure into Dæmon | Early: task system, allocators, execution graph. "Vulkan graphics pipeline setup" (#7) and "Feature parity with the GL renderer" (#10) are open. Last commit 2026-08-01 | It will not render SG soon. But it targets modern GPUs only, so the GL renderer stays the compatibility renderer. Upstream appetite for large GL-only features is therefore uncertain: ask before starting anything L or XL |

---

## 3. Proposals

### P1. Baked lighting recipe — linear, deluxe, high-resolution lightmaps, soft sun

**Pitch.** Change how SG maps are compiled, so the engine features that already exist switch on. No engine code.

**Visual impact for SG.** This is where "harsh sun, long shadows" actually comes from on a static map. Today's recipe gives 128 px lightmap pages at 16 units per luxel: sun shadows of porch posts and plank gaps are blurred to mush. It also leaves every normal, specular and PBR map dead on world surfaces (1.3), and keeps the map in the naive regime, where tone mapping and bloom operate on gamma-space values.

**Current state.** `default_build_menu.xml` final build: `-light -fast -filter -super 2 -bounce 4` under `-game quake3`. No `-deluxe`, no `-sRGB`, internal lightmaps.

**Technical approach.**
- Add a high-quality build entry: `-light -deluxe -sRGB -external -lightmapsize 1024 -samples 4 -bounce 8 -bouncegrid -dirty -patchshadows -shade` (drop `-fast` and `-filter` for finals; `-filter` blurs exactly the shadows we want crisp).
- Per-map and per-shader: `q3map_sunExt` with a small deviance and 16+ samples for a real penumbra, `q3map_skyLight` for blue fill in shadows (this warm/cool split is most of the western look), `_lightmapscale` or `q3map_lightmapSampleSize` 4–8 on hero surfaces (main street, saloon floor).
- I verified with the installed NetRadiant-custom q3map2 (2.5.17n) on a throwaway box map: under `-game quake3` these flags write `maps/<name>/lm_0000.tga` (light) and `lm_0001.tga` (deluxe) at the requested size, leave the BSP lightmap lump empty, **do not rename the BSP shaders**, and record the flags in `_q3map2_cmdline`. That is exactly what `R_LoadLightmaps` and `R_LoadEntities` expect.

**GL requirements and fallback.** None new. Low presets already turn deluxe mapping off; old GPUs just sample a bigger lightmap. With `r_lightMode 1` (lowest preset) vertex light is used as today.

**Performance cost.** GPU time unchanged within noise. Memory: 1024² RGBA8 light + deluxe pages, about 8 MB per pair uncompressed; a large town may need 10–20 pairs. Compile time rises from minutes to tens of minutes.

**Effort / risk.** S. Risks: (1) the linear regime changes how SG's legacy additive and blended shader stages look (smoke, glass, decals), which upstream tracks in #1717; if that is too disruptive, start with `-deluxe -external -lightmapsize` only and add `-sRGB` map by map. (2) `sg-texfile.py` and the `.tex` surface system are untested against this output (unverified, but shader names are unchanged, which is what they key on). (3) Download size.

**Dependencies.** None. Everything HDR-related below works better after it.

**Upstream fit.** Not an engine PR. The recipe is the same one Unvanquished uses, so it keeps SG on the well-trodden path. A short "compiling maps for Dæmon with a Quake 3 game pack" note could be offered to upstream docs.

**Validation.** One reference map compiled both ways. `r_showLightMaps 1`, `r_showDeluxeMaps 1`, `r_showNormalMaps 1`, `listImages` for memory, A/B screenshots at fixed `setviewpos`, check the log for "map features directional light mapping" and "lights computed with linear colors".

**What not to do.** Do not raise lightmap resolution globally to 2 units per luxel: memory and compile time explode for no visible gain away from shadow edges. Do not keep `-filter` on finals.

---

### P2. Colour grading: use the LUT the engine already has

**Pitch.** Wire `trap_SetColorGrading` into SG's cgame and define an authoring workflow. Warm sepia outdoors, cooler desaturated interiors, with no renderer change.

**Visual impact for SG.** The single cheapest way to get "the western look", and it applies to unmodified 1.1 maps too.

**Current state.** Fully implemented engine side (1.4): four 16³ slots, per-view blend weights, so cross-fading between two grades (street to saloon) is already supported. `code/cgame/` never calls it, so SG renders through the identity LUT.

**Technical approach.**
- cgame: pick a LUT per map (worldspawn key or `maps/<name>.cfg`-style default) and optionally per trigger volume, set slots, animate `refdef.gradingWeights`.
- Workflow: take a screenshot with the neutral LUT strip composited in, grade it in any image editor, crop the strip, ship it as the map's LUT.
- Optional later upstream PR: allow 32³ (16³ bands visibly on sky gradients) and tetrahedral or at least dithered lookup. Keep the LUT display-referred, after tone mapping: that is what artists expect from the screenshot workflow.

**GL requirements and fallback.** 3D textures, already required. `r_colorGrading 0` or no 3D texture support: identity.

**Performance cost.** Already paid: four 3D texture fetches per pixel in `cameraEffects_fp.glsl`. 32³ ×4 slots would be 0.5 MB.

**Effort / risk.** S. Low risk. Competitive risk: a dark grade hides players; keep grades mild or let servers pin `r_colorGrading`.

**Dependencies.** None to ship. Final LUTs should be authored after P1 and P3 settle, or they must be regraded.

**Upstream fit.** cgame part is SG-only. The 32³ change is small and generic.

**Validation.** `r_colorGrading 0/1` A/B, a grey ramp and skin-tone test image through the LUT to check for banding and hue shifts.

---

### P3. HDR bloom

**Pitch.** Replace the single-level 8-bit thresholded bloom with a float downsample/upsample chain.

**Visual impact for SG.** Sun-bleached walls, the sky through a doorway seen from a dark saloon, muzzle flashes, lantern glass. The current bloom is off in every SG preset for a reason: a hard threshold at 0.71 on a single quarter-resolution level gives a small hazy glow, clips to 8 bits, and shimmers.

**Current state.** `RB_RenderBloom`, `contrast_fp.glsl` (hard-coded threshold), `blur_fp.glsl`, targets created without a float flag in `R_CreateBloomRenderFBOImages`.

**Technical approach.** 5–6 level chain starting at half resolution, 13-tap downsample with a luminance-weighted first level (kills fireflies), tent upsample, energy-conserving mix (`mix(scene, bloom, r_bloomStrength)`, default about 0.04) instead of threshold + add. Format R11F_G11F_B10F, fall back to RGBA16F. Runs where it runs today (before `RB_CameraPostFX`), so it stays pre-tone-map. Keep `r_bloomBlur` and `r_bloomPasses` as aliases or retire them.

**GL requirements and fallback.** Float colour buffers (`ARB_texture_float`), same gate as `r_highPrecisionRendering`. Without it: keep the existing bloom as the fallback path. `GL_MAX_PROGRAM_NATIVE_TEX_INDIRECTIONS` gate stays as in `GLimp_EnableAvailableFeatures`.

**Performance cost.** About 0.3–0.6 ms at 1440p on a mid-range card; about 5 MB.

**Effort / risk.** S–M. Risk: on naive maps the buffer holds gamma-space values, so the same strength looks different than on linear maps; needs a per-regime default or linearising inside the bloom pass. Existing Unvanquished maps that rely on the old look: keep the old path selectable (`r_bloom 1` old, `2` new) for one release.

**Dependencies.** None. Looks right only once scene values are linear (P1) for new maps.

**Upstream fit.** Good. Generic, small, self-contained, improves Unvanquished's glowing alien and energy-weapon art.

**Validation.** `r_bloom 0/1/2` screenshots on one dark interior and one bright exterior, a moving-camera capture for shimmer, RenderDoc for the chain, `r_speeds` or timer queries for cost.

---

### P4. Auto exposure — finish the upstream work instead of starting over

**Pitch.** Contribute the missing pieces to draft PR #1914: temporal adaptation, robust metering, a non-compute fallback.

**Visual impact for SG.** The interior/exterior contrast the brief asks for: stepping out of the bank into noon sun and being dazzled for a second.

**Current state.** Local tree: manual `r_exposure` only. Upstream: see section 2.

**Technical approach.**
- Smooth exposure over time (separate speeds for brightening and darkening), stored CPU-side, one frame latent.
- Meter robustly: log-average with a centre weight and clamped percentiles, so a muzzle flash or the sky does not swing it. Clamp to a map-provided range (worldspawn `exposureMin/Max`), which also bounds the gameplay effect.
- Fallback for GL < 4.3: downsample log-luminance to 1×1 through a mip chain and read it back asynchronously with a PBO. This also removes the screenshot stall reported on #1559 (unverified that the stall is caused by the readback).
- Keep Lottes. **Do not add ACES or AgX now**: upstream has just spent weeks tuning the Lottes parameters (#1913, #1915), another curve multiplies the test matrix across two blend regimes, and with at most ×4 dynamic range in the lightmaps the curves are hard to tell apart. Revisit if HDR lightmaps (P6) land.

**GL requirements and fallback.** Float buffer. Compute path GL 4.3, fallback path GL 3.0. Below that: fixed `r_exposure`.

**Performance cost.** Under 0.1 ms, negligible memory.

**Effort / risk.** M, mostly review iterations. Risks: gameplay (players in shadow become easier or harder to see; servers must be able to bound it, and SG's cvar range system can), and legacy naive maps where "luminance" is not luminance.

**Dependencies.** Tone mapper (exists). Strongly prefers P1.

**Upstream fit.** High, it is their own wanted feature (issue #29 dates from 2017) and it is blocked on exactly these items.

**Validation.** Scripted walk from interior to exterior, plot exposure per frame; fire a weapon in a dark room and check that exposure does not dip; screenshot timing.

---

### P5. Sun shadows (cascaded shadow maps)

**Pitch.** A shadowed directional light for the map's sun, starting with characters and props casting onto the baked world.

**Visual impact for SG.** High. Players, horses, wagons, swinging doors and hats currently have a blob or nothing; in a game of noon duels on open streets, a long hard character shadow is the most visible missing feature.

**Current state.** No shadow code (1.3). Sun direction parsed and unused. Directional light type exists in the shader; a working fake sun arrives with 0.57 (PR #1908).

**Technical approach.** Two modes, in this order:

- **Mode A, "caster shadows over baked light" (first).** Render only dynamic casters (entities, and optionally the view weapon's world model) into 3–4 cascades. In `lightMapping_fp.glsl`, where the shadow test fails, darken the baked light toward an ambient estimate (light grid ambient at that point, or `min(lightmap, k × lightmap)`). The world keeps its baked shadows, so no double shadowing of static geometry and no world re-rendering per cascade. It is physically wrong inside existing baked shadow (a player standing in the saloon's shadow would cast a second shadow), which must be masked: skip darkening where the deluxe-map direction disagrees with the sun, or where baked luminance is already below a threshold. This is the same compromise ioquake3's renderergl2 makes with its multiply-style sunlight mode (described from memory, unverified).
- **Mode B, "real sun" (later, new maps only).** Bake without direct sun and add the sun at run time with full-scene cascades. Needs a bake that keeps sky light and sun bounce but drops direct sun; stock q3map2 has `-sunonly` but I found no inverse (unverified whether one exists). Needs static-cascade caching to be affordable on the CPU-driven path.

Passes and buffers: a depth-only pass per cascade into a D16 or D24 2D array or atlas (2048² × 4), reusing the `SS_DEPTH` shaders; cascade matrices in the frame UBO; PCF with `sampler2DArrayShadow`; stable cascades (texel snapping). Data needed from maps: only the sun direction and colour, already in the sky shader; add a worldspawn override.

**GL requirements and fallback.** FBO depth textures and shadow samplers (GL 2.1 + `ARB_framebuffer_object`); texture arrays need GL 3.0 or `EXT_texture_array`, otherwise an atlas. Fallback: blob (`cg_shadows 1`) as today. New values of `cg_shadows` already have enum slots.

**Performance cost.** Mode A: about 0.5–1.5 ms GPU at 1440p, plus CPU submission of skinned models once per cascade they touch, which is likely the real cost on the classic path (unverified). Mode B: 1.5–3 ms GPU and a large CPU cost without caching. Memory 32 MB (D16) to 64 MB (D24).

**Effort / risk.** Mode A: L. Mode B: XL. Risks: the material system needs its own caster path; alpha-tested casters (fences, foliage) need the alpha-test depth permutation; `deformVertexes` and autosprites; portals and mirrors; double-darkening artefacts in Mode A; every lightmapped permutation of `lightMapping_fp.glsl` gains a branch, so it must be a compile-time macro to keep GL 2.1 shaders within ALU limits.

**Dependencies.** Rebase onto 0.57 for the directional light fixes. Mode B depends on P1-style recompiles.

**Upstream fit.** Wanted (#241, #1209), but the upstream sketch in #1209 is a generic shadow atlas for many tiled lights. A sun-only CSM is narrower. Propose it in #241 as step one with the atlas left open, and get a yes before writing code. Unvanquished benefits less (mostly indoor maps), which is the main acceptance risk.

**Validation.** `cg_shadows` toggle, cascade visualisation cvar, a reference scene with a player on the street at three sun elevations, a walk across a baked shadow edge to judge Mode A masking, RenderDoc capture of the cascade pass, CPU and GPU timings with 16 players in view.

**What not to do.** Do not resurrect the deleted ESM/VSM code. Do not start with Mode B. Do not attempt shadows for point lights (muzzle flashes) in this work.

---

### P6. True HDR lightmaps

**Pitch.** Keep the float data of RGBE lightmaps instead of squashing it to 8 bits.

**Visual impact for SG.** Removes banding in dark interiors and lets sunlit ground be much brighter than ×4 the interior, which gives auto exposure and bloom something real to work with.

**Current state.** `R_LoadLightmaps` converts `.hdr` to RGB8. Issue #239 is open.

**Technical approach.** Upload as RGB9_E5 or RGBA16F, skip the overbright shift for those maps, same for the light grid. Needs a q3map2 that writes HDR lightmaps (NetRadiant-custom lists no HDR output flag in `-help light`; a fork would be needed, unverified).

**GL requirements and fallback.** `EXT_texture_shared_exponent` (GL 3.0) or float textures. Fallback: today's conversion.

**Performance cost.** No time cost. Memory equal with RGB9_E5, double with RGBA16F.

**Effort / risk.** M for the engine, plus an unknown amount for the map compiler. Risk: the compiler dependency.

**Dependencies.** A compiler that emits them. P1 first.

**Upstream fit.** Wanted on paper (#239). sRGB lightmaps already solved most of the banding for them, so priority is low.

**Validation.** Same map baked both ways, banding check with the screen multiplied by 8 (the method used in #1913).

**Verdict.** Not now. sRGB lightmaps from P1 get most of the benefit.

**Status (2026-12-15): implemented, uncommitted.** See "Implemented the same evening" in 4.4.

---

### P7. Dust, light shafts and fog — three tiers

**Pitch.** Get the look with art and existing features first; add engine work only where art cannot go.

**Visual impact for SG.** Light shafts through plank walls in a dark barn and dust hanging in a street are the signature shots of the genre.

**Current state.** Fog brushes only. `depthFade` soft particles and `heathazeMap` exist. No scattering, no shadow maps to drive volumetrics.

**Technical approach.**
- **Tier A, no engine work (S).** Shaft cards: additive, `depthFade`, scrolling noise, placed by the mapper along the baked sun direction where planks let light in. Ambient dust: a cgame particle emitter volume with soft particles lit from the light grid. Heat shimmer over distant ground with `heathazeMap`. This is how most shipped games of the lightmap era did it, and it is art-directable.
- **Tier B, analytic atmosphere (M).** A full-screen pass after opaque: exponential height fog plus distance fog whose colour is biased toward the sun colour by a phase term around the sun direction. Cheap aerial perspective for canyons and long streets. Must be designed with the fog rework in #1795, ideally as a new fog type there, not as a parallel system.
- **Tier C, froxel volumetrics (L).** A view-space 3D texture (about 160×90×64), sun in-scattering with the cascade shadow test, light grid for ambient, temporal reprojection, composited after opaque. Gives real shafts that react to doors opening. Rendered slice by slice like `_lighttile`, or with compute.

**GL requirements and fallback.** A: none. B: depth sampling, already used by fog. C: float 3D render targets, GL 3.0 for the slice path, 4.3 for compute; off below.

**Performance cost.** A: overdraw only. B: about 0.2 ms. C: 1–2 ms, about 15 MB with history.

**Effort / risk.** A: S, low. B: M, medium (interacts with every fog brush and translucent sort). C: L, high.

**Dependencies.** C needs P5 (Mode B quality shadows, or at least static cascades) and benefits from P4. A and B need nothing.

**Upstream fit.** B: plausible if folded into #1795. C: uncertain, large GL-only feature.

**Validation.** A: in-editor placement and a fly-through. B and C: toggle cvars, A/B at fixed views, RenderDoc, timings.

**What not to do.** Do not build screen-space radial "god rays" as a stopgap: they only work when the sun disc is on screen, which is exactly not the barn-interior shot. Do not start Tier C before shadows exist.

---

### P8. Reflection probes that work with PBR

**Pitch.** Finish the open item of #1310: image-based specular for `physicalMap` materials.

**Visual impact for SG.** Revolver steel, spurs, brass lamps, bottles and windows. With direct-only PBR a metal has almost no diffuse and only a highlight when a light lines up, so it reads as black.

**Current state.** See 1.5. Reflections are a multiply on the old specular path, disabled under PBR, 32 px RGBA8 captured after tone mapping.

**Technical approach.** Capture probes before tone mapping into float cubemaps at 64–128 px; prefilter mips by roughness (GGX) at build time, cached like today's probes; split-sum BRDF LUT (one 2D texture); in `computeDeluxeLight` add `prefiltered(R, roughness) × (F0 × A + B)` with a crude specular occlusion from the lightmap luminance so interiors do not reflect the sky. Fix the per-surface probe lookup (use the surface or tile position, not the camera). Optional box projection per probe later.

**GL requirements and fallback.** Cubemap LOD sampling (`textureLod`, GL 3.0 or `ARB_shader_texture_lod`), seamless cubemaps (GL 3.2) preferred. Fallback: no IBL, as today.

**Performance cost.** About 0.1–0.3 ms at run time. Memory about 0.5–1 MB per 128 px probe; hundreds of probes on a big map need a cap or lower resolution. Build time at map load rises; it is cached.

**Effort / risk.** M–L. Risks: probe placement is still weak (#1310); light leaking through walls; the classic path binds probes per draw, the material system needs a different scheme.

**Dependencies.** PBR on world surfaces needs deluxe maps (P1). Models work without.

**Upstream fit.** Good: it closes a listed bug, and Unvanquished's art is PBR.

**Validation.** A row of spheres from rough to smooth and metal to dielectric in a test map, `r_showCubeProbes`, `r_showReflectionMaps`, energy check against a white furnace probe.

---

### P9. Better ambient occlusion (GTAO)

**Pitch.** Replace the depth-only HDAO-style pass with half-resolution GTAO and a depth-aware blur.

**Visual impact for SG.** Moderate. Grounding under porches, furniture and props, and model-to-world contact that lightmaps cannot give. Little effect in open sunlit streets, which is correct.

**Current state.** See 1.4. Noisy checkerboard, no blur, darkens direct light and emissive.

**Technical approach.** Half-resolution horizon-based integration with normals reconstructed from depth, spatial bilateral blur, bilateral upsample, same multiply composite. Reduce the artefact of darkening lit pixels by fading AO with scene luminance (a hack, since a forward renderer has no separate ambient term). Temporal accumulation only if P12 ever exists.

**GL requirements and fallback.** GL 3.0-level (R8 targets, `texelFetch`). Fallback: existing SSAO, selected by `r_SSAO 1` old, `2` GTAO.

**Performance cost.** About 0.8–1.5 ms; a few MB.

**Effort / risk.** M. Low risk, isolated pass. Halo artefacts around the view weapon need the usual depth cut-off.

**Dependencies.** None.

**Upstream fit.** Reasonable, generic, benefits Unvanquished's indoor maps more than SG.

**Validation.** `r_SSAO -1` view, A/B, timing.

**Note.** For static geometry, `-dirty` in P1 gives baked AO at zero run-time cost. Do P1 first and then judge how much GTAO still adds.

---

### P10. Contact shadows

**Pitch.** Short screen-space ray march toward the sun to shadow small details the cascades miss.

**Visual impact for SG.** Low to moderate: gun belts, hat brims, feet on the ground.

**Current state.** Nothing. Needs sun direction (available, unused).

**Technical approach.** 8–16 depth-buffer steps per pixel toward the sun, result multiplied into the Mode A shadow term. Same baked-light caveat as P5.

**GL requirements and fallback.** Depth sampling only. Off on old GPUs.

**Performance cost.** About 0.3–0.6 ms.

**Effort / risk.** S–M once P5 exists. Risk: false shadows from the view weapon and thin geometry.

**Dependencies.** P5.

**Upstream fit.** Only as an add-on to accepted shadows.

**Validation.** Toggle, close-ups.

**Verdict.** Later, after P5.

---

### P11. Water troughs and puddles

**Pitch.** Make small water read as water with probe reflection and refraction, not with SSR or planar reflections.

**Visual impact for SG.** Low. Troughs and puddles are small and seen at grazing angles.

**Current state.** `liquid_fp.glsl` broken (#850, #645). Mirror portals exist and re-render the scene.

**Technical approach.** Repair the liquid stage to use: refraction from the scene copy with normal-map distortion, Fresnel, reflection from the nearest cube probe (P8), depth-based tint. No portal pass.

**GL requirements and fallback.** As P8. Fallback: plain blended surface.

**Performance cost.** Negligible.

**Effort / risk.** M. Medium risk, the code path is long dead.

**Dependencies.** P8 for good reflections.

**Upstream fit.** Good, it fixes two open bugs.

**Validation.** A trough test map, `r_liquidMapping` toggle.

**What not to do.** No SSR: in a forward renderer without a roughness or normal buffer it costs 1–2 ms plus new buffers and fails at screen edges, for a few square metres of water. No planar reflection: it re-renders the scene for the same few square metres.

---

### P12. Motion vectors and TAA

**Pitch.** Not now.

**Visual impact for SG.** Moderate: stable fences, wires and specular. MSAA and FXAA already exist.

**Current state.** No velocity buffer, no previous-frame transforms kept for entities or bones, no jitter, single colour attachment everywhere.

**Technical approach (for the record).** Projection jitter; previous model matrices and previous bone poses per entity; a velocity output from every opaque shader permutation including `deformVertexes`, vertex animation and skinning, through MRT; history buffer with neighbourhood clamping; translucent handling.

**GL requirements and fallback.** MRT and RG16F targets (GL 3.0). Off below.

**Performance cost.** 0.5–1 ms plus the velocity writes; about 45 MB at 1440p for history and velocity.

**Effort / risk.** XL, high risk. It touches every shader permutation in both back ends, and Quake 3 content is hostile to it: multi-stage blended shaders, alpha-tested foliage, autosprites, scrolling `tcMod` textures, and particles all ghost. The cgame API gives no previous-frame entity state.

**Dependencies.** A velocity pass. FSR 2 or DLSS would additionally need a non-GL path or vendor GL interop, which is a dead end on this renderer; that argument for TAA does not hold here.

**Upstream fit.** Poor for GL; this belongs in `Daemon-vulkan`.

**Verdict.** Do not do it. If aliasing is a complaint, enable MSAA in the high presets (SG's MSAA particle fix makes that viable) and consider a spatial upscaler (FSR 1 or CAS sharpening) which needs none of the above.

---

### P13. Atmospheric sky

**Pitch.** Not now; give the existing skyboxes HDR intensity instead.

**Visual impact for SG.** Low. SG skies are painted cubemaps and the time of day is fixed per map. A physically based sky replaces art that already carries the mood, and pays off mainly with a moving sun.

**Current state.** `skybox_fp.glsl`: cubemap or Quake 3 cloud layers. Upstream has an old `skybox-wip` branch and draft PR #1299 (skybrush material), unrelated to scattering.

**Technical approach (small alternative).** A per-sky intensity multiplier and an optional analytic sun disc, so the sky is brighter than walls in the float buffer and blooms and meters correctly. Whether float cubemap formats load today is unverified.

**GL requirements and fallback.** None new.

**Performance cost.** None.

**Effort / risk.** S for the alternative; L for a Hillaire-style sky with LUTs. Risk for the alternative: legacy maps must default to 1.0.

**Dependencies.** Useful only with P3 or P4.

**Upstream fit.** The multiplier is a small generic shader keyword; fine.

**Validation.** Doorway shot from a dark interior with bloom and exposure on.

---

## 4. Summary

### 4.1 Ranking

Sorted by impact divided by effort.

| # | Proposal | Impact | Effort | Risk | Dependencies | Where |
|---|----------|--------|--------|------|--------------|-------|
| 1 | P1 Baked lighting recipe | High | S | Low–medium | none | SG tooling |
| 2 | P2 Colour grading LUT hook-up | High | S | Low | none (final LUTs after P1, P3) | SG cgame, small upstream option |
| 3 | P7-A Shaft cards, dust particles, heat haze | Medium–high | S | Low | none | SG assets and cgame |
| 4 | P3 HDR bloom | Medium–high | S–M | Low | float buffer; P1 for correct look | upstream |
| 5 | P4 Auto exposure (finish #1914) | High | M | Medium | tone mapper; P1 | upstream |
| 6 | P5-A Sun shadows, casters only | High | L | High | 0.57 rebase, upstream agreement | upstream |
| 7 | P9 GTAO | Medium | M | Low | none | upstream |
| 8 | P8 PBR reflection probes | Medium | M–L | Medium | P1 for world surfaces | upstream |
| 9 | P7-B Height and sun-tinted fog | Medium | M | Medium | fog rework #1795 | upstream |
| 10 | P13 Sky intensity | Low–medium | S | Low | P3 or P4 | upstream |
| 11 | P11 Water via probes | Low | M | Medium | P8 | upstream |
| 12 | P10 Contact shadows | Low | S–M | Medium | P5 | upstream |
| 13 | P6 HDR lightmaps | Low–medium | M + compiler | Medium | HDR-capable q3map2 | upstream |
| 14 | P7-C Froxel volumetrics | High | L | High | P5, P4 | upstream, uncertain |
| 15 | P5-B Full real-time sun | High | XL | High | P5-A, rebakes | upstream, uncertain |
| 16 | P12 TAA | Medium | XL | High | velocity pass | do not do |

### 4.2 Recommended order for the top three

1. **P1, baked lighting.** It is the foundation: it gives crisp long shadows by itself, turns on normal/specular/PBR for world surfaces, and moves new maps into the linear regime where "brightness" in the float buffer means something.
2. **P2, colour grading.** Independent of P1 technically, so the cgame plumbing can go in at once and gives an immediate result on the 1.1 maps. Final LUTs are authored after P1, because the LUT sits after tone mapping and any change upstream of it (regime, bloom) shifts what the LUT receives.
3. **P3, HDR bloom**, as the first upstream renderer PR. It depends only on the float buffer, is small enough to be reviewed, and establishes how SG features must behave in both blend regimes. P4 follows it: bloom and exposure are tuned together, and both read the same pre-tone-map buffer.

P7-A runs in parallel as art work. P5-A is the first large item and should start as a design discussion upstream while 1–3 are being done.

Chain: `P1 (linear + deluxe) → P3 (bloom on linear values) → P4 (exposure metering on linear values) → P2 final LUTs`, and separately `0.57 rebase → P5-A → P10, P7-C`.

### 4.3 First-PR plan for P1

A pull request against this repository, not against Dæmon.

Files:
- `misc/radiant/gamepack/smokinguns.game/default_build_menu.xml`: add `SG: (final HQ) ...` and matching `(single) -light HQ` entries with the P1 flags. Keep the existing entries.
- `misc/radiant/sg-texfile.py`: no change expected; confirm it accepts a BSP with an empty lightmap lump. Add a check that `maps/<name>/lm_*.tga` exist when the lump is empty, and a warning when `_q3map2_cmdline` lacks `-deluxe`.
- Packaging: the external lightmaps in `maps/<name>/` must ship with the map. I did not check how map packages are assembled today.
- `README.md`, mapping section: document the HQ recipe, the sky shader keywords (`q3map_sunExt`, `q3map_skyLight`), per-surface sample size, and the size and compile-time cost.
- `docs/`: a short "lighting a Smokin' Guns map" page with before/after shots.

Steps:
1. Pick one decompiled 1.1 map with both a sunlit street and a dark interior (for example the `br_durango` workflow the README already describes) as the reference scene. Record three `setviewpos` views: street with post shadows, interior looking out of a door, a close-up of a normal-mapped wall if one exists.
2. Compile with the current final recipe. Screenshot the three views on the `high` and `low` presets.
3. Compile with `-deluxe -external -lightmapsize 1024 -samples 4 -bounce 8 -dirty` and **without** `-sRGB`. Run `sg-texfile.py`. Load with `/devmap`. Check the log for "map features directional light mapping", check `r_showLightMaps 1` and `r_showDeluxeMaps 1`. Screenshot.
4. Add `-sRGB`. Check the log for the linear-colours line. Look specifically at smoke, glass, decals, muzzle flashes and the HUD for regime regressions. Screenshot.
5. Tune the sky shader (`q3map_sunExt` deviance and samples, `q3map_skyLight`) on the reference map only.
6. Record: compile time, `maps/<name>/` size on disk, texture memory from `listImages`, frame time from `r_speeds` on both presets.
7. `-sRGB` is in the default HQ entry (decided, see 4.4). Use step 4 to list the legacy shaders that need rework in the linear regime.

Test matrix: presets `lowest`, `low`, `medium`, `high`, `ultra`; `r_materialSystem 0` and `1` if the GPU supports it; bots (`.aas`) still build; surface sounds and bullet penetration from the `.tex` file still work on at least wood, metal and sand.

First upstream PR, separately and immediately: submit SG commit `28ec61e74` (MSAA depth copy for `depthFade`) against issue #1949. It is already written, fixes an open upstream bug, and starts the working relationship before any feature PR.

### 4.4 Open questions and things I am unsure about

Decided (2026-12-15):

- **All maps will be reworked and recompiled.** The linear regime with deluxe maps is therefore the target for every SG map. The naive regime matters only for upstream review, where features must not break existing Unvanquished and legacy maps.
- **Visual parity with SG 1.1 is not a constraint.** `-sRGB` goes into the default HQ recipe; legacy blended shaders (smoke, glass, decals) get fixed as they show up instead of being preserved.
- **Character shadows are acceptable for gameplay.** No server-side bound is needed for P5.

What these change:

- P1's main risk (regime change on legacy effects) becomes planned rework, and step 7 of the first-PR plan is settled: one HQ entry, with `-sRGB`.
- P3 and P4 can be tuned for the linear regime only on the SG side.
- P5-B (bake without direct sun, real-time sun for everything) loses its "needs rebakes" objection, since every map is rebaked anyway. It avoids Mode A's double-shadow masking hack entirely. I still recommend Mode A first because it is smaller and Mode B's CPU cost and compiler support are unverified, but if the compiler question (below) has a good answer, going straight to Mode B for SG is now a legitimate choice. Decide before the first HQ bake of a finished map, because it changes what gets baked.

Decided later the same day:

- **Map compiler: stay on NetRadiant-custom's q3map2, no fork.** It is already installed by `install-radiant.ps1`, it produced the correct output in the P1 test, and a fork would be a second codebase to maintain for one mapper. Consequences: P6 (HDR lightmaps) is dropped, since this compiler has no HDR output. For P5-B, its documentation lists a worldspawn key `_noshadersun` ("sun light from shaders is suppressed"), so a bake without direct sun needs no compiler change. That bake also loses the sun's bounce light; how much that hurts is unverified and is the test that decides between Mode A and Mode B.
- **The mapper works from Blender.** See section 5.
- **The engine is rebased to 0.57 before shadow work.** Note that 0.57 is not released: the newest upstream tag is `v0.56.2`, and the work lives on the moving branch `for-0.57.0/sync` (142 commits ahead, including a switch to C++20 and build system changes). Rebase when `v0.57.0` is tagged, or accept tracking a moving branch. P1–P4 do not need it. Nothing was rebased as part of this document.

Implemented the same evening, on request: **P6, HDR lightmaps.** This reverses "no fork" above, in the smallest form: a 113-line patch on the same q3map2, not a second codebase.

- Compiler: `misc/radiant/q3map2-hdr.patch` adds `-hdr` to the light stage of NetRadiant-custom's q3map2 (commit `68ecbed`, the installed release). With external lightmaps it writes `lm_NNNN.hdr` next to each `lm_NNNN.tga`: the same lightmap before the clamp, as a Radiance RGBE picture, linear, 1.0 being the brightest value of the `.tga`. Without `-hdr` the output is byte-identical to before. `misc/radiant/build-q3map2.sh` rebuilds it under MSYS2 MINGW64. The patch also adds a missing `<cstdint>` include that GCC 16 needs.
- Engine: `R_LoadHDRLightmap` in `daemon/src/engine/renderer/tr_bsp.cpp` loads that `.hdr` as an RGBA16F texture in place of the `.tga`, behind the new latched cvar `r_hdrLightmaps` (default on). It falls back to the `.tga` when the file is missing, when float textures are unavailable, or when the map mixes sRGB lightmaps with naive blending. The reader is a new real Radiance reader; the old `hdrRGBE` worldspawn path, which reads XMap2's own format, is untouched. No shader changed.
- Tested: on a one-room test map with an over-bright light, the `.hdr` equals the decoded `.tga` on every texel below the clamp and reaches 7.2 where the `.tga` stops at 1.0. In the game the lightmap loads as RGBA16F with `r_hdrLightmaps 1` and as before with `0`, and the wall near the light goes from a flat clamped tone to a gradient up to white.
- Not done: the light grid (models, players) and vertex-lit surfaces are still 8-bit, so a character standing on very bright ground is lit at most ×4 while the ground is not. Not tested: a real SG map, the naive regime, the material system back end, a GPU without float textures, memory (RGBA16F is 8 bytes a texel against 3; RGB9_E5 would halve it). The stock `q3map2.exe` is left alone: `install-radiant.ps1` copies the patched one beside it as `q3map2-hdr.exe`, and the build menu has two HDR entries (`SG: (final HDR) …` and `SG: (single) -light … -hdr`) that light with it using `-deluxe -sRGB -external -lightmapsize 1024 -hdr` on top of the existing final flags. These entries are the first use of P1's linear, deluxe, external recipe; P1's tuning (`-samples`, `-dirty`, sky shader) is not in them.

Still open:

1. **What is the minimum GPU you want the `high` preset to run on, and what counts as "mid-range" for the budgets above?** I assumed roughly an RTX 3060 or RX 6600 at 1440p.
2. **Is the material system (`r_materialSystem 1`) something SG intends to ship enabled?** If not, new passes can target the classic path first and state so upstream.
3. **Is a moving sun or multiple times of day per map ever planned?** If not, P13's full sky loses most of its value.

Unverified, stated as such above and collected here:

- No timing or memory figure in this document was measured. Nothing was run in-engine or captured in RenderDoc.
- The P1 compile test proved the file layout and BSP contents only. I did not load the result in the game, and did not run `sg-texfile.py` on it.
- Whether 2D/UI drawing ever targets the main FBO instead of the backbuffer.
- How the engine behaves with `-deluxe` and internal (in-BSP) lightmaps.
- The exact sizes of `_depthtile1` and `_depthtile2`.
- That the CPU submission cost dominates shadow passes on the classic path.
- The description of ioquake3 renderergl2's sunlight modes is from memory.
- Whether stock or NetRadiant-custom q3map2 can bake sky light and sun bounce without direct sun.
- Whether float or RGBE cubemaps load as skyboxes.
- The cause of the screenshot stall reported on PR #1559.
- The cvar names of the 0.57 debug sun (I read the PR description, not the diff).
- How SG's cgame draws blob shadows today (not inspected).
- The schedule of `Daemon-vulkan`. I only read its issue list and commit log; its last commit is four months old.
- Upstream acceptance of any L or XL GL feature. Ask in the linked issues first.

---

## 5. Mapping workflow for a Blender user

You cannot build a whole map in Blender: the engine needs a BSP, and the BSP needs a sealed hull made of brushes for visibility, collision and bot navigation. But almost everything the player looks at can come from Blender. The recommended split:

| Part | Tool | Why |
|------|------|-----|
| Hull: ground slab, sky box, the plain walls that seal buildings, large blockers | NetRadiant-custom, simple box brushes | q3map2 computes visibility from these. Keep them few and boxy; this is a few hours to learn, not a craft |
| Everything visible with detail: facades, porches, fences, furniture, rocks, terrain | Blender, exported as models, placed in Radiant as `misc_model` | Your existing skill. q3map2 bakes them into the BSP and lightmaps them like brushes |
| Entities: spawns, lights, triggers, doors | NetRadiant-custom | Entity definitions already ship in `misc/radiant/gamepack/` |
| Sun, sky light, surface properties | `.shader` text files | See P1 |

How the model path works (from the q3map2 documentation shipped with NetRadiant-custom, not yet tried on an SG map):

- `misc_model` with `spawnflags 4` forces the model through meta-surface merging, which is what gives it lightmaps instead of vertex light. Set `_lightmapscale` per model for hero pieces.
- `spawnflags 2` generates collision from the model's triangles. `spawnflags 16` is the variant meant for terrain. For complex props, collide with a few hand-placed clip brushes instead: it is cheaper and smoother to walk on.
- `spawnflags 32` turns vertex colour into alpha for terrain texture blending, so ground can be painted in Blender.
- The install includes an Assimp library, so q3map2 should read common formats such as OBJ directly (which formats work best is unverified; ASE and OBJ are the traditional ones).

SG-specific constraints to respect in Blender:

- Material names must be the game's shader names (`textures/...`). SG's surface sounds and bullet penetration key on them through the `.tex` file written by `sg-texfile.py`.
- A map takes at most 200 shaders (README), so reuse materials and atlas where sensible.
- Models do not block visibility. A town made only of models inside one big box draws everything all the time; the brush hull of each building is what lets the engine cull.
- Quake units: a player is about 56 units tall. Agree on one Blender scale and export preset and never change it.

Open points to settle on the first test map, before any real map is started: export format and axis/scale preset, whether lightmap UVs from Blender are honoured or regenerated (q3map2 regenerates them, unverified), and autoclip quality on stairs and porches.

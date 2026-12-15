// Surreal: the tweak catalog, presets, per-game choices and capabilities.
//
// Every line is a real engine setting, checked against Epic's console variable reference and the engine source.
// Line syntax (also accepted in Advanced):
//   r.Name=1                         Engine.ini [SystemSettings]; Live mode sets it at console priority and reads it back
//   ^r.Name=1                        read only at startup: written to the ini, Live mode only verifies it
//   [File:Section]Key=Value          another file (Engine, Game, Input) or section
//   {500-}r.Name=1  {-427}...        version guard (major*100+minor, inclusive)
//   {POOL}                           texture pool size for this PC's graphics card, in MB
#include "surreal.h"
#include <algorithm>

#define GAME_OWN { L"Game's own", nullptr }
#define END_CH { nullptr, nullptr }

const Tweak TWEAKS[] = {
// ======================================================== Fixes for one game (shown only for that game, first in their tab)
{ "jedi_interp", C_STUTTER, L"Fixes for this game", L"Camera and animation stutter",
  L"Turns on hidden interpolated rendering that Digital Foundry found. Stops camera and animation jitter when the processor is the limit, and raises frame rates by up to a fifth.", nullptr,
  0, 9999, N_VRAM12, F_LIVE | F_LAG, { 1, 1, 1 }, { GAME_OWN, { L"On", L"respawn.InterpolatedRendering=1" }, END_CH },
  L"steam:1774580|exe:JediSurvivor.exe" },   // not project:SwGame, which Jedi: Fallen Order uses too

// Oblivion Remastered (UE 5.3). Lines from the Oblivion Remastered Performance Fix (MIT, LTSharpe), which sets them inside the game; checked against Epic's CVar list.
#define OBLV L"steam:2623190|exe:OblivionRemastered-Win64-Shipping.exe"
{ "oblv_collision", C_STUTTER, L"Fixes for this game", L"Faster collision checks",
  L"Oblivion's world has about 730 huge collision shapes that every check looked through first. This files them like everything else, which cut main-processor time by about 1 ms a frame in the author's tests. For much bigger gains, the free Oblivion Remastered Performance Fix mod patches the game itself.", nullptr,
  500, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"^p.MaxPayloadSize=10000000" }, END_CH }, OBLV },
{ "oblv_nanite", C_STUTTER, L"Fixes for this game", L"No freeze when traveling",
  L"Starts Nanite's memory block at the size Oblivion always grows to, so the game doesn't freeze for up to 1.7 seconds while it resizes it at 4K. Uses 32 MB more graphics memory.", nullptr,
  500, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"^r.Nanite.Streaming.NumInitialRootPages=3072" }, END_CH }, OBLV },
{ "oblv_physics", C_STUTTER, L"Fixes for this game", L"Fewer physics steps on slow frames",
  L"Simulates frames up to 30 ms (not 20 ms) in one physics step, so a slightly slow frame doesn't make the next one slower. Falling objects and ragdolls move the same but in coarser steps.", nullptr,
  500, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"On", L"[Engine:/Script/Engine.PhysicsSettings]MaxSubstepDeltaTime=0.03\nMaxSubsteps=4" }, END_CH }, OBLV },
{ "oblv_foliage", C_STUTTER, L"Fixes for this game", L"Simpler distant foliage",
  L"Draws distant trees, grass and rocks with fewer triangles when you use DLSS or FSR. Saves about 1.5 ms a frame in dense forests; far leaves and rock edges look slightly simpler.", nullptr,
  500, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"On", L"^r.Nanite.ViewMeshLODBias.Min=0.5" }, END_CH }, OBLV },

// ======================================================== Stutter
{ "pipelinecache", C_STUTTER, L"Shader compilation", L"Shader pipeline cache",
  L"Uses the shader list the game ships with, so shaders are prepared during loading instead of mid-game.", nullptr,
  420, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"r.ShaderPipelineCache.Enabled=1" }, END_CH } },
{ "psoprecache", C_STUTTER, L"Shader compilation", L"Shader preparation while loading",
  L"Prepares the shaders each object needs as it loads and waits for them before drawing it, instead of compiling on first sight.", L"UE5",
  501, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"r.PSOPrecaching=1\n{502-}r.PSOPrecache.ProxyCreationWhenPSOReady=1" }, END_CH } },
{ "psodisk", C_STUTTER, L"Shader compilation", L"Keep compiled shaders between sessions",
  L"Saves prepared shaders to disk so the next start loads them instead of compiling them again. DirectX 12 games only.", L"DX12",
  415, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"On", L"^D3D12.PSO.DiskCache=1\n^D3D12.PSO.DriverOptimizedDiskCache=1" }, END_CH } },
{ "shadersonload", C_STUTTER, L"Shader compilation", L"Create shaders while loading",
  L"Creates shaders when a level loads instead of when they're first drawn. Less hitching, a little more memory.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"On", L"^r.CreateShadersOnLoad=1" }, END_CH } },
{ "rtbudget", C_STUTTER, L"Ray tracing", L"Spread ray-tracing work over several frames",
  L"Builds ray tracing for new areas over several frames instead of one, a common cause of hitches. From the 21 Sacraments Patch for Silent Hill 2. New objects may show reflections a moment late.", L"RAY TRACING",
  500, 9999, N_RT, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.Geometry.MaxBuiltPrimitivesPerFrame=50000" }, END_CH } },
{ "asyncload", C_STUTTER, L"Streaming and memory", L"Background loading thread",
  L"Loads level data on its own thread, so moving through the world hitches less. Unreal Engine 5 always does this.", L"UE4",
  400, 427, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"[Engine:/Script/Engine.StreamingSettings]s.AsyncLoadingThreadEnabled=True" }, END_CH } },
{ "loadbudget", C_STUTTER, L"Streaming and memory", L"Loading time per frame",
  L"Caps how long each frame spends finishing loaded objects. Smaller steps mean fewer hitches while streaming.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Smoother", L"[Engine:/Script/Engine.StreamingSettings]s.AsyncLoadingTimeLimit=3\n[Engine:/Script/Engine.StreamingSettings]s.PriorityAsyncLoadingExtraTime=10" }, END_CH } },
{ "gc", C_STUTTER, L"Streaming and memory", L"Memory clean-up timing",
  L"Cleans up unused objects less often and skips the forced clean-up after each streamed area, a common cause of traversal hitches.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Less often", L"gc.TimeBetweenPurgingPendingKillObjects=90\ns.ForceGCAfterLevelStreamedOut=0" }, END_CH } },
{ "residency", C_STUTTER, L"Streaming and memory", L"Graphics memory swapping",
  L"Stops the engine moving graphics memory on and off the card while you play, which causes hitches. From the Ishimura Patch for Dead Space. Can crash a game that runs out of graphics memory.", L"EXPERIMENTAL",
  422, 9999, N_VRAM16 | N_DX12, F_EXPERIMENTAL, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"^D3D12.ResidencyManagement=0" }, END_CH } },
{ "pool", C_STUTTER, L"Streaming and memory", L"Texture memory",
  L"Sizes the texture pool for your graphics card, so textures don't stall or blur while streaming.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Match my graphics card", L"r.Streaming.PoolSize={POOL}\nr.Streaming.LimitPoolSizeToVRAM=1" }, END_CH } },

// ======================================================== Clarity
{ "ca", C_CLARITY, L"Lens effects", L"Chromatic aberration",
  L"The red and blue color fringing towards the edges of the screen.", nullptr,
  400, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"Off", L"r.SceneColorFringeQuality=0\nr.SceneColorFringe.Max=0" }, END_CH } },
{ "vignette", C_CLARITY, L"Lens effects", L"Vignette and film grain",
  L"Darkened screen corners and the noise pattern laid over the image.", nullptr,
  400, 9999, 0, 0, { 2, 2, 2 }, { GAME_OWN, { L"No film grain", L"r.Tonemapper.Quality=3\nr.FilmGrain=0" },
                                   { L"Neither", L"r.Tonemapper.Quality=1\nr.FilmGrain=0" }, END_CH } },
{ "flares", C_CLARITY, L"Lens effects", L"Lens flares",
  L"Flares and streaks from bright lights.", nullptr,
  400, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"r.LensFlareQuality=0" }, END_CH } },
{ "bloom", C_CLARITY, L"Lens effects", L"Bloom",
  L"The glow that spreads around bright lights and skies.", nullptr,
  400, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"r.BloomQuality=0" }, END_CH } },
{ "dof", C_CLARITY, L"Lens effects", L"Depth of field",
  L"Background blur. Turning it off also removes it from cutscenes.", nullptr,
  400, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"r.DepthOfFieldQuality=0" }, END_CH } },
{ "mblur", C_CLARITY, L"Motion", L"Motion blur",
  L"Blur when the camera or objects move.", nullptr,
  400, 9999, 0, 0, { 0, 2, 2 }, { GAME_OWN, { L"Reduced", L"r.MotionBlur.Amount=0.25\nr.MotionBlur.Max=2" },
                                   { L"Off", L"r.MotionBlurQuality=0" }, END_CH } },
{ "animrate", C_CLARITY, L"Motion", L"Animation at a distance",
  L"Animates distant characters at the full frame rate instead of skipping updates, which looks choppy.", nullptr,
  400, 9999, 0, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"Full rate", L"a.URO.Enable=0" }, END_CH } },
{ "sharpen", C_CLARITY, L"Sharpness", L"Sharpening",
  L"Restores detail softened by temporal anti-aliasing and upscalers.", nullptr,
  400, 9999, 0, 0, { 0, 1, 2 }, { GAME_OWN, { L"Light", L"r.Tonemapper.Sharpen=0.5" }, { L"Medium", L"r.Tonemapper.Sharpen=1" },
                                   { L"Strong", L"r.Tonemapper.Sharpen=1.5" }, END_CH } },
{ "upscalersharp", C_CLARITY, L"Sharpness", L"Upscaler's own sharpening",
  L"Turns off DLSS and FSR sharpening, which halos edges. Use the sharpening above instead.", nullptr,
  400, 9999, 0, F_MENU, { 0, 1, 1 }, { GAME_OWN, { L"Off", L"r.NGX.DLSS.Sharpness=0\nr.FidelityFX.FSR2.Sharpness=0\nr.FidelityFX.FSR3.Sharpness=0\nr.FidelityFX.FSR.RCAS.Sharpness=0" }, END_CH } },
{ "tsrhistory", C_CLARITY, L"Sharpness", L"Temporal upscaler detail",
  L"Keeps Unreal's own upscaler (TSR) history at double resolution, so fine detail stays sharp in motion.", L"UE5",
  500, 9999, 0, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"Sharper", L"r.TSR.History.ScreenPercentage=200" }, END_CH } },

// ======================================================== Quality
{ "shadowres", C_QUALITY, L"Shadows", L"Shadow detail",
  L"Sharper shadow edges, close up and far away.", nullptr,
  400, 9999, 0, F_COSTLY, { 0, 1, 2 }, { GAME_OWN,
    { L"High", L"r.Shadow.MaxResolution=4096\nr.Shadow.MaxCSMResolution=4096\n{500-}r.Shadow.Virtual.ResolutionLodBiasDirectional=-1.5\n{500-}r.Shadow.Virtual.ResolutionLodBiasLocal=-0.5" },
    { L"Highest", L"r.Shadow.MaxResolution=4096\nr.Shadow.MaxCSMResolution=4096\nr.Shadow.RadiusThreshold=0.01\n{500-}r.Shadow.Virtual.ResolutionLodBiasDirectional=-2\n{500-}r.Shadow.Virtual.ResolutionLodBiasLocal=-1" }, END_CH } },
{ "shadowdist", C_QUALITY, L"Shadows", L"Shadow distance",
  L"Draws shadows further from the camera.", nullptr,
  400, 9999, 0, F_COSTLY, { 0, 1, 2 }, { GAME_OWN, { L"Further", L"r.Shadow.DistanceScale=1.5" }, { L"Furthest", L"r.Shadow.DistanceScale=2" }, END_CH } },
{ "viewdist", C_QUALITY, L"Distance and detail", L"View distance",
  L"Draws objects further away before they fade out.", nullptr,
  400, 9999, 0, 0, { 0, 1, 2 }, { GAME_OWN, { L"Further", L"r.ViewDistanceScale=1.5" }, { L"Furthest", L"r.ViewDistanceScale=3" }, END_CH } },
{ "lod", C_QUALITY, L"Distance and detail", L"Model detail at a distance",
  L"Keeps full-detail models and foliage further away, so less visible pop-in.", nullptr,
  400, 9999, 0, F_COSTLY, { 0, 1, 2 }, { GAME_OWN, { L"Higher", L"r.StaticMeshLODDistanceScale=0.5\nfoliage.LODDistanceScale=2" },
                                          { L"Highest", L"r.StaticMeshLODDistanceScale=0.25\nfoliage.LODDistanceScale=3" }, END_CH } },
{ "lights", C_QUALITY, L"Distance and detail", L"Light draw distance",
  L"Keeps small lights on further away instead of fading them out.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Further", L"r.LightMaxDrawDistanceScale=2" }, END_CH } },
{ "detailmode", C_QUALITY, L"Distance and detail", L"Scene detail",
  L"Shows the extra props and effects that are meant only for the highest settings.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Highest", L"{-503}r.DetailMode=2\n{504-}r.DetailMode=3" }, END_CH } },
{ "aniso", C_QUALITY, L"Distance and detail", L"Texture filtering",
  L"Sharp textures on surfaces seen at an angle, such as floors and roads.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"16x", L"r.MaxAnisotropy=16" }, END_CH } },
{ "ssr", C_QUALITY, L"Effects", L"Screen-space reflections",
  L"Highest-quality reflections on wet and glossy surfaces, where the game uses them.", nullptr,
  400, 9999, 0, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"Highest", L"r.SSR.Quality=4" }, END_CH } },
{ "fog", C_QUALITY, L"Effects", L"Volumetric fog detail",
  L"Smoother light shafts and fog with less flicker.", nullptr,
  410, 9999, 0, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"Higher", L"r.VolumetricFog.GridPixelSize=4" }, END_CH } },
{ "cinematic", C_QUALITY, L"Effects", L"Above the game's highest preset",
  L"Unreal's Cinematic level for shadows, effects, foliage, textures and post-processing. Replaces those menu settings.", nullptr,
  400, 9999, 0, F_COSTLY | F_MENU, { 0, 0, 1 }, { GAME_OWN,
    { L"Cinematic", L"sg.ShadowQuality=4\nsg.PostProcessQuality=4\nsg.TextureQuality=4\nsg.EffectsQuality=4\nsg.FoliageQuality=4\n{426-}sg.ShadingQuality=4" }, END_CH } },

// ======================================================== Lighting (upgrades what the game ships with; gated by its capabilities)
{ "hwlumen", C_LIGHTING, L"Lighting engine", L"Ray-traced lighting",
  L"Switches the lighting from its software approximation to hardware ray tracing: sharper reflections, more accurate bounce light, and often faster on RTX and RX 7000 cards.", L"HARDWARE LUMEN",
  500, 9999, N_RT | N_LUMEN, F_COSTLY, { 0, 1, 1 }, { GAME_OWN, { L"On", L"r.Lumen.HardwareRayTracing=1" }, END_CH } },
{ "hitlighting", C_LIGHTING, L"Lighting engine", L"Reflection quality",
  L"Reflections show the real materials of what they reflect, so mirrors and water look like mirrors.", L"HARDWARE LUMEN",
  500, 9999, N_HWRT_LUMEN, F_COSTLY, { 0, 0, 2 }, { GAME_OWN,
    { L"Standard", L"r.Lumen.HardwareRayTracing.LightingMode=0\n{-503}r.Lumen.Reflections.HardwareRayTracing.LightingMode=0" },
    { L"Best (mirror-like)", L"r.Lumen.HardwareRayTracing.LightingMode=2\n{-503}r.Lumen.Reflections.HardwareRayTracing.LightingMode=2" }, END_CH } },
{ "farfield", C_LIGHTING, L"Lighting engine", L"Distant lighting",
  L"Traces lighting and reflections against far-away scenery too, so distant areas stop going flat.", L"HARDWARE LUMEN",
  501, 9999, N_HWRT_LUMEN, 0, { 0, 1, 1 }, { GAME_OWN, { L"On", L"r.LumenScene.FarField=1" }, END_CH } },
{ "lumenquality", C_LIGHTING, L"Lighting engine", L"Lighting quality",
  L"Global illumination and reflection quality. Epic is the game's highest menu level; Cinematic goes past it.", nullptr,
  500, 9999, N_LUMEN, F_COSTLY | F_MENU, { 0, 1, 2 }, { GAME_OWN, { L"Epic", L"sg.GlobalIlluminationQuality=3\nsg.ReflectionQuality=3" },
                                                       { L"Cinematic", L"sg.GlobalIlluminationQuality=4\nsg.ReflectionQuality=4" }, END_CH } },
{ "translucent", C_LIGHTING, L"Lighting engine", L"Reflections on glass and water",
  L"Gives see-through surfaces full reflections instead of blurry ones.", nullptr,
  502, 9999, N_LUMEN, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"On", L"r.Lumen.TranslucencyReflections.FrontLayer.Allow=1\nr.Lumen.TranslucencyReflections.FrontLayer.EnableForProject=1" }, END_CH } },
{ "dlssrr", C_LIGHTING, L"Noise clean-up", L"DLSS Ray Reconstruction",
  L"Hands the clean-up of ray-traced lighting to DLSS Ray Reconstruction, which this game ships but leaves off. Sharper, steadier reflections and shadows than the engine's own.", L"EXPERIMENTAL",
  0, 9999, N_DLSS_RR, F_DLSS | F_EXPERIMENTAL, { 0, 0, 0 }, { GAME_OWN,
    { L"On", L"r.NGX.DLSS.DenoiserMode=1\nr.Shadow.Denoiser=0\n{500-}r.Lumen.Reflections.Temporal=0\n{500-}r.Lumen.Reflections.BilateralFilter=0\n{500-}r.Lumen.Reflections.ScreenSpaceReconstruction=0" }, END_CH } },
{ "addlumen", C_LIGHTING, L"Lighting engine", L"Add modern lighting to this game",
  L"Turns on Unreal's modern lighting (Lumen) in a game that shipped without it. Works best with ray tracing built in; without it, results depend on how the game was built. Check how it looks.", L"EXPERIMENTAL",
  500, 9999, N_NO_LUMEN, F_COSTLY | F_EXPERIMENTAL | F_RISKY, { 0, 0, 0 }, { GAME_OWN,
    { L"On", L"r.DynamicGlobalIlluminationMethod=1\nr.ReflectionMethod=1" }, END_CH } },
{ "rtreflections", C_LIGHTING, L"Ray tracing", L"Ray-traced reflections",
  L"Real reflections on every surface, instead of screen-space ones that vanish at the screen edge.", L"RAY TRACING",
  422, 427, N_RT, F_COSTLY, { 0, 1, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.Reflections=1" }, END_CH } },
{ "rtshadows", C_LIGHTING, L"Ray tracing", L"Ray-traced shadows",
  L"Shadows that soften with distance from the object, like real ones.", L"RAY TRACING",
  422, 427, N_RT, F_COSTLY, { 0, 1, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.Shadows=1" }, END_CH } },
{ "rtao", C_LIGHTING, L"Ray tracing", L"Ray-traced ambient occlusion",
  L"Accurate contact shadows in corners and under objects.", L"RAY TRACING",
  422, 427, N_RT, F_COSTLY, { 0, 1, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.AmbientOcclusion=1" }, END_CH } },
{ "rtgi", C_LIGHTING, L"Ray tracing", L"Ray-traced global illumination",
  L"Light bounces off surfaces and colors the scene around them.", L"RAY TRACING",
  422, 427, N_RT, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.GlobalIllumination=1" }, END_CH } },
{ "rttranslucency", C_LIGHTING, L"Ray tracing", L"Ray-traced glass",
  L"Correct refraction and reflections through glass and water.", L"RAY TRACING",
  422, 427, N_RT, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.Translucency=1" }, END_CH } },
{ "nanitert", C_LIGHTING, L"Geometry and shadows", L"Ray tracing at full detail",
  L"Ray traces against the full-detail models instead of simplified stand-ins, so shadows and reflections match the geometry.", L"HARDWARE LUMEN",
  504, 9999, N_RT | N_NANITE, F_COSTLY | F_EXPERIMENTAL, { 0, 0, 1 }, { GAME_OWN, { L"On", L"r.RayTracing.Nanite.Mode=1" }, END_CH } },
{ "nanitedetail", C_LIGHTING, L"Geometry and shadows", L"Geometry detail",
  L"Draws the game's high-detail models with twice the triangle density.", L"UE5",
  500, 9999, N_NANITE, F_COSTLY, { 0, 0, 1 }, { GAME_OWN, { L"Higher", L"r.Nanite.MaxPixelsPerEdge=0.5" }, END_CH } },
{ "vsm", C_LIGHTING, L"Geometry and shadows", L"Virtual shadow maps",
  L"Switches the game to Unreal Engine 5's high-detail shadow system. Check how it looks: some games weren't set up for it.", L"EXPERIMENTAL",
  500, 9999, 0, F_COSTLY | F_EXPERIMENTAL, { 0, 0, 0 }, { GAME_OWN, { L"On", L"r.Shadow.Virtual.Enable=1" }, END_CH } },

// ======================================================== Input lag and fixes
{ "framequeue", C_INPUT, L"Latency", L"Frames queued ahead",
  L"Fewer frames waiting for the screen means the game reacts sooner to your input.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Fewer", L"^RHI.MaximumFrameLatency=1" },
                                   { L"Fewest", L"^RHI.MaximumFrameLatency=1\nr.OneFrameThreadLag=0\n{426-}r.GTSyncType=1" }, END_CH } },
{ "tearing", C_INPUT, L"Latency", L"Variable refresh rate in borderless",
  L"Lets G-Sync, FreeSync and uncapped frame rates work in borderless windowed mode.", nullptr,
  420, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"On", L"^r.D3D12.UseAllowTearing=1\n^r.D3D11.UseAllowTearing=1" }, END_CH } },
{ "mouse", C_INPUT, L"Latency", L"Mouse smoothing and acceleration",
  L"Raw mouse movement: the camera turns exactly as far as you move.", nullptr,
  400, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"Off", L"[Input:/Script/Engine.InputSettings]bEnableMouseSmoothing=False\n[Input:/Script/Engine.InputSettings]bViewAccelerationEnabled=False" }, END_CH } },
{ "fpscap", C_INPUT, L"Startup and display", L"Frame-rate cap",
  L"Removes the engine's frame-rate cap and smoothing. Some games tie physics or animation to it.", nullptr,
  400, 9999, 0, F_RISKY, { 0, 0, 0 }, { GAME_OWN, { L"Uncapped", L"t.MaxFPS=0\n[Engine:/Script/Engine.Engine]bSmoothFrameRate=False\n[Engine:/Script/Engine.Engine]bUseFixedFrameRate=False" }, END_CH } },
{ "intros", C_INPUT, L"Startup and display", L"Intro videos",
  L"Skips the logo videos at startup.", nullptr,
  400, 9999, 0, 0, { 0, 1, 1 }, { GAME_OWN, { L"Skip", L"[Game:/Script/MoviePlayer.MoviePlayerSettings]bWaitForMoviesToComplete=False\n[Game:/Script/MoviePlayer.MoviePlayerSettings]bMoviesAreSkippable=True\n[Game:/Script/MoviePlayer.MoviePlayerSettings]!StartupMovies=ClearArray" }, END_CH } },
{ "ultrawide", C_INPUT, L"Startup and display", L"Ultrawide field of view",
  L"Widens the view on ultrawide screens instead of cutting off the top and bottom.", nullptr,
  400, 9999, 0, F_ULTRAWIDE, { 1, 1, 1 }, { GAME_OWN, { L"Widen", L"[Engine:/Script/Engine.LocalPlayer]AspectRatioAxisConstraint=AspectRatio_MaintainYFOV" }, END_CH } },
// ======================================================== Unity (boot.config in <Game>_Data, and the player's documented launch options)
{ "u_gfxjobs", C_STUTTER, L"Processor load", L"Use more processor cores for drawing",
  L"Spreads the game's drawing work over more processor cores (Unity's graphics jobs). Can reduce stutter when the processor is the limit. Some games crash or hold their frame rate down with it: turn it off if the game won't start.", L"EXPERIMENTAL",
  504, 999999, 0, F_EXPERIMENTAL, { 0, 0, 0 }, { GAME_OWN, { L"On", L"[Boot]gfx-enable-gfx-jobs=1\n[Boot]gfx-enable-native-gfx-jobs=1" }, END_CH }, nullptr, E_UNITY },
{ "u_api", C_STUTTER, L"Graphics mode", L"Graphics mode",
  L"Which graphics API the game starts with. The game's own is safest. DirectX 11 is often the smoothest in Unity games; DirectX 12 and Vulkan can help when the processor is the limit. A game that doesn't include the one you pick starts with its usual one.", nullptr,
  0, 999999, 0, F_ARGS, { 0, 0, 0 }, { GAME_OWN, { L"DirectX 11", L"[Args]-force-d3d11" }, { L"DirectX 12", L"[Args]-force-d3d12" }, { L"Vulkan", L"[Args]-force-vulkan" }, END_CH }, nullptr, E_UNITY },
{ "u_window", C_INPUT, L"Display", L"Fullscreen mode",
  L"Exclusive fullscreen gives the game the screen to itself: usually the least input lag, and G-Sync or FreeSync work in older games. Borderless makes switching windows with Alt+Tab instant. Unity games remember the mode they last used: to go back, choose Game's own here and change it in the game's own display menu.", nullptr,
  201801, 999999, 0, F_ARGS, { 0, 0, 0 }, { GAME_OWN, { L"Exclusive", L"[Args]-screen-fullscreen 1\n[Args]-window-mode exclusive" }, { L"Borderless", L"[Args]-screen-fullscreen 1\n[Args]-window-mode borderless" }, END_CH }, nullptr, E_UNITY },
{ "u_monitor", C_INPUT, L"Display", L"Open on screen",
  L"For games that open on the wrong screen. Numbers usually follow Windows' display order (Settings > System > Display > Identify). The game may remember the screen afterwards.", nullptr,
  0, 999999, 0, F_ARGS, { 0, 0, 0 }, { GAME_OWN, { L"1", L"[Args]-monitor 1" }, { L"2", L"[Args]-monitor 2" }, { L"3", L"[Args]-monitor 3" }, END_CH }, nullptr, E_UNITY },

// ======================================================== Frostbite (user.cfg next to the game; Dead Space: Ishimura Patch's own file)
{ "is_suballoc", C_STUTTER, L"Ishimura Patch", L"Memory packing",
  L"Ishimura Patch's main fix: it packs small graphics memory requests together so the game stops hitching as it streams new areas. Turning it off keeps the patch's other fixes.", nullptr,
  0, 9999, N_ISHIMURA, 0, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"[Ishimura:Fix]Suballocate=0" }, END_CH }, L"exe:Dead Space.exe", E_FROSTBITE },
{ "is_cap", C_STUTTER, L"Ishimura Patch", L"Frame-rate cap",
  L"Ishimura Patch's own cap. An even cap feels smoother than a higher but uneven frame rate; Below refresh is 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.", nullptr,
  0, 9999, N_ISHIMURA, 0, { 1, 1, 1 }, { GAME_OWN, { L"Below refresh", L"[Ishimura:FrameRate]MaxFps={CAP}" }, { L"60", L"[Ishimura:FrameRate]MaxFps=60" }, { L"120", L"[Ishimura:FrameRate]MaxFps=120" }, END_CH }, L"exe:Dead Space.exe", E_FROSTBITE },
{ "fb_ahead", C_STUTTER, L"Frame pacing", L"Frames prepared ahead",
  L"How many frames the processor prepares before the graphics card shows them. 3 evens out stutter, the fix Dead Space players set in NVIDIA's settings, so presets use it there; 1 gives the least input lag.", nullptr,
  0, 9999, 0, F_LAG, { 3, 3, 3 }, { GAME_OWN, { L"1", L"[UserCfg]RenderDevice.RenderAheadLimit=1" }, { L"2", L"[UserCfg]RenderDevice.RenderAheadLimit=2" }, { L"3", L"[UserCfg]RenderDevice.RenderAheadLimit=3" }, END_CH }, nullptr, E_FROSTBITE },
{ "fb_cap", C_STUTTER, L"Frame pacing", L"Frame-rate cap",
  L"An even cap feels smoother than a higher but uneven frame rate. Below refresh is 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.", nullptr,
  0, 9999, N_NO_ISHIMURA, 0, { 1, 1, 1 }, { GAME_OWN, { L"Below refresh", L"[UserCfg]GameTime.MaxVariableFps={CAP}" }, { L"60", L"[UserCfg]GameTime.MaxVariableFps=60" }, { L"120", L"[UserCfg]GameTime.MaxVariableFps=120" }, END_CH }, nullptr, E_FROSTBITE },
{ "fb_graph", C_STUTTER, L"Testing", L"Show frame-time graph",
  L"Shows Frostbite's own frame-rate counter and frame-time graph in a corner, so stutter spikes are easy to see. If it appears, the game reads Surreal's file.", nullptr,
  0, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"On", L"[UserCfg]PerfOverlay.DrawFps=1\n[UserCfg]PerfOverlay.DrawGraph=1" }, END_CH }, nullptr, E_FROSTBITE },
{ "fb_blur", C_CLARITY, L"Blur", L"Motion blur",
  L"Turns off the engine's motion blur, for a sharper picture when the camera moves.", nullptr,
  0, 9999, 0, 0, { 1, 1, 1 }, { GAME_OWN, { L"Off", L"[UserCfg]WorldRender.MotionBlurEnable=0" }, END_CH }, nullptr, E_FROSTBITE },
{ "fb_triple", C_INPUT, L"Latency", L"Triple buffering",
  L"With V-Sync on, triple buffering adds a frame of input lag. Off lowers it; with V-Sync off this changes nothing.", nullptr,
  0, 9999, 0, 0, { 0, 0, 0 }, { GAME_OWN, { L"Off", L"[UserCfg]RenderDevice.TripleBufferingEnable=0" }, END_CH }, nullptr, E_FROSTBITE },
};
const int TWEAK_COUNT = sizeof(TWEAKS) / sizeof(TWEAKS[0]);

const wchar_t* cat_name(int c) {
    switch (c) { case C_STUTTER: return L"Stutter"; case C_CLARITY: return L"Clarity"; case C_QUALITY: return L"Quality"; case C_LIGHTING: return L"Lighting"; case C_INPUT: return L"Input lag"; }
    return L"";
}
bool tweak_for_game(const Tweak& t, const Game& g) {
    if (!t.only) return true;
    for (auto& m : split(t.only, L'|')) {
        size_t c = m.find(L':');
        if (c == wstr::npos) continue;
        wstr k = m.substr(0, c), v = m.substr(c + 1);
        if (k == L"steam" && g.steam_appid == v) return true;
        if (k == L"project" && ieq(g.project, v)) return true;
        if (k == L"exe" && ieq(file_part(g.exe), v)) return true;
    }
    return false;
}
int tweak_index(const char* id) {
    for (int i = 0; i < TWEAK_COUNT; ++i) if (strcmp(TWEAKS[i].id, id) == 0) return i;
    return -1;
}

// ---------------------------------------------------------------- availability and presets
static bool g_ultrawide_known = false, g_ultrawide = false;
static bool is_ultrawide() { if (!g_ultrawide_known) { g_ultrawide = ultrawide_display(); g_ultrawide_known = true; } return g_ultrawide; }

int pool_mb() {
    static int cached = -1;
    if (cached >= 0) return cached;
    unsigned long long v = gpu_vram_mb(nullptr);
    cached = v >= 15500 ? 6144 : v >= 11500 ? 4096 : v >= 9500 ? 3072 : v >= 7500 ? 2048 : v >= 5500 ? 1536 : 0;
    return cached;
}

Availability tweak_available(const Tweak& t, const Game& g, const Caps& c) {
    Availability a;
    int v = g.ev();
    if (t.engine != g.engine || !tweak_for_game(t, g)) { a.shown = false; a.usable = false; return a; }
    if (v && (v < t.min_ver || v > t.max_ver)) { a.shown = false; a.usable = false; return a; }
    unsigned long long vram = gpu_vram_mb(nullptr);
    if ((t.needs & N_VRAM16) && vram < 15500) { a.shown = false; a.usable = false; return a; }
    if ((t.needs & N_DLSS_RR) && (!nvidia_gpu() || !game_has_file(g, L"nvngx_dlssd.dll"))) { a.shown = false; a.usable = false; return a; }
    if ((t.needs & N_VRAM12) && vram && vram < 11500)
        a.why = L"Your graphics card has less than 12 GB of memory. Digital Foundry found this makes stutter worse on such cards, so presets leave it off.";
    if (!strcmp(t.id, "pool") && pool_mb() == 0) { a.shown = false; a.usable = false; return a; }
    if (t.only && !strncmp(t.id, "oblv_", 5) && is_file(g.bin_dir + L"OblivionPerfFix.ini"))
        a.why = L"Oblivion Remastered Performance Fix is installed. It sets this itself, so this line only repeats it.";
    if ((t.needs & N_ISHIMURA) && !ishimura_installed_fast(g)) { a.shown = false; a.usable = false; return a; }
    if ((t.flags & F_ARGS) && (g.store == ST_XBOX || g.store == ST_EPIC || g.store == ST_EA)) {
        // Surreal can only pass start-up options through Steam or by starting the program itself.
        a.usable = false;
        wstr opts;
        for (int i = 1; i < t.count(); ++i) {
            for (auto& l : split(t.ch[i].lines, L'\n')) if (starts_with_i(l, L"[Args]")) { if (!opts.empty()) opts += L", "; opts += l.substr(6); }
        }
        if (g.store == ST_XBOX) a.why = L"The Xbox app can't pass start-up options to games, so this can't be set.";
        else if (g.store == ST_EPIC) a.why = L"Epic games must start from the Epic Games Launcher. Set it there instead: Library, the game's three dots, Manage, Launch Options. Options: " + opts + L".";
        else a.why = L"EA app games must start from the EA app. Set it there instead: Library, the game's three dots, View properties, Advanced launch options. Options: " + opts + L".";
        return a;
    }
    if ((t.needs & N_NO_ISHIMURA) && ishimura_game(g) && ishimura_installed_fast(g)) { a.usable = false; a.why = L"Handled by Ishimura Patch's own cap above."; return a; }
    if (!strcmp(t.id, "is_suballoc") && vram >= 7000 && vram < 12800)
        a.why = L"Off in presets on cards with 8 to 12 GB of graphics memory, like yours: the patch's author reports crashes with it on.";
    if ((t.needs & N_NO_LUMEN) && c.lumen_gi == T_YES) { a.shown = false; a.usable = false; return a; }
    if (t.needs & (N_RT | N_HWRT_LUMEN)) {
        if (c.rt == T_NO) { a.usable = false; a.why = L"This game shipped without ray tracing, so it can't be turned on from outside."; return a; }
    }
    if (t.needs & (N_LUMEN | N_HWRT_LUMEN)) {
        if (c.lumen_gi == T_NO && c.lumen_refl == T_NO) { a.usable = false; a.why = L"This game doesn't use Lumen."; return a; }
    }
    if ((t.needs & N_NANITE) && c.nanite == T_NO) { a.usable = false; a.why = L"This game doesn't use Nanite."; return a; }
    bool unknown = ((t.needs & (N_RT | N_HWRT_LUMEN)) && c.rt == T_UNKNOWN) || ((t.needs & (N_LUMEN | N_HWRT_LUMEN | N_NO_LUMEN)) && c.lumen_gi == T_UNKNOWN)
                   || ((t.needs & N_NANITE) && c.nanite == T_UNKNOWN);
    if (unknown && a.why.empty()) a.why = L"Not checked yet. Turn on the in-game check (Verify) and start the game once to see if this game supports it. Until then it's applied and does nothing if unsupported.";
    return a;
}
int preset_choice(const Tweak& t, int profile, const Game& g, const Caps& c) {
    if (profile <= P_GAME || profile > P_MAX) return 0;
    Availability a = tweak_available(t, g, c);
    if (!a.usable) return 0;
    if ((t.flags & F_ULTRAWIDE) && !is_ultrawide()) return 0;
    if ((t.needs & N_VRAM12) && !a.why.empty()) return 0;
    if (!strcmp(t.id, "is_suballoc")) { unsigned long long vr = gpu_vram_mb(nullptr); return vr >= 7000 && vr < 12800 ? 1 : 0; }
    if (!strcmp(t.id, "fb_ahead") && !ishimura_game(g)) return 0;   // the 3-frame fix is known for Dead Space only
    return std::min(t.pre[profile - 1], t.count() - 1);
}
bool hw_lumen_active(const Selection& s, const Game& g, const Caps& c) {
    if (c.hw_lumen == T_YES) return true;
    int i = tweak_index("hwlumen");
    return i >= 0 && effective_choice(TWEAKS[i], s, g, c) > 0;
}
int effective_choice(const Tweak& t, const Selection& s, const Game& g, const Caps& c) {
    Availability a = tweak_available(t, g, c);
    if (!a.shown || !a.usable) return 0;
    auto it = s.pick.find(t.id);
    int ch = it != s.pick.end() ? it->second : preset_choice(t, s.profile == P_CUSTOM ? P_RECOMMENDED : s.profile, g, c);
    if (ch < 0 || ch >= t.count()) ch = 0;
    return ch;
}
int detect_profile(const Selection& s, const Game& g, const Caps& c) {
    auto matches = [&](int p) {
        for (int i = 0; i < TWEAK_COUNT; ++i) if (effective_choice(TWEAKS[i], s, g, c) != preset_choice(TWEAKS[i], p, g, c)) return false;
        return s.custom.empty() || p == P_CUSTOM;
    };
    if (!g.unreal()) {   // other engines offer Game's own and Recommended only
        if (matches(P_RECOMMENDED) && s.profile != P_GAME) return P_RECOMMENDED;
        if (matches(P_GAME)) return P_GAME;
        if (matches(P_RECOMMENDED)) return P_RECOMMENDED;
        return P_CUSTOM;
    }
    if (s.profile != P_CUSTOM && matches(s.profile)) return s.profile;
    for (int p : { P_RECOMMENDED, P_GAME, P_FIXES, P_MAX }) if (matches(p)) return p;
    return P_CUSTOM;
}

bool engine_has_tweaks(const Game& g) {
    Caps c;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (tweak_available(TWEAKS[i], g, c).shown) return true;
    return false;
}
int tab_count_for(const Game& g, int cat) {
    Caps c; int n = 0;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (TWEAKS[i].cat == cat && tweak_available(TWEAKS[i], g, c).shown) ++n;
    return n;
}

// ---------------------------------------------------------------- per-game files
static wstr safe_id(const wstr& id) {
    wstr o;
    for (wchar_t ch : id) o += (iswalnum(ch) || ch == L'-' || ch == L'_') ? ch : L'_';
    return o;
}
wstr game_file(const Game& g, const wstr& ext) { return g_data_dir + L"Games\\" + safe_id(g.id) + ext; }

void load_selection(const Game& g, Selection& s) {
    s = Selection();
    wstr f = game_file(g, L".ini");
    if (!is_file(f)) return;
    s.profile = _wtoi(ini_read(f, L"Selection", L"Profile", L"2").c_str());
    if (s.profile < P_GAME || s.profile > P_CUSTOM) s.profile = P_RECOMMENDED;
    s.live = ini_read(f, L"Selection", L"Live", L"0") == L"1";
    s.lock_file = ini_read(f, L"Selection", L"LockFile", L"1") == L"1";
    s.device_profile = ini_read(f, L"Selection", L"DeviceProfile", L"1") == L"1";
    s.console = ini_read(f, L"Selection", L"Console", L"0") == L"1";
    s.launch_args = ini_read(f, L"Selection", L"LaunchArgs");
    for (auto& k : ini_keys(f, L"Picks")) s.pick[narrow(k)] = _wtoi(ini_read(f, L"Picks", k).c_str());
    str raw;
    if (read_file(game_file(g, L".custom.txt"), raw)) { int enc; s.custom = decode_text(raw, &enc); }
}
void save_selection(const Game& g, const Selection& s) {
    wstr f = game_file(g, L".ini");
    mkdirs(parent_of(f));
    // Rewrite the Picks section from scratch.
    for (auto& k : ini_keys(f, L"Picks")) ini_write(f, L"Picks", k, nullptr);
    auto put = [&](const wchar_t* k, const wstr& v) { ini_write(f, L"Selection", k, &v); };
    put(L"Name", g.name);
    put(L"Profile", fmt(L"%d", s.profile));
    put(L"Live", s.live ? L"1" : L"0");
    put(L"LockFile", s.lock_file ? L"1" : L"0");
    put(L"DeviceProfile", s.device_profile ? L"1" : L"0");
    put(L"Console", s.console ? L"1" : L"0");
    put(L"LaunchArgs", s.launch_args);
    for (auto& [k, v] : s.pick) { wstr val = fmt(L"%d", v); ini_write(f, L"Picks", widen(k), &val); }
    if (s.custom.empty()) delete_file(game_file(g, L".custom.txt"));
    else write_file(game_file(g, L".custom.txt"), encode_text(s.custom, ENC_UTF8BOM));
    settings_changed();
}
static int tri_of(const wstr& v) { return v == L"1" ? T_YES : v == L"0" ? T_NO : T_UNKNOWN; }
static wstr tri_text(int t) { return t == T_YES ? L"1" : t == T_NO ? L"0" : L""; }
Caps load_caps(const Game& g) {
    Caps c;
    wstr f = game_file(g, L".ini");
    c.rt = tri_of(ini_read(f, L"Caps", L"RayTracing"));
    c.lumen_gi = tri_of(ini_read(f, L"Caps", L"LumenGI"));
    c.lumen_refl = tri_of(ini_read(f, L"Caps", L"LumenReflections"));
    c.hw_lumen = tri_of(ini_read(f, L"Caps", L"HardwareLumen"));
    c.nanite = tri_of(ini_read(f, L"Caps", L"Nanite"));
    c.vsm = tri_of(ini_read(f, L"Caps", L"VirtualShadows"));
    c.dfields = tri_of(ini_read(f, L"Caps", L"DistanceFields"));
    c.readback = tri_of(ini_read(f, L"Caps", L"Readback"));
    c.source = ini_read(f, L"Caps", L"Source");
    c.when = wcstoull(ini_read(f, L"Caps", L"When", L"0").c_str(), nullptr, 10);
    // Unreal Engine 4 has no Lumen or Nanite.
    if (g.ue_major == 4) { c.lumen_gi = c.lumen_refl = c.hw_lumen = c.nanite = c.vsm = T_NO; }
    return c;
}
void save_caps(const Game& g, const Caps& c) {
    wstr f = game_file(g, L".ini");
    mkdirs(parent_of(f));
    auto put = [&](const wchar_t* k, const wstr& v) { if (v.empty()) ini_write(f, L"Caps", k, nullptr); else ini_write(f, L"Caps", k, &v); };
    put(L"RayTracing", tri_text(c.rt)); put(L"LumenGI", tri_text(c.lumen_gi)); put(L"LumenReflections", tri_text(c.lumen_refl));
    put(L"HardwareLumen", tri_text(c.hw_lumen)); put(L"Nanite", tri_text(c.nanite)); put(L"VirtualShadows", tri_text(c.vsm));
    put(L"DistanceFields", tri_text(c.dfields)); put(L"Readback", tri_text(c.readback));
    put(L"Source", c.source); put(L"When", fmt(L"%llu", c.when));
}

// ---------------------------------------------------------------- lines to entries
static bool key_ok(const wstr& k) {
    if (k.empty()) return false;
    for (wchar_t ch : k) if (!(iswalnum(ch) || ch == L'.' || ch == L'_' || ch == L'!' || ch == L'+' || ch == L'-' || ch == L'@')) return false;
    return true;
}
bool parse_lines(const wstr& lines, const Game& g, const str& tweak, std::vector<Entry>& out, wstr* errors) {
    bool ok = true;
    wstr cur_file = L"Engine", cur_sec = L"SystemSettings";   // Advanced: a bare [Section] header line switches the section
    if (g.engine == E_UNITY) { cur_file = L"Boot"; cur_sec.clear(); }
    else if (g.engine == E_FROSTBITE) { cur_file = L"UserCfg"; cur_sec.clear(); }
    else if (!g.unreal()) { cur_file = L"Args"; cur_sec.clear(); }
    int n = 0;
    for (auto raw : split(replace_all(lines, L"\r", L""), L'\n')) {
        ++n;
        wstr l = trim(raw);
        if (l.empty() || l[0] == L';' || l[0] == L'#' || starts_with_i(l, L"//")) continue;
        // version guard
        if (l[0] == L'{' && l.find(L'}') != wstr::npos && l.find(L'-') < l.find(L'}')) {
            size_t e = l.find(L'}');
            wstr g1 = l.substr(1, e - 1);
            size_t d = g1.find(L'-');
            int lo = d == 0 ? 0 : _wtoi(g1.substr(0, d).c_str());
            int hi = d + 1 >= g1.size() ? 999999 : _wtoi(g1.substr(d + 1).c_str());
            l = trim(l.substr(e + 1));
            if (g.ev() && (g.ev() < lo || g.ev() > hi)) continue;
        }
        bool startup = false;
        if (!l.empty() && l[0] == L'^') { startup = true; l = trim(l.substr(1)); }
        wstr file = cur_file, sec = cur_sec;
        if (!l.empty() && l[0] == L'[') {
            size_t e = l.find(L']');
            if (e == wstr::npos) { ok = false; if (errors) *errors += fmt(L"Line %d: a [ without a closing ].\n", n); continue; }
            wstr inside = l.substr(1, e - 1);
            size_t colon = inside.find(L':');
            // [File:Section] (File is a short name without slashes) or [Section]
            if (colon != wstr::npos && inside.substr(0, colon).find(L'/') == wstr::npos && colon > 0 && colon < 20) { file = inside.substr(0, colon); sec = inside.substr(colon + 1); }
            else if (!g.unreal() && (ieq(inside, L"Boot") || ieq(inside, L"UserCfg") || ieq(inside, L"Args") || ieq(inside, L"Ishimura"))) { file = inside; sec.clear(); }
            else sec = inside;
            l = trim(l.substr(e + 1));
            if (l.empty()) { cur_file = file; cur_sec = sec; continue; }   // a header line
        }
        wstr k, v;
        size_t eq = l.find(L'=');
        bool flag_only = ieq(file, L"Args") && l[0] == L'-' && l.find_first_of(L" \t") == wstr::npos;
        if (flag_only) { k = l; }   // a launch flag on its own (-force-d3d11, -memorysetup-x=1)
        else if (eq == wstr::npos) {
            size_t sp = l.find_first_of(L" \t");   // console style "r.Name 1"
            if (sp == wstr::npos) { ok = false; if (errors) *errors += fmt(L"Line %d: \"%s\" has no value.\n", n, l.c_str()); continue; }
            k = trim(l.substr(0, sp)); v = trim(l.substr(sp + 1));
        } else { k = trim(l.substr(0, eq)); v = trim(l.substr(eq + 1)); }
        if (!flag_only && !key_ok(k)) { ok = false; if (errors) *errors += fmt(L"Line %d: \"%s\" isn't a valid setting name.\n", n, k.c_str()); continue; }
        if (v.find(L"{POOL}") != wstr::npos) { int p = pool_mb(); if (!p) continue; v = replace_all(v, L"{POOL}", fmt(L"%d", p)); }
        if (v.find(L"{CAP}") != wstr::npos) v = replace_all(v, L"{CAP}", fmt(L"%d", std::max(30, refresh_rate() - 3)));
        bool known = false;
        if (g.unreal()) {
            static const wchar_t* files[] = { L"Engine", L"Game", L"Input", L"DeviceProfiles", L"Scalability" };
            for (auto f : files) if (ieq(f, file)) { file = f; known = true; }
            if (!known) { ok = false; if (errors) *errors += fmt(L"Line %d: Surreal writes Engine, Game, Input and Scalability files, not \"%s\".\n", n, file.c_str()); continue; }
        } else {
            std::vector<const wchar_t*> files = { L"Args" };
            if (g.engine == E_UNITY) files.push_back(L"Boot");
            if (g.engine == E_FROSTBITE) { files.push_back(L"UserCfg"); files.push_back(L"Ishimura"); }
            for (auto f : files) if (ieq(f, file)) { file = f; known = true; }
            if (!known) { ok = false; if (errors) *errors += fmt(L"Line %d: \"%s\" isn't a file Surreal writes for this game.\n", n, file.c_str()); continue; }
            if (ieq(file, L"Ishimura") && sec.empty()) { ok = false; if (errors) *errors += fmt(L"Line %d: name the section, for example [Ishimura:Fix]Suballocate=0.\n", n); continue; }
        }
        Entry en;
        en.file = file; en.section = sec; en.key = k; en.value = v; en.tweak = tweak;
        en.cvar = g.unreal() && ieq(file, L"Engine") && (ieq(sec, L"SystemSettings") || ieq(sec, L"ConsoleVariables")) && k.find(L'.') != wstr::npos;
        en.startup = startup || !en.cvar;
        out.push_back(en);
    }
    return ok;
}
std::vector<Entry> build_entries(const Game& g, const Selection& s, const Caps& c, wstr* errors) {
    std::vector<Entry> all;
    bool hw = hw_lumen_active(s, g, c);
    for (int i = 0; i < TWEAK_COUNT; ++i) {
        const Tweak& t = TWEAKS[i];
        if ((t.needs & N_HWRT_LUMEN) && !hw) continue;
        int ch = effective_choice(t, s, g, c);
        if (ch <= 0 || !t.ch[ch].lines) continue;
        parse_lines(t.ch[ch].lines, g, t.id, all, nullptr);
    }
    if (!s.custom.empty()) parse_lines(s.custom, g, "custom", all, errors);
    // Later lines win (Advanced lines beat the catalog), as they would in the ini.
    std::vector<Entry> out;
    for (auto& e : all) {
        bool replaced = false;
        for (auto& o : out)
            if (ieq(o.file, e.file) && ieq(o.section, e.section) && ieq(o.key, e.key) && e.key[0] != L'+' && e.key[0] != L'!') { o = e; replaced = true; break; }
        if (!replaced) out.push_back(e);
    }
    return out;
}
str entries_signature(const Game& g, const Selection& s, const std::vector<Entry>& e) {
    str all = fmta("v1|%d|%d|%d|", s.live ? 1 : 0, s.lock_file ? 1 : 0, s.device_profile ? 1 : 0) + narrow(s.console ? L"c" : L"");
    for (auto& x : e) all += narrow(x.file + L"|" + x.section + L"|" + x.key + L"=" + x.value + L"\n");
    (void)g;
    return sha256_bytes(all).substr(0, 24);
}

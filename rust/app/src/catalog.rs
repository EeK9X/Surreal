//! The settings Surreal can change, presets, per-game choices and what a game can do. Port of src/catalog.cpp.
//!
//! Every line is a real engine setting, checked against Epic's console variable reference and the engine source.
//! Line syntax (also accepted in Advanced):
//!
//! ```text
//! r.Name=1                    Engine.ini [SystemSettings]; the in-game check sets it at console priority and reads it back
//! ^r.Name=1                   read only at startup: written to the ini, the in-game check only verifies it
//! [File:Section]Key=Value     another file (Engine, Game, Input) or section
//! {500-}r.Name=1  {-427}...   version guard (major*100+minor, inclusive)
//! {POOL}  {CAP}               texture pool for this PC's graphics card in MB; 3 under the screen's refresh rate
//! ```
use std::collections::HashMap;
use std::fmt::Write;

use crate::base::*;
use crate::engines;
use crate::tools;
use crate::types::*;

const OWN: Choice = on("Game's own", "");
const fn on(label: &'static str, lines: &'static str) -> Choice {
    Choice { label, lines }
}
/// What most rows have in common.
const ANY: Tweak = Tweak {
    id: "",
    cat: Cat::Stutter,
    group: "",
    title: "",
    desc: "",
    min_ver: 0,
    max_ver: 9999,
    needs: 0,
    flags: 0,
    pre: [0, 0, 0],
    choices: &[],
    only: "",
    engine: Engine::Unreal,
};

#[rustfmt::skip]
pub static TWEAKS: &[Tweak] = &[
    // ---- Fixes for one game (shown only for that game, first in their tab)
    Tweak { id: "jedi_interp", cat: Cat::Stutter, group: "Fixes for this game", title: "Camera and animation stutter",
        desc: "Turns on hidden interpolated rendering that Digital Foundry found. Stops camera and animation jitter when the processor is the limit, and raises frame rates by up to a fifth.",
        needs: need::VRAM12, flags: flag::LIVE | flag::LAG, pre: [1, 1, 1], // Not project:SwGame, which Jedi: Fallen Order uses too.
        only: "steam:1774580|exe:JediSurvivor.exe",
        choices: &[OWN, on("On", "respawn.InterpolatedRendering=1")], ..ANY },

    // ---- Stutter
    Tweak { id: "pipelinecache", cat: Cat::Stutter, group: "Shader compilation", title: "Shader pipeline cache",
        desc: "Uses the shader list the game ships with, so shaders are prepared during loading instead of mid-game.",
        min_ver: 420, pre: [1, 1, 1],
        choices: &[OWN, on("On", "r.ShaderPipelineCache.Enabled=1")], ..ANY },
    Tweak { id: "psoprecache", cat: Cat::Stutter, group: "Shader compilation", title: "Shader preparation while loading",
        desc: "Prepares the shaders each object needs as it loads and waits for them before drawing it, instead of compiling on first sight.",
        min_ver: 501, pre: [1, 1, 1],
        choices: &[OWN, on("On", "r.PSOPrecaching=1\n{502-}r.PSOPrecache.ProxyCreationWhenPSOReady=1")], ..ANY },
    Tweak { id: "psodisk", cat: Cat::Stutter, group: "Shader compilation", title: "Keep compiled shaders between sessions",
        desc: "Saves prepared shaders to disk so the next start loads them instead of compiling them again. DirectX 12 games only.",
        min_ver: 415, pre: [0, 1, 1],
        choices: &[OWN, on("On", "^D3D12.PSO.DiskCache=1\n^D3D12.PSO.DriverOptimizedDiskCache=1")], ..ANY },
    Tweak { id: "shadersonload", cat: Cat::Stutter, group: "Shader compilation", title: "Create shaders while loading",
        desc: "Creates shaders when a level loads instead of when they're first drawn. Less hitching, a little more memory.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("On", "^r.CreateShadersOnLoad=1")], ..ANY },
    Tweak { id: "rtbudget", cat: Cat::Stutter, group: "Ray tracing", title: "Spread ray-tracing work over several frames",
        desc: "Builds ray tracing for new areas over several frames instead of one, a common cause of hitches. From the 21 Sacraments Patch for Silent Hill 2. New objects may show reflections a moment late.",
        min_ver: 500, needs: need::RT, pre: [1, 1, 1],
        choices: &[OWN, on("On", "r.RayTracing.Geometry.MaxBuiltPrimitivesPerFrame=50000")], ..ANY },
    Tweak { id: "asyncload", cat: Cat::Stutter, group: "Streaming and memory", title: "Background loading thread",
        desc: "Loads level data on its own thread, so moving through the world hitches less. Unreal Engine 5 always does this.",
        min_ver: 400, max_ver: 427, pre: [1, 1, 1],
        choices: &[OWN, on("On", "[Engine:/Script/Engine.StreamingSettings]s.AsyncLoadingThreadEnabled=True")], ..ANY },
    Tweak { id: "loadbudget", cat: Cat::Stutter, group: "Streaming and memory", title: "Loading time per frame",
        desc: "Caps how long each frame spends finishing loaded objects. Smaller steps mean fewer hitches while streaming.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN,
            on("Smoother", "[Engine:/Script/Engine.StreamingSettings]s.AsyncLoadingTimeLimit=3\n[Engine:/Script/Engine.StreamingSettings]s.PriorityAsyncLoadingExtraTime=10"),
        ], ..ANY },
    Tweak { id: "gc", cat: Cat::Stutter, group: "Streaming and memory", title: "Memory clean-up timing",
        desc: "Cleans up unused objects less often and skips the forced clean-up after each streamed area, a common cause of traversal hitches.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("Less often", "gc.TimeBetweenPurgingPendingKillObjects=90\ns.ForceGCAfterLevelStreamedOut=0")], ..ANY },
    Tweak { id: "residency", cat: Cat::Stutter, group: "Streaming and memory", title: "Graphics memory swapping",
        desc: "Stops the engine moving graphics memory on and off the card while you play, which causes hitches. From the Ishimura Patch for Dead Space. Can crash a game that runs out of graphics memory.",
        min_ver: 422, needs: need::DX12 | need::VRAM16, flags: flag::EXPERIMENTAL,
        choices: &[OWN, on("Off", "^D3D12.ResidencyManagement=0")], ..ANY },
    Tweak { id: "pool", cat: Cat::Stutter, group: "Streaming and memory", title: "Texture memory",
        desc: "Sizes the texture pool for your graphics card, so textures don't stall or blur while streaming.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("Match my graphics card", "r.Streaming.PoolSize={POOL}\nr.Streaming.LimitPoolSizeToVRAM=1")], ..ANY },

    // ---- Clarity
    Tweak { id: "ca", cat: Cat::Clarity, group: "Lens effects", title: "Chromatic aberration",
        desc: "The red and blue color fringing toward the edges of the screen.",
        min_ver: 400, pre: [1, 1, 1],
        choices: &[OWN, on("Off", "r.SceneColorFringeQuality=0\nr.SceneColorFringe.Max=0")], ..ANY },
    Tweak { id: "vignette", cat: Cat::Clarity, group: "Lens effects", title: "Vignette and film grain",
        desc: "Darkened screen corners and the noise pattern laid over the image.",
        min_ver: 400, pre: [2, 2, 2],
        choices: &[OWN, on("No film grain", "r.Tonemapper.Quality=3\nr.FilmGrain=0"), on("Neither", "r.Tonemapper.Quality=1\nr.FilmGrain=0")], ..ANY },
    Tweak { id: "flares", cat: Cat::Clarity, group: "Lens effects", title: "Lens flares",
        desc: "Flares and streaks from bright lights.",
        min_ver: 400,
        choices: &[OWN, on("Off", "r.LensFlareQuality=0")], ..ANY },
    Tweak { id: "bloom", cat: Cat::Clarity, group: "Lens effects", title: "Bloom",
        desc: "The glow that spreads around bright lights and skies.",
        min_ver: 400,
        choices: &[OWN, on("Off", "r.BloomQuality=0")], ..ANY },
    Tweak { id: "dof", cat: Cat::Clarity, group: "Lens effects", title: "Depth of field",
        desc: "Background blur. Turning it off also removes it from cutscenes.",
        min_ver: 400,
        choices: &[OWN, on("Off", "r.DepthOfFieldQuality=0")], ..ANY },
    Tweak { id: "mblur", cat: Cat::Clarity, group: "Motion", title: "Motion blur",
        desc: "Blur when the camera or objects move.",
        min_ver: 400, pre: [0, 2, 2],
        choices: &[OWN, on("Reduced", "r.MotionBlur.Amount=0.25\nr.MotionBlur.Max=2"), on("Off", "r.MotionBlurQuality=0")], ..ANY },
    Tweak { id: "animrate", cat: Cat::Clarity, group: "Motion", title: "Animation at a distance",
        desc: "Animates distant characters at the full frame rate instead of skipping updates, which looks choppy.",
        min_ver: 400, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("Full rate", "a.URO.Enable=0")], ..ANY },
    Tweak { id: "sharpen", cat: Cat::Clarity, group: "Sharpness", title: "Sharpening",
        desc: "Restores detail softened by temporal anti-aliasing and upscalers.",
        min_ver: 400, pre: [0, 1, 2],
        choices: &[OWN, on("Light", "r.Tonemapper.Sharpen=0.5"), on("Medium", "r.Tonemapper.Sharpen=1"), on("Strong", "r.Tonemapper.Sharpen=1.5")], ..ANY },
    Tweak { id: "upscalersharp", cat: Cat::Clarity, group: "Sharpness", title: "Upscaler's own sharpening",
        desc: "Turns off DLSS and FSR sharpening, which halos edges. Use the sharpening above instead.",
        min_ver: 400, flags: flag::MENU, pre: [0, 1, 1],
        choices: &[OWN, on("Off", "r.NGX.DLSS.Sharpness=0\nr.FidelityFX.FSR2.Sharpness=0\nr.FidelityFX.FSR3.Sharpness=0\nr.FidelityFX.FSR.RCAS.Sharpness=0")], ..ANY },
    Tweak { id: "tsrhistory", cat: Cat::Clarity, group: "Sharpness", title: "Temporal upscaler detail",
        desc: "Keeps Unreal's own upscaler (TSR) history at double resolution, so fine detail stays sharp in motion.",
        min_ver: 500, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("Sharper", "r.TSR.History.ScreenPercentage=200")], ..ANY },

    // ---- Quality
    Tweak { id: "shadowres", cat: Cat::Quality, group: "Shadows", title: "Shadow detail",
        desc: "Sharper shadow edges, close up and far away.",
        min_ver: 400, flags: flag::COSTLY, pre: [0, 1, 2],
        choices: &[OWN,
            on("High", "r.Shadow.MaxResolution=4096\nr.Shadow.MaxCSMResolution=4096\n{500-}r.Shadow.Virtual.ResolutionLodBiasDirectional=-1.5\n{500-}r.Shadow.Virtual.ResolutionLodBiasLocal=-0.5"),
            on("Highest", "r.Shadow.MaxResolution=4096\nr.Shadow.MaxCSMResolution=4096\nr.Shadow.RadiusThreshold=0.01\n{500-}r.Shadow.Virtual.ResolutionLodBiasDirectional=-2\n{500-}r.Shadow.Virtual.ResolutionLodBiasLocal=-1"),
        ], ..ANY },
    Tweak { id: "shadowdist", cat: Cat::Quality, group: "Shadows", title: "Shadow distance",
        desc: "Draws shadows further from the camera.",
        min_ver: 400, flags: flag::COSTLY, pre: [0, 1, 2],
        choices: &[OWN, on("Further", "r.Shadow.DistanceScale=1.5"), on("Furthest", "r.Shadow.DistanceScale=2")], ..ANY },
    Tweak { id: "viewdist", cat: Cat::Quality, group: "Distance and detail", title: "View distance",
        desc: "Draws objects further away before they fade out.",
        min_ver: 400, pre: [0, 1, 2],
        choices: &[OWN, on("Further", "r.ViewDistanceScale=1.5"), on("Furthest", "r.ViewDistanceScale=3")], ..ANY },
    Tweak { id: "lod", cat: Cat::Quality, group: "Distance and detail", title: "Model detail at a distance",
        desc: "Keeps full-detail models and foliage further away, so less visible pop-in.",
        min_ver: 400, flags: flag::COSTLY, pre: [0, 1, 2],
        choices: &[OWN,
            on("Higher", "r.StaticMeshLODDistanceScale=0.5\nfoliage.LODDistanceScale=2"),
            on("Highest", "r.StaticMeshLODDistanceScale=0.25\nfoliage.LODDistanceScale=3"),
        ], ..ANY },
    Tweak { id: "lights", cat: Cat::Quality, group: "Distance and detail", title: "Light draw distance",
        desc: "Keeps small lights on further away instead of fading them out.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("Further", "r.LightMaxDrawDistanceScale=2")], ..ANY },
    Tweak { id: "detailmode", cat: Cat::Quality, group: "Distance and detail", title: "Scene detail",
        desc: "Shows the extra props and effects that are meant only for the highest settings.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("Highest", "{-503}r.DetailMode=2\n{504-}r.DetailMode=3")], ..ANY },
    Tweak { id: "aniso", cat: Cat::Quality, group: "Distance and detail", title: "Texture filtering",
        desc: "Sharp textures on surfaces seen at an angle, such as floors and roads.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("16x", "r.MaxAnisotropy=16")], ..ANY },
    Tweak { id: "ssr", cat: Cat::Quality, group: "Effects", title: "Screen-space reflections",
        desc: "Highest-quality reflections on wet and glossy surfaces, where the game uses them.",
        min_ver: 400, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("Highest", "r.SSR.Quality=4")], ..ANY },
    Tweak { id: "fog", cat: Cat::Quality, group: "Effects", title: "Volumetric fog detail",
        desc: "Smoother light shafts and fog with less flicker.",
        min_ver: 410, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("Higher", "r.VolumetricFog.GridPixelSize=4")], ..ANY },
    Tweak { id: "cinematic", cat: Cat::Quality, group: "Effects", title: "Above the game's highest preset",
        desc: "Unreal's Cinematic level for shadows, effects, foliage, textures and post-processing. Replaces those menu settings.",
        min_ver: 400, flags: flag::COSTLY | flag::MENU, pre: [0, 0, 1],
        choices: &[OWN,
            on("Cinematic", "sg.ShadowQuality=4\nsg.PostProcessQuality=4\nsg.TextureQuality=4\nsg.EffectsQuality=4\nsg.FoliageQuality=4\n{426-}sg.ShadingQuality=4"),
        ], ..ANY },

    // ---- Lighting (upgrades what the game ships with; gated by its capabilities)
    Tweak { id: "hwlumen", cat: Cat::Lighting, group: "Lighting engine", title: "Ray-traced lighting",
        desc: "Switches the lighting from its software approximation to hardware ray tracing: sharper reflections, more accurate bounce light, and often faster on RTX and RX 7000 cards.",
        min_ver: 500, needs: need::RT | need::LUMEN, flags: flag::COSTLY, pre: [0, 1, 1],
        choices: &[OWN, on("On", "r.Lumen.HardwareRayTracing=1")], ..ANY },
    Tweak { id: "hitlighting", cat: Cat::Lighting, group: "Lighting engine", title: "Reflection quality",
        desc: "Reflections show the real materials of what they reflect, so mirrors and water look like mirrors.",
        min_ver: 500, needs: need::HWRT_LUMEN, flags: flag::COSTLY, pre: [0, 0, 2],
        choices: &[OWN,
            on("Standard", "r.Lumen.HardwareRayTracing.LightingMode=0\n{-503}r.Lumen.Reflections.HardwareRayTracing.LightingMode=0"),
            on("Best (mirror-like)", "r.Lumen.HardwareRayTracing.LightingMode=2\n{-503}r.Lumen.Reflections.HardwareRayTracing.LightingMode=2"),
        ], ..ANY },
    Tweak { id: "farfield", cat: Cat::Lighting, group: "Lighting engine", title: "Distant lighting",
        desc: "Traces lighting and reflections against far-away scenery too, so distant areas stop going flat.",
        min_ver: 501, needs: need::HWRT_LUMEN, pre: [0, 1, 1],
        choices: &[OWN, on("On", "r.LumenScene.FarField=1")], ..ANY },
    Tweak { id: "lumenquality", cat: Cat::Lighting, group: "Lighting engine", title: "Lighting quality",
        desc: "Global illumination and reflection quality. Epic is the game's highest menu level; Cinematic goes past it.",
        min_ver: 500, needs: need::LUMEN, flags: flag::COSTLY | flag::MENU, pre: [0, 1, 2],
        choices: &[OWN, on("Epic", "sg.GlobalIlluminationQuality=3\nsg.ReflectionQuality=3"), on("Cinematic", "sg.GlobalIlluminationQuality=4\nsg.ReflectionQuality=4")], ..ANY },
    Tweak { id: "translucent", cat: Cat::Lighting, group: "Lighting engine", title: "Reflections on glass and water",
        desc: "Gives see-through surfaces full reflections instead of blurry ones.",
        min_ver: 502, needs: need::LUMEN, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("On", "r.Lumen.TranslucencyReflections.FrontLayer.Allow=1\nr.Lumen.TranslucencyReflections.FrontLayer.EnableForProject=1")], ..ANY },
    Tweak { id: "dlssrr", cat: Cat::Lighting, group: "Noise clean-up", title: "DLSS Ray Reconstruction",
        desc: "Hands the clean-up of ray-traced lighting to DLSS Ray Reconstruction, which this game ships but leaves off. Sharper, steadier reflections and shadows than the engine's own.",
        needs: need::DLSS_RR, flags: flag::EXPERIMENTAL | flag::DLSS,
        choices: &[OWN,
            on("On", "r.NGX.DLSS.DenoiserMode=1\nr.Shadow.Denoiser=0\n{500-}r.Lumen.Reflections.Temporal=0\n{500-}r.Lumen.Reflections.BilateralFilter=0\n{500-}r.Lumen.Reflections.ScreenSpaceReconstruction=0"),
        ], ..ANY },
    Tweak { id: "addlumen", cat: Cat::Lighting, group: "Lighting engine", title: "Add modern lighting to this game",
        desc: "Turns on Unreal's modern lighting (Lumen) in a game that shipped without it. Works best with ray tracing built in; without it, results depend on how the game was built. Check how it looks.",
        min_ver: 500, needs: need::NO_LUMEN, flags: flag::COSTLY | flag::EXPERIMENTAL | flag::RISKY,
        choices: &[OWN, on("On", "r.DynamicGlobalIlluminationMethod=1\nr.ReflectionMethod=1")], ..ANY },
    Tweak { id: "rtreflections", cat: Cat::Lighting, group: "Ray tracing", title: "Ray-traced reflections",
        desc: "Real reflections on every surface, instead of screen-space ones that vanish at the screen edge.",
        min_ver: 422, max_ver: 427, needs: need::RT, flags: flag::COSTLY, pre: [0, 1, 1],
        choices: &[OWN, on("On", "r.RayTracing.Reflections=1")], ..ANY },
    Tweak { id: "rtshadows", cat: Cat::Lighting, group: "Ray tracing", title: "Ray-traced shadows",
        desc: "Shadows that soften with distance from the object, like real ones.",
        min_ver: 422, max_ver: 427, needs: need::RT, flags: flag::COSTLY, pre: [0, 1, 1],
        choices: &[OWN, on("On", "r.RayTracing.Shadows=1")], ..ANY },
    Tweak { id: "rtao", cat: Cat::Lighting, group: "Ray tracing", title: "Ray-traced ambient occlusion",
        desc: "Accurate contact shadows in corners and under objects.",
        min_ver: 422, max_ver: 427, needs: need::RT, flags: flag::COSTLY, pre: [0, 1, 1],
        choices: &[OWN, on("On", "r.RayTracing.AmbientOcclusion=1")], ..ANY },
    Tweak { id: "rtgi", cat: Cat::Lighting, group: "Ray tracing", title: "Ray-traced global illumination",
        desc: "Light bounces off surfaces and colors the scene around them.",
        min_ver: 422, max_ver: 427, needs: need::RT, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("On", "r.RayTracing.GlobalIllumination=1")], ..ANY },
    Tweak { id: "rttranslucency", cat: Cat::Lighting, group: "Ray tracing", title: "Ray-traced glass",
        desc: "Correct refraction and reflections through glass and water.",
        min_ver: 422, max_ver: 427, needs: need::RT, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("On", "r.RayTracing.Translucency=1")], ..ANY },
    Tweak { id: "nanitert", cat: Cat::Lighting, group: "Geometry and shadows", title: "Ray tracing at full detail",
        desc: "Ray traces against the full-detail models instead of simplified stand-ins, so shadows and reflections match the geometry.",
        min_ver: 504, needs: need::RT | need::NANITE, flags: flag::COSTLY | flag::EXPERIMENTAL,
        choices: &[OWN, on("On", "r.RayTracing.Nanite.Mode=1")], ..ANY },
    Tweak { id: "nanitedetail", cat: Cat::Lighting, group: "Geometry and shadows", title: "Geometry detail",
        desc: "Draws the game's high-detail models with twice the triangle density.",
        min_ver: 500, needs: need::NANITE, flags: flag::COSTLY, pre: [0, 0, 1],
        choices: &[OWN, on("Higher", "r.Nanite.MaxPixelsPerEdge=0.5")], ..ANY },
    Tweak { id: "vsm", cat: Cat::Lighting, group: "Geometry and shadows", title: "Virtual shadow maps",
        desc: "Switches the game to Unreal Engine 5's high-detail shadow system. Check how it looks: some games weren't set up for it.",
        min_ver: 500, flags: flag::COSTLY | flag::EXPERIMENTAL,
        choices: &[OWN, on("On", "r.Shadow.Virtual.Enable=1")], ..ANY },

    // ---- Input lag and fixes
    Tweak { id: "framequeue", cat: Cat::Input, group: "Latency", title: "Frames queued ahead",
        desc: "Fewer frames waiting for the screen means the game reacts sooner to your input.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN, on("Fewer", "^RHI.MaximumFrameLatency=1"), on("Fewest", "^RHI.MaximumFrameLatency=1\nr.OneFrameThreadLag=0\n{426-}r.GTSyncType=1")], ..ANY },
    Tweak { id: "tearing", cat: Cat::Input, group: "Latency", title: "Variable refresh rate in borderless",
        desc: "Lets G-Sync, FreeSync and uncapped frame rates work in borderless windowed mode.",
        min_ver: 420, pre: [1, 1, 1],
        choices: &[OWN, on("On", "^r.D3D12.UseAllowTearing=1\n^r.D3D11.UseAllowTearing=1")], ..ANY },
    Tweak { id: "mouse", cat: Cat::Input, group: "Latency", title: "Mouse smoothing and acceleration",
        desc: "Raw mouse movement: the camera turns exactly as far as you move.",
        min_ver: 400, pre: [1, 1, 1],
        choices: &[OWN, on("Off", "[Input:/Script/Engine.InputSettings]bEnableMouseSmoothing=False\n[Input:/Script/Engine.InputSettings]bViewAccelerationEnabled=False")], ..ANY },
    Tweak { id: "fpscap", cat: Cat::Input, group: "Startup and display", title: "Frame-rate cap",
        desc: "Removes the engine's frame-rate cap and smoothing. Some games tie physics or animation to it.",
        min_ver: 400, flags: flag::RISKY,
        choices: &[OWN, on("Uncapped", "t.MaxFPS=0\n[Engine:/Script/Engine.Engine]bSmoothFrameRate=False\n[Engine:/Script/Engine.Engine]bUseFixedFrameRate=False")], ..ANY },
    Tweak { id: "intros", cat: Cat::Input, group: "Startup and display", title: "Intro videos",
        desc: "Skips the logo videos at startup.",
        min_ver: 400, pre: [0, 1, 1],
        choices: &[OWN,
            on("Skip", "[Game:/Script/MoviePlayer.MoviePlayerSettings]bWaitForMoviesToComplete=False\n[Game:/Script/MoviePlayer.MoviePlayerSettings]bMoviesAreSkippable=True\n[Game:/Script/MoviePlayer.MoviePlayerSettings]!StartupMovies=ClearArray"),
        ], ..ANY },
    Tweak { id: "ultrawide", cat: Cat::Input, group: "Startup and display", title: "Ultrawide field of view",
        desc: "Widens the view on ultrawide screens instead of cutting off the top and bottom.",
        min_ver: 400, flags: flag::ULTRAWIDE, pre: [1, 1, 1],
        choices: &[OWN, on("Widen", "[Engine:/Script/Engine.LocalPlayer]AspectRatioAxisConstraint=AspectRatio_MaintainYFOV")], ..ANY },

    // ---- Unity (boot.config in <Game>_Data, and the player's documented launch options)
    Tweak { id: "u_gfxjobs", cat: Cat::Stutter, group: "Processor load", title: "Use more processor cores for drawing",
        desc: "Spreads the game's drawing work over more processor cores (Unity's graphics jobs). Can reduce stutter when the processor is the limit. Some games crash or hold their frame rate down with it: turn it off if the game won't start.",
        min_ver: 504, max_ver: 999999, flags: flag::EXPERIMENTAL, engine: Engine::Unity,
        choices: &[OWN, on("On", "[Boot]gfx-enable-gfx-jobs=1\n[Boot]gfx-enable-native-gfx-jobs=1")], ..ANY },
    Tweak { id: "u_api", cat: Cat::Stutter, group: "Graphics mode", title: "Graphics mode",
        desc: "Which graphics API the game starts with. The game's own is safest. DirectX 11 is often the smoothest in Unity games; DirectX 12 and Vulkan can help when the processor is the limit. A game that doesn't include the one you pick starts with its usual one.",
        max_ver: 999999, flags: flag::ARGS, engine: Engine::Unity,
        choices: &[OWN, on("DirectX 11", "[Args]-force-d3d11"), on("DirectX 12", "[Args]-force-d3d12"), on("Vulkan", "[Args]-force-vulkan")], ..ANY },
    Tweak { id: "u_window", cat: Cat::Input, group: "Display", title: "Fullscreen mode",
        desc: "Exclusive fullscreen gives the game the screen to itself: usually the least input lag, and G-Sync or FreeSync work in older games. Borderless makes switching windows with Alt+Tab instant. Unity games remember the mode they last used: to go back, choose Game's own here and change it in the game's own display menu.",
        min_ver: 201801, max_ver: 999999, flags: flag::ARGS, engine: Engine::Unity,
        choices: &[OWN,
            on("Exclusive", "[Args]-screen-fullscreen 1\n[Args]-window-mode exclusive"),
            on("Borderless", "[Args]-screen-fullscreen 1\n[Args]-window-mode borderless"),
        ], ..ANY },
    Tweak { id: "u_monitor", cat: Cat::Input, group: "Display", title: "Open on screen",
        desc: "For games that open on the wrong screen. Numbers usually follow Windows' display order (Settings > System > Display > Identify). The game may remember the screen afterwards.",
        max_ver: 999999, flags: flag::ARGS, engine: Engine::Unity,
        choices: &[OWN, on("1", "[Args]-monitor 1"), on("2", "[Args]-monitor 2"), on("3", "[Args]-monitor 3")], ..ANY },

    // ---- Frostbite (user.cfg next to the game; Dead Space: Ishimura Patch's own file)
    Tweak { id: "is_suballoc", cat: Cat::Stutter, group: "Ishimura Patch", title: "Memory packing",
        desc: "Ishimura Patch's main fix: it packs small graphics memory requests together so the game stops hitching as it streams new areas. Turning it off keeps the patch's other fixes.",
        needs: need::ISHIMURA, only: "exe:Dead Space.exe", engine: Engine::Frostbite,
        choices: &[OWN, on("Off", "[Ishimura:Fix]Suballocate=0")], ..ANY },
    Tweak { id: "is_cap", cat: Cat::Stutter, group: "Ishimura Patch", title: "Frame-rate cap",
        desc: "Ishimura Patch's own cap. An even cap feels smoother than a higher but uneven frame rate; Below refresh is 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.",
        needs: need::ISHIMURA, pre: [1, 1, 1], only: "exe:Dead Space.exe", engine: Engine::Frostbite,
        choices: &[OWN, on("Below refresh", "[Ishimura:FrameRate]MaxFps={CAP}"), on("60", "[Ishimura:FrameRate]MaxFps=60"), on("120", "[Ishimura:FrameRate]MaxFps=120")], ..ANY },
    Tweak { id: "fb_ahead", cat: Cat::Stutter, group: "Frame pacing", title: "Frames prepared ahead",
        desc: "How many frames the processor prepares before the graphics card shows them. 3 evens out stutter, the fix Dead Space players set in NVIDIA's settings, so presets use it there; 1 gives the least input lag.",
        flags: flag::LAG, pre: [3, 3, 3], engine: Engine::Frostbite,
        choices: &[OWN,
            on("1", "[UserCfg]RenderDevice.RenderAheadLimit=1"),
            on("2", "[UserCfg]RenderDevice.RenderAheadLimit=2"),
            on("3", "[UserCfg]RenderDevice.RenderAheadLimit=3"),
        ], ..ANY },
    Tweak { id: "fb_cap", cat: Cat::Stutter, group: "Frame pacing", title: "Frame-rate cap",
        desc: "An even cap feels smoother than a higher but uneven frame rate. Below refresh is 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.",
        needs: need::NO_ISHIMURA, pre: [1, 1, 1], engine: Engine::Frostbite,
        choices: &[OWN,
            on("Below refresh", "[UserCfg]GameTime.MaxVariableFps={CAP}"),
            on("60", "[UserCfg]GameTime.MaxVariableFps=60"),
            on("120", "[UserCfg]GameTime.MaxVariableFps=120"),
        ], ..ANY },
    Tweak { id: "fb_graph", cat: Cat::Stutter, group: "Testing", title: "Show frame-time graph",
        desc: "Shows Frostbite's own frame-rate counter and frame-time graph in a corner, so stutter spikes are easy to see. If it appears, the game reads Surreal's file.",
        engine: Engine::Frostbite,
        choices: &[OWN, on("On", "[UserCfg]PerfOverlay.DrawFps=1\n[UserCfg]PerfOverlay.DrawGraph=1")], ..ANY },
    Tweak { id: "fb_blur", cat: Cat::Clarity, group: "Blur", title: "Motion blur",
        desc: "Turns off the engine's motion blur, for a sharper picture when the camera moves.",
        pre: [1, 1, 1], engine: Engine::Frostbite,
        choices: &[OWN, on("Off", "[UserCfg]WorldRender.MotionBlurEnable=0")], ..ANY },
    Tweak { id: "fb_triple", cat: Cat::Input, group: "Latency", title: "Triple buffering",
        desc: "With V-Sync on, triple buffering adds a frame of input lag. Off lowers it; with V-Sync off this changes nothing.",
        engine: Engine::Frostbite,
        choices: &[OWN, on("Off", "[UserCfg]RenderDevice.TripleBufferingEnable=0")], ..ANY },
];

pub fn cat_name(c: Cat) -> &'static str {
    match c {
        Cat::Stutter => "Stutter",
        Cat::Clarity => "Clarity",
        Cat::Quality => "Quality",
        Cat::Lighting => "Lighting",
        Cat::Input => "Input lag",
    }
}
pub fn tweak(id: &str) -> Option<&'static Tweak> {
    TWEAKS.iter().find(|t| t.id == id)
}
pub fn tweak_for_game(t: &Tweak, g: &Game) -> bool {
    t.only.is_empty()
        || t.only.split('|').filter_map(|m| m.split_once(':')).any(|(kind, v)| match kind {
            "steam" => g.steam_appid == v,
            "project" => ieq(&g.project, v),
            "exe" => ieq(file_part(&g.exe), v),
            _ => false,
        })
}

// ---- what this PC and this game allow ----

/// What the catalog asks other parts about; tests answer themselves.
struct Pc {
    /// Graphics memory in MB, 0 if unknown.
    vram: u64,
    ultrawide: bool,
    refresh_rate: fn() -> i32,
    ray_reconstruction: fn(&Game) -> bool,
    ishimura_game: fn(&Game) -> bool,
    ishimura_installed: fn(&Game) -> bool,
}

impl Pc {
    fn this() -> Pc {
        Pc {
            vram: gpu().0,
            ultrawide: ultrawide_display(),
            refresh_rate: engines::refresh_rate,
            ray_reconstruction: |g| tools::nvidia_gpu() && tools::game_has_file(g, "nvngx_dlssd.dll"),
            ishimura_game: engines::ishimura_game,
            ishimura_installed: engines::ishimura_installed_cached,
        }
    }
    fn pool_mb(&self) -> i32 {
        match self.vram {
            15500.. => 6144,
            11500.. => 4096,
            9500.. => 3072,
            7500.. => 2048,
            5500.. => 1536,
            _ => 0,
        }
    }
    /// Cards with 8 to 12 GB, where Ishimura Patch's author reports crashes with memory packing on.
    fn no_suballocation(&self) -> bool {
        (7000..12800).contains(&self.vram)
    }

    fn available(&self, t: &Tweak, g: &Game, c: &Caps) -> Availability {
        let needs = |bits: u32| t.needs & bits != 0;
        let v = g.ev();
        if t.engine != g.engine
            || !tweak_for_game(t, g)
            || v != 0 && !(t.min_ver..=t.max_ver).contains(&v)
            || needs(need::VRAM16) && self.vram < 15500
            || needs(need::NO_LUMEN) && c.lumen_gi == Some(true)
            || t.id == "pool" && self.pool_mb() == 0
            || needs(need::DLSS_RR) && !(self.ray_reconstruction)(g)
            || needs(need::ISHIMURA) && !(self.ishimura_installed)(g)
        {
            return Availability { shown: false, usable: false, why: String::new() };
        }
        let no = |why: &str| Availability { shown: true, usable: false, why: why.into() };
        if t.flags & flag::ARGS != 0 {
            // Surreal can only pass start-up options through Steam or by starting the program itself.
            let options = || {
                let lines = t.choices.iter().flat_map(|c| c.lines.split('\n'));
                lines.filter_map(|l| l.strip_prefix("[Args]")).collect::<Vec<_>>().join(", ")
            };
            match g.store {
                Store::Xbox => {
                    return no("The Xbox app can't pass start-up options to games, so this can't be set.");
                }
                Store::Epic => {
                    return no(&format!(
                        "Epic games must start from the Epic Games Launcher. Set it there instead: Library, the game's three dots, Manage, Launch Options. Options: {}.",
                        options()
                    ));
                }
                Store::Ea => {
                    return no(&format!(
                        "EA app games must start from the EA app. Set it there instead: Library, the game's three dots, View properties, Advanced launch options. Options: {}.",
                        options()
                    ));
                }
                _ => {}
            }
        }
        if needs(need::NO_ISHIMURA) && (self.ishimura_game)(g) && (self.ishimura_installed)(g) {
            return no("Handled by Ishimura Patch's own cap above.");
        }
        let (rt, lumen) = (needs(need::RT | need::HWRT_LUMEN), needs(need::LUMEN | need::HWRT_LUMEN));
        if rt && c.rt == Some(false) {
            return no("This game shipped without ray tracing, so it can't be turned on from outside.");
        }
        if lumen && c.lumen_gi == Some(false) && c.lumen_refl == Some(false) {
            return no("This game doesn't use Lumen.");
        }
        if needs(need::NANITE) && c.nanite == Some(false) {
            return no("This game doesn't use Nanite.");
        }
        let unknown = rt && c.rt.is_none()
            || (lumen || needs(need::NO_LUMEN)) && c.lumen_gi.is_none()
            || needs(need::NANITE) && c.nanite.is_none();
        let why = if self.warns_vram(t) {
            "Your graphics card has less than 12 GB of memory. Digital Foundry found this makes stutter worse on such cards, so presets leave it off."
        } else if t.id == "is_suballoc" && self.no_suballocation() {
            "Off in presets on cards with 8 to 12 GB of graphics memory, like yours: the patch's author reports crashes with it on."
        } else if unknown {
            "Not checked yet. Turn on the in-game check (Verify) and start the game once to see if this game supports it. Until then it's applied and does nothing if unsupported."
        } else {
            ""
        };
        Availability { shown: true, usable: true, why: why.into() }
    }
    fn warns_vram(&self, t: &Tweak) -> bool {
        t.needs & need::VRAM12 != 0 && (1..11500).contains(&self.vram)
    }

    fn preset(&self, t: &Tweak, p: Profile, g: &Game, c: &Caps) -> usize {
        let column = match p {
            Profile::Game | Profile::Custom => return 0,
            Profile::Fixes => 0,
            Profile::Recommended => 1,
            Profile::Max => 2,
        };
        if !self.available(t, g, c).usable || t.flags & flag::ULTRAWIDE != 0 && !self.ultrawide || self.warns_vram(t) {
            return 0;
        }
        match t.id {
            "is_suballoc" => usize::from(self.no_suballocation()),
            // The 3-frame fix is known for Dead Space only.
            "fb_ahead" if !(self.ishimura_game)(g) => 0,
            _ => t.pre[column],
        }
    }
    fn effective(&self, t: &Tweak, s: &Selection, g: &Game, c: &Caps) -> usize {
        if !self.available(t, g, c).usable {
            return 0;
        }
        match s.pick.get(t.id) {
            Some(&n) if n < t.choices.len() => n,
            Some(_) => 0,
            None => self.preset(t, if s.profile == Profile::Custom { Profile::Recommended } else { s.profile }, g, c),
        }
    }
    fn hw_lumen(&self, s: &Selection, g: &Game, c: &Caps) -> bool {
        c.hw_lumen == Some(true) || tweak("hwlumen").is_some_and(|t| self.effective(t, s, g, c) > 0)
    }

    fn detect(&self, s: &Selection, g: &Game, c: &Caps) -> Profile {
        let now: Vec<usize> = TWEAKS.iter().map(|t| self.effective(t, s, g, c)).collect();
        let matches = |p| s.custom.is_empty() && TWEAKS.iter().zip(&now).all(|(t, &n)| n == self.preset(t, p, g, c));
        let order: &[Profile] = match (g.unreal(), s.profile) {
            // Other engines offer Game's own and Recommended only.
            (false, Profile::Game) => &[Profile::Game, Profile::Recommended],
            (false, _) => &[Profile::Recommended, Profile::Game],
            // The chosen one first: two presets can come down to the same choices.
            (true, Profile::Game) => &[Profile::Game, Profile::Recommended, Profile::Fixes, Profile::Max],
            (true, Profile::Fixes) => &[Profile::Fixes, Profile::Recommended, Profile::Game, Profile::Max],
            (true, Profile::Max) => &[Profile::Max, Profile::Recommended, Profile::Game, Profile::Fixes],
            (true, _) => &[Profile::Recommended, Profile::Game, Profile::Fixes, Profile::Max],
        };
        order.iter().copied().find(|&p| matches(p)).unwrap_or(Profile::Custom)
    }

    fn parse(&self, lines: &str, g: &Game, tweak: &str, out: &mut Vec<Entry>) -> String {
        let mut errors = String::new();
        // A line with only a [Section] switches the section for the lines after it (Advanced).
        let (mut cur_file, mut cur_sec) = match g.engine {
            Engine::Unreal => ("Engine", "SystemSettings"),
            Engine::Unity => ("Boot", ""),
            Engine::Frostbite => ("UserCfg", ""),
            Engine::Re | Engine::Other => ("Args", ""),
        };
        let files: &[&'static str] = match g.engine {
            Engine::Unreal => &["Engine", "Game", "Input", "DeviceProfiles", "Scalability"],
            Engine::Unity => &["Args", "Boot"],
            Engine::Frostbite => &["Args", "UserCfg", "Ishimura"],
            Engine::Re | Engine::Other => &["Args"],
        };
        for (i, raw) in lines.split('\n').enumerate() {
            let mut problem = |text: String| _ = writeln!(errors, "Line {}: {text}", i + 1);
            let mut l = trim(raw);
            if l.is_empty() || l.starts_with([';', '#']) || l.starts_with("//") {
                continue;
            }
            if let Some((guard, rest)) = l.strip_prefix('{').and_then(|x| x.split_once('}'))
                && let Some((lo, hi)) = guard.split_once('-')
            {
                let hi = if hi.is_empty() { i32::MAX } else { atoi(hi) };
                if g.ev() != 0 && !(atoi(lo)..=hi).contains(&g.ev()) {
                    continue;
                }
                l = trim(rest);
            }
            let startup = l.starts_with('^');
            if startup {
                l = trim(&l[1..]);
            }
            let (mut file, mut sec) = (cur_file, cur_sec);
            if let Some(x) = l.strip_prefix('[') {
                let Some((inside, rest)) = x.split_once(']') else {
                    problem("a [ without a closing ].".into());
                    continue;
                };
                // [File:Section] (File is a short name without slashes) or [Section]
                match inside.split_once(':') {
                    Some((f, s)) if !f.is_empty() && f.len() < 20 && !f.contains('/') => (file, sec) = (f, s),
                    _ if !g.unreal() && ["Boot", "UserCfg", "Args", "Ishimura"].iter().any(|f| ieq(f, inside)) => {
                        (file, sec) = (inside, "");
                    }
                    _ => sec = inside,
                }
                l = trim(rest);
                if l.is_empty() {
                    (cur_file, cur_sec) = (file, sec);
                    continue;
                }
            }
            // A launch flag on its own (-force-d3d11, -memorysetup-x=1)
            let flag_only = ieq(file, "Args") && l.starts_with('-') && !l.contains([' ', '\t']);
            // Or console style: "r.Name 1"
            let split = if flag_only { Some((l, "")) } else { l.split_once('=').or_else(|| l.split_once([' ', '\t'])) };
            let Some((k, v)) = split.map(|(k, v)| (trim(k), trim(v))) else {
                problem(format!("\"{l}\" has no value."));
                continue;
            };
            let name = |c: char| c.is_alphanumeric() || "._!+-@".contains(c);
            if !flag_only && (k.is_empty() || !k.chars().all(name)) {
                problem(format!("\"{k}\" isn't a valid setting name."));
                continue;
            }
            let mut value = v.to_string();
            if v.contains("{POOL}") {
                match self.pool_mb() {
                    0 => continue,
                    mb => value = value.replace("{POOL}", &mb.to_string()),
                }
            }
            if v.contains("{CAP}") {
                value = value.replace("{CAP}", &(self.refresh_rate)().saturating_sub(3).max(30).to_string());
            }
            let Some(file) = files.iter().copied().find(|f| ieq(f, file)) else {
                problem(if g.unreal() {
                    format!("Surreal writes Engine, Game, Input and Scalability files, not \"{file}\".")
                } else {
                    format!("\"{file}\" isn't a file Surreal writes for this game.")
                });
                continue;
            };
            if file == "Ishimura" && sec.is_empty() {
                problem("name the section, for example [Ishimura:Fix]Suballocate=0.".into());
                continue;
            }
            let cvar =
                file == "Engine" && (ieq(sec, "SystemSettings") || ieq(sec, "ConsoleVariables")) && k.contains('.');
            out.push(Entry {
                file: file.into(),
                section: sec.into(),
                key: k.into(),
                value,
                cvar,
                startup: startup || !cvar,
                tweak: tweak.into(),
            });
        }
        errors
    }

    fn entries(&self, g: &Game, s: &Selection, c: &Caps) -> (Vec<Entry>, String) {
        let mut all = Vec::new();
        let hw = self.hw_lumen(s, g, c);
        for t in TWEAKS.iter().filter(|t| hw || t.needs & need::HWRT_LUMEN == 0) {
            if let Some(ch) = t.choices.get(self.effective(t, s, g, c)) {
                self.parse(ch.lines, g, t.id, &mut all);
            }
        }
        let errors = self.parse(&s.custom, g, "custom", &mut all);
        // Later lines win (Advanced lines beat the catalog), as they would in the ini. Lines that add to a list all stay.
        let mut out: Vec<Entry> = Vec::new();
        let mut at = HashMap::new();
        for e in all {
            if e.key.starts_with(['+', '!']) {
                out.push(e);
                continue;
            }
            let i = *at.entry((lower(&e.file), lower(&e.section), lower(&e.key))).or_insert(out.len());
            match out.get_mut(i) {
                Some(old) => *old = e,
                None => out.push(e),
            }
        }
        (out, errors)
    }
}

pub fn tweak_available(t: &Tweak, g: &Game, c: &Caps) -> Availability {
    Pc::this().available(t, g, c)
}
pub fn effective_choice(t: &Tweak, s: &Selection, g: &Game, c: &Caps) -> usize {
    Pc::this().effective(t, s, g, c)
}
/// Custom when picks differ from every preset.
pub fn detect_profile(s: &Selection, g: &Game, c: &Caps) -> Profile {
    Pc::this().detect(s, g, c)
}
pub fn hw_lumen_active(s: &Selection, g: &Game, c: &Caps) -> bool {
    Pc::this().hw_lumen(s, g, c)
}
/// Any catalog entry for this engine is shown.
pub fn engine_has_tweaks(g: &Game) -> bool {
    Cat::ALL.iter().any(|&c| tab_count_for(g, c) > 0)
}
/// Visible catalog rows in a category.
pub fn tab_count_for(g: &Game, cat: Cat) -> usize {
    let (pc, none) = (Pc::this(), Caps::default());
    TWEAKS.iter().filter(|t| t.cat == cat && pc.available(t, g, &none).shown).count()
}
/// Adds to `out`. Returns the problems, one per line (empty: none).
pub fn parse_lines(lines: &str, g: &Game, tweak: &str, out: &mut Vec<Entry>) -> String {
    Pc::this().parse(lines, g, tweak, out)
}
/// The entries and the problems found in the Advanced lines.
pub fn build_entries(g: &Game, s: &Selection, c: &Caps) -> (Vec<Entry>, String) {
    Pc::this().entries(g, s, c)
}

// ---- per-game files: section and key names are those of the normal version, so its files can be read ----

pub fn load_selection(g: &Game) -> Selection {
    let i = Ini::load(&game_file(g, ".ini"));
    let yes = |key, default| i.yes("Selection", key, default);
    let custom = read_or_missing(&game_file(g, ".custom.txt"));
    Selection {
        unread: i.is_unreadable() || custom.is_err(),
        profile: i.get("Selection", "Profile").parse().map_or(Profile::default(), Profile::from_number),
        // A number that makes no sense is the game's own value.
        pick: i.pairs("Picks").into_iter().map(|(k, v)| (k, usize::try_from(atoi(&v)).unwrap_or(0))).collect(),
        custom: custom.ok().flatten().map_or(String::new(), |b| decode_text(&b).0),
        live: yes("Live", false),
        lock_file: yes("LockFile", true),
        device_profile: yes("DeviceProfile", true),
        console: yes("Console", false),
        launch_args: i.get("Selection", "LaunchArgs").into(),
    }
}
/// One write; keeps what other parts store in the same file. An error: not everything was saved.
pub fn save_selection(g: &Game, s: &Selection) -> Result<(), String> {
    if s.unread {
        return Err("Surreal couldn't read this game's saved choices, so it saves nothing over them.".into());
    }
    let mut i = Ini::load(&game_file(g, ".ini"));
    i.set("Selection", "Profile", Some(&(s.profile as i32).to_string()));
    i.set_yes("Selection", "Live", s.live);
    i.set_yes("Selection", "LockFile", s.lock_file);
    i.set_yes("Selection", "DeviceProfile", s.device_profile);
    i.set_yes("Selection", "Console", s.console);
    i.set("Selection", "LaunchArgs", Some(&s.launch_args));
    let picks: Vec<_> = s.pick.iter().map(|(k, v)| (k.clone(), v.to_string())).collect();
    i.set_section("Picks", &picks);
    let mut ok = i.save();
    let custom = game_file(g, ".custom.txt");
    ok &= if s.custom.is_empty() {
        delete_file(&custom)
    } else {
        write_file(&custom, &encode_text(&s.custom, Enc::Utf8Bom))
    };
    settings_changed();
    if ok {
        return Ok(());
    }
    log_line(&format!("Couldn't save the choices for {}", g.name));
    Err("Surreal couldn't save your choices. Is its folder read-only, or is another program using its files?".into())
}

/// Key in [Caps] and the field it holds.
fn caps_fields(c: &mut Caps) -> [(&'static str, &mut Option<bool>); 7] {
    [
        ("RayTracing", &mut c.rt),
        ("LumenGI", &mut c.lumen_gi),
        ("LumenReflections", &mut c.lumen_refl),
        ("HardwareLumen", &mut c.hw_lumen),
        ("Nanite", &mut c.nanite),
        ("VirtualShadows", &mut c.vsm),
        ("Readback", &mut c.readback),
    ]
}
pub fn load_caps(g: &Game) -> Caps {
    let i = Ini::load(&game_file(g, ".ini"));
    let mut c = Caps { source: i.get("Caps", "Source").into(), when: i.u64("Caps", "When"), ..Caps::default() };
    for (key, field) in caps_fields(&mut c) {
        *field = match i.get("Caps", key) {
            "1" => Some(true),
            "0" => Some(false),
            _ => None,
        };
    }
    if g.ue_major == 4 {
        // Unreal Engine 4 has no Lumen or Nanite.
        let no = Some(false);
        (c.lumen_gi, c.lumen_refl, c.hw_lumen, c.nanite, c.vsm) = (no, no, no, no, no);
    }
    c
}
pub fn save_caps(g: &Game, c: &Caps) {
    let mut i = Ini::load(&game_file(g, ".ini"));
    for (key, field) in caps_fields(&mut c.clone()) {
        i.set("Caps", key, field.map(|yes| if yes { "1" } else { "0" }));
    }
    i.set("Caps", "Source", (!c.source.is_empty()).then_some(&*c.source));
    i.set("Caps", "When", Some(&c.when.to_string()));
    i.save();
}

#[cfg(test)]
mod tests {
    use super::*;

    const PC: Pc = Pc {
        vram: 24564,
        ultrawide: false,
        refresh_rate: || 144,
        ray_reconstruction: |_| false,
        ishimura_game: |g| ieq(file_part(&g.exe), "Dead Space.exe"),
        ishimura_installed: |g| g.name == "patched",
    };
    fn unreal(ver: i32) -> Game {
        Game { id: "manual:1".into(), ue_major: ver / 100, ue_minor: ver % 100, ..Game::new() }
    }
    fn other(engine: Engine, eng_ver: i32) -> Game {
        Game { id: "manual:2".into(), engine, eng_ver, ..Game::new() }
    }
    fn with(profile: Profile, picks: &[(&str, usize)]) -> Selection {
        Selection { profile, pick: picks.iter().map(|p| (p.0.into(), p.1)).collect(), ..Selection::default() }
    }
    /// The entries as `--entries` prints them.
    fn texts(pc: &Pc, g: &Game, s: &Selection, c: &Caps) -> Vec<String> {
        let line = |e: &Entry| format!("{}|{}|{}={}|{}", e.file, e.section, e.key, e.value, e.tweak);
        pc.entries(g, s, c).0.iter().map(line).collect()
    }
    fn has(all: &[String], part: &str) -> bool {
        all.iter().any(|l| l.contains(part))
    }
    fn all_caps(yes: bool) -> Caps {
        let mut c = Caps::default();
        caps_fields(&mut c).into_iter().for_each(|f| *f.1 = Some(yes));
        c
    }

    #[test]
    fn every_row_is_sound() {
        assert_eq!(TWEAKS.len(), 63);
        for (i, t) in TWEAKS.iter().enumerate() {
            assert!(TWEAKS[..i].iter().all(|o| o.id != t.id), "{} is there twice", t.id);
            assert!(
                t.choices.len() > 1
                    && t.choices[0].lines.is_empty()
                    && t.choices[1..].iter().all(|c| !c.lines.is_empty())
            );
            assert!(t.pre.iter().all(|&p| p < t.choices.len()), "{}", t.id);
            // Every line can be read, in every version the row is for.
            for ver in [400, 420, 427, 500, 503, 505].into_iter().filter(|v| (t.min_ver..=t.max_ver).contains(v)) {
                let g = Game { engine: t.engine, eng_ver: ver, ..unreal(ver) };
                for c in &t.choices[1..] {
                    let mut out = Vec::new();
                    assert_eq!(PC.parse(c.lines, &g, t.id, &mut out), "", "{}", t.id);
                    assert!(!out.is_empty() && out.iter().all(|e| !e.value.contains('{')));
                }
            }
        }
        assert!(tweak("ca").is_some() && tweak("").is_none());
    }

    #[test]
    fn a_line_says_file_section_and_version() {
        let mut out = Vec::new();
        let lines = "; note\r\n// note\r\nr.A=1\r\n^r.B 2\r\n{-503}r.Old=1\r\n{504-}r.New=1\r\n{500-505}r.Mid = {POOL}\r\n\
            [ConsoleVariables]\r\nr.C=3\r\n[/script/engine.engine:x]Key=v=w\r\n[input:Sec]K=\r\nr.D=4";
        assert_eq!(PC.parse(lines, &unreal(504), "x", &mut out), "");
        let got: Vec<_> = out.iter().map(|e| (&*e.file, &*e.section, &*e.key, &*e.value, e.cvar, e.startup)).collect();
        assert_eq!(
            got,
            [
                ("Engine", "SystemSettings", "r.A", "1", true, false),
                ("Engine", "SystemSettings", "r.B", "2", true, true),
                ("Engine", "SystemSettings", "r.New", "1", true, false),
                ("Engine", "SystemSettings", "r.Mid", "6144", true, false),
                ("Engine", "ConsoleVariables", "r.C", "3", true, false),
                ("Engine", "/script/engine.engine:x", "Key", "v=w", false, true),
                ("Input", "Sec", "K", "", false, true),
                ("Engine", "ConsoleVariables", "r.D", "4", true, false),
            ]
        );
    }

    #[test]
    fn bad_lines_are_named_and_skipped() {
        let mut out = Vec::new();
        let errors = PC.parse(
            "bad\n[wrong\na b=1\n[Nope:X]a=1\n{500-}\n{x-é}^\n[é]é=1\n[]\n=1\n{-\n^[",
            &unreal(503),
            "x",
            &mut out,
        );
        assert_eq!(
            errors,
            "Line 1: \"bad\" has no value.\nLine 2: a [ without a closing ].\nLine 3: \"a b\" isn't a valid setting name.\n\
             Line 4: Surreal writes Engine, Game, Input and Scalability files, not \"Nope\".\nLine 5: \"\" has no value.\n\
             Line 9: \"\" isn't a valid setting name.\nLine 10: \"{-\" has no value.\nLine 11: a [ without a closing ].\n"
        );
        assert_eq!(out.len(), 1);
        let ds = other(Engine::Frostbite, 0);
        assert!(
            PC.parse("[Ishimura]Suballocate=0\n[Boot]a=1", &ds, "x", &mut out)
                .starts_with("Line 1: name the section, for")
        );
        assert_eq!(out.len(), 1);
    }

    #[test]
    fn own_lines_for_other_engines() {
        let g = other(Engine::Unity, 202203);
        let mut s = with(Profile::Recommended, &[("u_gfxjobs", 1), ("u_api", 2)]);
        s.custom =
            "job-worker-count=6\n[Args]-force-gfx-direct\n[args]-memorysetup-x=1\n[Engine:SystemSettings]r.X=1".into();
        let (all, (_, errors)) = (texts(&PC, &g, &s, &Caps::default()), PC.entries(&g, &s, &Caps::default()));
        for l in [
            "Boot||gfx-enable-gfx-jobs=1|u_gfxjobs",
            "Args||-force-d3d12=|u_api",
            "Boot||job-worker-count=6|custom",
            "Args||-force-gfx-direct=|custom",
            "Args||-memorysetup-x=1=|custom",
        ] {
            assert!(has(&all, l), "{l}");
        }
        assert_eq!(errors, "Line 4: \"Engine\" isn't a file Surreal writes for this game.\n");
        assert_eq!(PC.entries(&other(Engine::Other, 0), &s, &Caps::default()).0.len(), 3);
    }

    #[test]
    fn advanced_lines_win_over_the_catalog() {
        let mut s = with(Profile::Recommended, &[]);
        s.custom = "R.TONEMAPPER.sharpen=0.8\n[Game:X]+A=1\n[Game:X]+A=2\n".into();
        let all = texts(&PC, &unreal(503), &s, &Caps::default());
        assert!(has(&all, "R.TONEMAPPER.sharpen=0.8|custom") && !has(&all, "|sharpen"));
        assert!(has(&all, "+A=1") && has(&all, "+A=2"));
    }

    #[test]
    fn presets_follow_the_game_and_the_card() {
        let hb = unreal(503);
        let max = |pc: &Pc, c: &Caps| texts(pc, &hb, &with(Profile::Max, &[]), c);
        let all = max(&PC, &all_caps(true));
        for l in ["|rtbudget", "r.Lumen.HardwareRayTracing=1|hwlumen", "|hitlighting", "r.Streaming.PoolSize=6144"] {
            assert!(has(&all, l), "{l}");
        }
        for l in ["r.BloomQuality", "|ultrawide", "|residency", "|dlssrr", "|jedi_interp", "|addlumen", "|vsm"] {
            assert!(!has(&all, l), "{l}");
        }
        let all = max(&PC, &all_caps(false));
        assert!(!has(&all, "RayTracing") && !has(&all, "Lumen") && !has(&all, "Nanite"));
        assert!(has(&max(&Pc { ultrawide: true, ..PC }, &Caps::default()), "|ultrawide"));
        assert!(!has(&max(&Pc { vram: 0, ..PC }, &Caps::default()), "PoolSize"));

        let pick = with(Profile::Recommended, &[("residency", 1), ("dlssrr", 1)]);
        assert!(has(&texts(&PC, &hb, &pick, &Caps::default()), "D3D12.ResidencyManagement=0|residency"));
        assert!(!has(&texts(&Pc { vram: 8192, ..PC }, &hb, &pick, &Caps::default()), "|residency"));
        assert!(has(&texts(&Pc { ray_reconstruction: |_| true, ..PC }, &hb, &pick, &Caps::default()), "|dlssrr"));

        let jedi = Game { exe: "C:\\G\\jedisurvivor.exe".into(), ..unreal(426) };
        let small = Pc { vram: 8192, ..PC };
        let one = [("jedi_interp", 1)];
        assert!(has(&texts(&PC, &jedi, &with(Profile::Fixes, &[]), &Caps::default()), "|jedi_interp"));
        assert!(!has(&texts(&small, &jedi, &with(Profile::Fixes, &[]), &Caps::default()), "|jedi_interp"));
        assert!(has(&texts(&small, &jedi, &with(Profile::Fixes, &one), &Caps::default()), "|jedi_interp"));
    }

    #[test]
    fn dead_space_with_ishimura_patch() {
        let g =
            |name: &str| Game { exe: "D:\\Dead Space.exe".into(), name: name.into(), ..other(Engine::Frostbite, 0) };
        let rec = |pc: &Pc, g: &Game| texts(pc, g, &with(Profile::Recommended, &[]), &Caps::default());
        let all = rec(&Pc { vram: 10240, ..PC }, &g("patched"));
        assert!(
            has(&all, "Ishimura|Fix|Suballocate=0|is_suballoc") && has(&all, "Ishimura|FrameRate|MaxFps=141|is_cap")
        );
        assert!(!has(&all, "|fb_cap") && has(&all, "RenderAheadLimit=3|fb_ahead"));
        assert!(!has(&rec(&PC, &g("patched")), "|is_suballoc"));
        let plain = rec(&PC, &g("plain"));
        assert!(!has(&plain, "Ishimura") && has(&plain, "MaxVariableFps=141|fb_cap"));
        assert!(!has(&rec(&PC, &other(Engine::Frostbite, 0)), "|fb_ahead"));
    }

    #[test]
    fn launch_options_need_a_store_that_passes_them() {
        let api = tweak("u_window").unwrap();
        let ask = |store| PC.available(api, &Game { store, ..other(Engine::Unity, 202203) }, &Caps::default());
        assert!(ask(Store::Steam).usable && !ask(Store::Xbox).usable);
        let a = ask(Store::Epic);
        assert!(a.shown && !a.usable);
        assert!(a.why.ends_with(
            "Options: -screen-fullscreen 1, -window-mode exclusive, -screen-fullscreen 1, -window-mode borderless."
        ));
    }

    #[test]
    fn finds_the_preset_behind_the_picks() {
        let (g, c) = (unreal(503), Caps::default());
        for p in [Profile::Game, Profile::Fixes, Profile::Recommended, Profile::Max] {
            assert_eq!(PC.detect(&with(p, &[]), &g, &c), p);
            let all: Vec<_> = TWEAKS.iter().map(|t| (t.id, PC.preset(t, p, &g, &c))).collect();
            assert_eq!(PC.detect(&with(Profile::Custom, &all), &g, &c), p);
        }
        assert_eq!(PC.detect(&with(Profile::Max, &[("bloom", 1)]), &g, &c), Profile::Custom);
        assert_eq!(PC.detect(&with(Profile::Max, &[("bloom", 99)]), &g, &c), Profile::Max);
        let own = Selection { custom: "r.A=1".into(), ..Selection::default() };
        assert_eq!(PC.detect(&own, &g, &c), Profile::Custom);
        let re = other(Engine::Re, 0);
        assert_eq!(PC.detect(&with(Profile::Game, &[]), &re, &c), Profile::Game);
        assert_eq!(PC.detect(&with(Profile::Max, &[]), &re, &c), Profile::Recommended);
    }

    #[test]
    fn choices_are_saved_and_the_rest_of_the_file_stays() {
        let _t = test_data();
        let g = unreal(503);
        assert_eq!(load_selection(&g), Selection::default());
        let f = game_file(&g, ".ini");
        // A file of the normal version.
        let old = "[Selection]\r\nProfile=3\r\nLive=1\r\nLockFile=0\r\nDeviceProfile=1\r\nConsole=0\r\nLaunchArgs=-dx12\r\n\
                   LiveAsked=1\r\n[Picks]\r\nca=1\r\ngc=-4\r\n[Mine]\r\nKeep=1\r\n";
        assert!(write_file(&f, &encode_text(old, Enc::Utf16)));
        let mut s = load_selection(&g);
        assert_eq!((s.profile, s.live, s.lock_file, &*s.launch_args), (Profile::Max, true, false, "-dx12"));
        assert_eq!((s.pick["ca"], s.pick["gc"]), (1, 0));
        s.pick.remove("ca");
        s.custom = "r.Ü=1\n".into();
        save_selection(&g, &s).unwrap();
        assert_eq!(load_selection(&g), s);
        let t = read_text(&f);
        assert!(t.contains("LiveAsked=1\r\n") && t.contains("[Mine]\r\nKeep=1") && !t.contains("ca=1"));
        s.custom.clear();
        save_selection(&g, &s).unwrap();
        assert!(!exists(&game_file(&g, ".custom.txt")));
        for (bad, want) in [
            ("99", Profile::Recommended),
            ("-1", Profile::Recommended),
            ("x", Profile::Recommended),
            ("0", Profile::Game),
        ] {
            ini_write(&f, "Selection", "Profile", Some(bad));
            assert_eq!(load_selection(&g).profile, want, "{bad}");
        }
        write_file(&f, b"\xFF\xFE[\0S\0e\0x");
        assert_eq!(load_selection(&g), Selection::default());
    }

    #[test]
    fn what_a_game_can_do_is_remembered() {
        let _t = test_data();
        let g = unreal(503);
        assert_eq!(load_caps(&g), Caps::default());
        let mut c = Caps { rt: Some(true), nanite: Some(false), source: "game log".into(), when: 5, ..Caps::default() };
        save_caps(&g, &c);
        assert_eq!(load_caps(&g), c);
        assert_eq!(ini_read(&game_file(&g, ".ini"), "Caps", "RayTracing"), "1");
        c.rt = None;
        save_caps(&g, &c);
        assert_eq!(load_caps(&g), c);
        assert_eq!(load_caps(&unreal(427)).lumen_gi, Some(false));
    }
}

//! Unity, Frostbite and RE Engine games. Port of src/engines.cpp.
use crate::types::*;

/// Sidebar group: "Unity", "Frostbite", "RE Engine", "Other games".
pub fn engine_label(_e: Engine) -> &'static str {
    todo!()
}
/// Unity, Frostbite or RE Engine in this folder.
pub fn detect_other_engine(_g: &mut Game, _root: &str) -> bool {
    todo!()
}
/// config_dir and friends for a non-Unreal game.
pub fn other_engine_fill(_g: &mut Game) {
    todo!()
}
pub fn launch_args_for(_s: &Selection, _entries: &[Entry]) -> String {
    todo!()
}
/// Main display, Hz (60 if unknown).
pub fn refresh_rate() -> i32 {
    todo!()
}
pub fn apply_other(_g: &Game, _s: &Selection, _c: &Caps) -> Result<Applied, String> {
    todo!()
}
pub fn restore_other(_g: &Game) -> Result<Applied, String> {
    todo!()
}
pub fn other_has_changes(_g: &Game) -> bool {
    todo!()
}
/// Boot, UserCfg, Ishimura -> full path, empty if none.
pub fn other_file_path(_g: &Game, _file: &str) -> String {
    todo!()
}
pub fn other_proof_test(_g: &Game, _on: bool) -> Result<(), String> {
    todo!()
}
pub fn other_proof_on(_g: &Game) -> bool {
    todo!()
}
pub fn other_report(_g: &Game, _wanted: &[Entry]) -> Report {
    todo!()
}
/// The files still hold what Surreal wrote.
pub fn other_intact(_g: &Game) -> bool {
    todo!()
}
pub fn unity_log(_g: &Game) -> UnityLog {
    todo!()
}
pub fn ishimura_state(_g: &Game) -> Ishimura {
    todo!()
}
pub fn ishimura_game(_g: &Game) -> bool {
    todo!()
}
/// winmm.dll <-> dinput8.dll
pub fn ishimura_switch_loader(_g: &Game) -> Result<(), String> {
    todo!()
}
/// Checked again after 2 s, for the catalog.
pub fn ishimura_installed_cached(_g: &Game) -> bool {
    todo!()
}
pub fn reframework_installed(_g: &Game) -> bool {
    todo!()
}
/// shader.cache2 / shader.cache in the game folder, empty if none.
pub fn re_shader_cache(_g: &Game) -> String {
    todo!()
}
/// Moves it into Surreal's backups.
pub fn re_rebuild_shader_cache(_g: &Game) -> Result<(), String> {
    todo!()
}
/// Puts the moved one back (restore_cache_flow in src/app.cpp, without the messages).
pub fn re_restore_shader_cache(_g: &Game) -> Result<(), String> {
    todo!()
}

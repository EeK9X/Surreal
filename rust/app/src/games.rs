//! Finds games and what they are made with. Port of src/games.cpp.
use crate::types::*;

/// Sidebar group: 0 UE5, 1 UE4, 2 Unity, 3 Frostbite, 4 RE Engine, 5 other.
pub fn game_group(_g: &Game) -> usize {
    todo!()
}
pub fn scan_games(_progress: &dyn Fn(&str)) -> Vec<Game> {
    todo!()
}
/// Manual add: an exe or a folder.
pub fn game_from_path(_exe_or_folder: &str) -> Result<Game, String> {
    todo!()
}
pub fn detect_engine(_g: &mut Game) {
    todo!()
}
pub fn resolve_config(_g: &mut Game) {
    todo!()
}
/// Watches for the game creating its config folder.
pub fn find_config_written_since(_g: &Game, _since: u64) -> Option<String> {
    todo!()
}
pub fn detect_anticheat(_root: &str, _bin_dir: &str) -> String {
    todo!()
}
pub fn saved_candidates(_g: &Game) -> Vec<String> {
    todo!()
}
pub fn game_running(_g: &Game) -> bool {
    todo!()
}
pub fn launch_game(_g: &Game, _args: &str) -> Result<(), String> {
    todo!()
}
/// "Unreal Engine 5.3", "Unity 2022.3.20f1", "Frostbite", "RE Engine", "Other engine"
pub fn engine_name(_g: &Game) -> String {
    todo!()
}
pub fn store_text(_g: &Game) -> &'static str {
    todo!()
}

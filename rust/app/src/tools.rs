//! SCSKiller, UUU and the upscalers in a game's folder. Port of src/tools.cpp (and game_upscalers from games.cpp).
use crate::types::*;

/// Folder with cli\scskiller.exe, empty if none.
pub fn scs_folder() -> String {
    todo!()
}
pub fn scs_cli() -> String {
    todo!()
}
pub fn scs_command(_g: &Game, _cli: &str) -> String {
    todo!()
}
pub fn scs_compile(_g: &Game) -> Result<(), String> {
    todo!()
}
pub fn scs_cache_size() -> Result<(), String> {
    todo!()
}
/// SCSKiller handles this engine.
pub fn scs_supports(_g: &Game) -> bool {
    todo!()
}
/// UuuClient.exe chosen once, empty if none.
pub fn uuu_client() -> String {
    todo!()
}
pub fn set_uuu_client(_path: &str) {
    todo!()
}
/// Commands chained with '|'.
pub fn uuu_command_line(_entries: &[Entry]) -> String {
    todo!()
}
pub fn load_uuu_dump(_g: &Game, _wanted: &[Entry]) -> Report {
    todo!()
}
pub fn uuu_dump_path(_g: &Game) -> String {
    todo!()
}
/// Game-made settings from the dump, written to a text file: its path and how many.
pub fn uuu_game_settings(_g: &Game) -> Result<(String, usize), String> {
    todo!()
}
/// Cached per game.
pub fn game_upscalers(_g: &Game, _rescan: bool) -> Vec<Upscaler> {
    todo!()
}
/// From the same look at the folder.
pub fn game_has_file(_g: &Game, _file_name: &str) -> bool {
    todo!()
}
pub fn nvidia_gpu() -> bool {
    todo!()
}

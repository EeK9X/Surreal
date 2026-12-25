//! The settings Surreal can change, presets, per-game choices and what a game can do. Port of src/catalog.cpp.
use crate::types::*;

pub static TWEAKS: &[Tweak] = &[];

pub fn cat_name(_c: Cat) -> &'static str {
    todo!()
}
pub fn tweak(_id: &str) -> Option<&'static Tweak> {
    todo!()
}
pub fn tweak_for_game(_t: &Tweak, _g: &Game) -> bool {
    todo!()
}
pub fn tweak_available(_t: &Tweak, _g: &Game, _c: &Caps) -> Availability {
    todo!()
}
pub fn preset_choice(_t: &Tweak, _p: Profile, _g: &Game, _c: &Caps) -> usize {
    todo!()
}
pub fn load_selection(_g: &Game) -> Selection {
    todo!()
}
/// One write; keeps what other parts store in the same file.
pub fn save_selection(_g: &Game, _s: &Selection) {
    todo!()
}
pub fn load_caps(_g: &Game) -> Caps {
    todo!()
}
pub fn save_caps(_g: &Game, _c: &Caps) {
    todo!()
}
pub fn effective_choice(_t: &Tweak, _s: &Selection, _g: &Game, _c: &Caps) -> usize {
    todo!()
}
/// Custom when picks differ from every preset.
pub fn detect_profile(_s: &Selection, _g: &Game, _c: &Caps) -> Profile {
    todo!()
}
pub fn hw_lumen_active(_s: &Selection, _g: &Game, _c: &Caps) -> bool {
    todo!()
}
/// Texture pool for this PC's graphics card in MB, 0 if unknown.
pub fn pool_mb() -> i32 {
    todo!()
}
/// Any catalog entry for this engine is shown.
pub fn engine_has_tweaks(g: &Game) -> bool {
    Cat::ALL.iter().any(|&c| tab_count_for(g, c) > 0)
}
/// Visible catalog rows in a category.
pub fn tab_count_for(_g: &Game, _cat: Cat) -> usize {
    todo!()
}
/// Adds to `out`. Returns the problems, one per line (empty: none).
pub fn parse_lines(_lines: &str, _g: &Game, _tweak: &str, _out: &mut Vec<Entry>) -> String {
    todo!()
}
/// The entries and the problems found in the Advanced lines.
pub fn build_entries(_g: &Game, _s: &Selection, _c: &Caps) -> (Vec<Entry>, String) {
    todo!()
}

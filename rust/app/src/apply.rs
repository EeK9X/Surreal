//! Writes settings into a game's files and takes them out again; backups; My setup; reports. Port of src/apply.cpp.
use crate::types::*;

pub fn apply_game(_g: &Game, _s: &Selection, _c: &Caps) -> Result<Applied, String> {
    todo!()
}
/// Removes Surreal's blocks and, with `remove_live`, the in-game check.
pub fn restore_game(_g: &Game, _remove_live: bool) -> Result<Applied, String> {
    todo!()
}
pub fn has_surreal_blocks(_g: &Game) -> bool {
    todo!()
}
/// The normal Surreal has its lines or its in-game check in this game: a text for the user. Then this version
/// changes nothing there.
pub fn normal_version_here(_g: &Game) -> Option<String> {
    todo!()
}
pub fn backups_dir(_g: &Game) -> String {
    todo!()
}
/// Newest first.
pub fn list_backups(_g: &Game) -> Vec<String> {
    todo!()
}
pub fn restore_backup(_g: &Game, _stamp: &str) -> Result<(), String> {
    todo!()
}
/// Copies every file Surreal may change into Data\Backups\<id>\<stamp>. The stamp, empty when there was nothing.
pub fn make_backup(_g: &Game) -> Result<String, String> {
    todo!()
}
/// Name and path of every file Surreal may change.
pub fn backup_files(_g: &Game) -> Vec<(String, String)> {
    todo!()
}
/// <config_dir>\<name>.ini
pub fn config_file(_g: &Game, _name: &str) -> String {
    todo!()
}
/// 25% render scale for one start.
pub fn proof_test(_g: &Game, _on: bool) -> Result<(), String> {
    todo!()
}
pub fn proof_test_on(_g: &Game) -> bool {
    todo!()
}

pub fn mysetup_load(_g: &Game) -> MySetup {
    todo!()
}
/// The user's lines in the game's files now (Surreal's left out).
pub fn mysetup_lines_now(_g: &Game) -> Vec<MyLine> {
    todo!()
}
/// Reads only; the previous copy is kept as .mysetup-previous. Number of lines.
pub fn mysetup_save(_g: &Game) -> Result<usize, String> {
    todo!()
}
pub fn mysetup_state(_g: &Game, _m: &MySetup) -> MyState {
    todo!()
}
/// mine: the saved copy back; else the saved lines switched off. Run after restore_game.
pub fn mysetup_use(_g: &Game, _mine: bool) -> Result<(), String> {
    todo!()
}
/// Switched-off lines back on (restore, uninstall).
pub fn mysetup_turn_on(_g: &Game) -> bool {
    todo!()
}
/// Swaps the saved copy with the previous one.
pub fn mysetup_put_back_previous(_g: &Game) -> Result<(), String> {
    todo!()
}
/// `s`: Surreal's settings to compare with.
pub fn mysetup_compare(_g: &Game, _m: &MySetup, _s: &Selection, _c: &Caps) -> Vec<CmpRow> {
    todo!()
}
/// The row's own value as an Advanced line.
pub fn mysetup_custom_line(_r: &CmpRow) -> String {
    todo!()
}

pub fn load_report(_g: &Game, _wanted: &[Entry]) -> Report {
    todo!()
}
pub fn ini_block_intact(_g: &Game) -> bool {
    todo!()
}
/// Path, empty if none.
pub fn latest_game_log(_g: &Game) -> String {
    todo!()
}
pub fn caps_from_log(_g: &Game, _c: &mut Caps) -> bool {
    todo!()
}

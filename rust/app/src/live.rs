//! The in-game check: UE4SS and Surreal's Lua mod. Port of src/live.cpp.
use crate::types::*;

pub fn live_state(_g: &Game) -> LiveState {
    todo!()
}
/// From UE4SS.log: why it didn't start, empty if it did.
pub fn live_problem(_s: &LiveState) -> String {
    todo!()
}
/// Downloads (or reuses) UE4SS and installs it with Surreal's mod.
pub fn live_install(_g: &Game, _s: &Selection, _e: &[Entry], _progress: Progress) -> Result<(), String> {
    todo!()
}
pub fn live_write_list(_g: &Game, _s: &Selection, _e: &[Entry]) -> Result<(), String> {
    todo!()
}
pub fn live_remove(_g: &Game) -> Result<(), String> {
    todo!()
}
pub fn live_report_path(_g: &Game) -> String {
    todo!()
}
pub fn read_live_caps(_g: &Game, _c: &mut Caps) -> bool {
    todo!()
}

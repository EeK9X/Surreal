//! The stutter check with PresentMon (MIT, Intel; downloaded once). Port of src/measure.cpp.
use crate::types::*;

pub const MEASURE_SECONDS: u32 = 60;
pub const MEASURE_LEAD: u32 = 10;
/// The copy in Data\Cache, empty until downloaded.
pub fn presentmon_exe() -> String {
    todo!()
}
pub fn presentmon_ensure(_progress: Progress) -> Result<(), String> {
    todo!()
}
/// Asks for administrator rights; returns when the measurement is done. `started`: PresentMon runs now.
pub fn measure_capture(_g: &Game, _csv: &str, _started: &dyn Fn()) -> Result<(), String> {
    todo!()
}
pub fn analyze_frames(_csv: &str, _exe_name: &str, _skip_seconds: f64) -> Result<Run, String> {
    todo!()
}
/// Oldest first.
pub fn load_runs(_g: &Game) -> Vec<Run> {
    todo!()
}
pub fn save_run(_g: &Game, _r: &Run) {
    todo!()
}
pub fn clear_runs(_g: &Game) {
    todo!()
}
/// The latest run against the last one with other settings (empty: none), and whether it is better: 1, -1, 0 mixed.
pub fn run_compare(_runs: &[Run]) -> (String, i32) {
    todo!()
}

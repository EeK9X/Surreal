#![windows_subsystem = "windows"]

mod apply;
mod base;
mod catalog;
mod cli;
mod engines;
mod games;
mod live;
mod measure;
mod state;
mod tools;
mod types;

fn main() {
    let args: Vec<String> = std::env::args_os().skip(1).map(|a| a.to_string_lossy().into_owned()).collect();
    if let Some(code) = cli::run(&args) {
        std::process::exit(code);
    }
}

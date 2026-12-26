#![windows_subsystem = "windows"]

mod app;
mod apply;
mod art;
mod base;
mod catalog;
mod cli;
mod engines;
#[cfg(test)]
mod fuzz_tests;
mod games;
mod live;
mod look;
mod measure;
mod mysetup;
mod pages;
mod report;
mod state;
mod tools;
mod types;
mod views;

fn main() {
    let args: Vec<String> = std::env::args_os().skip(1).map(|a| a.to_string_lossy().into_owned()).collect();
    if let Some(code) = cli::run(&args) {
        std::process::exit(code);
    }
    look::use_colors();
    let Some(started) = appkit::portable::start(&app::INFO, app::hooks()) else {
        return;
    };
    #[cfg(debug_assertions)]
    std::panic::set_hook(Box::new(|i| eprintln!("{i}")));
    let options = appkit::window::Options {
        design: views::DESIGN,
        min_h: 400.0,
        maximize: true,
        largest: 4.0,
        ..Default::default()
    };
    appkit::window::run(&app::INFO, options, |host| {
        host.show();
        app::Surreal::new(host, started)
    });
}

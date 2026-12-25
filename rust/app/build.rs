include!("../appkit/build/resources.rs");

fn main() {
    println!("cargo:rerun-if-changed=../appkit/build/resources.rs");
    let version = env!("CARGO_PKG_VERSION");
    let what = "Surreal (Rust preview): fixes and upgrades for Unreal Engine games";
    add_resources("Surreal-Rust", what, version, "../../res/surreal.ico", "bins");
}

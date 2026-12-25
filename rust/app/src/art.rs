//! Pictures of games: loaded, cut and shaded on a thread of their own, then drawn pixel for pixel.

use std::collections::HashMap;
use std::sync::mpsc::{self, Sender as Queue};
use std::sync::{Arc, Mutex};

use appkit::canvas::{Canvas, Gdi, Picture};
use appkit::geom::Rect;
use appkit::sys::Wide;
use appkit::theme::{self, Color, palette};
use appkit::window::Sender;
use windows::Win32::Foundation::GENERIC_READ;
use windows::Win32::Graphics::Imaging::*;
use windows::Win32::System::Com::*;

use crate::base::lock;

/// [`appkit::window::Event::Posted`]: pictures are ready.
pub const READY: u32 = 2;

#[derive(Clone, PartialEq, Eq, Hash)]
struct Key {
    /// Empty: only colors made from `seed`.
    path: String,
    seed: u32,
    w: u32,
    h: u32,
    /// Behind the title of the page, shaded into the page's background. Otherwise a tile with round corners.
    hero: bool,
}

struct Job {
    key: Key,
    radius: f32,
    bg: u32,
    dark: bool,
}

type Done = Arc<Mutex<Vec<(Key, Vec<u8>)>>>;

pub struct Art {
    have: HashMap<Key, Option<Picture>>,
    /// Look the pictures were made for: scale and theme. Another one starts over.
    look: (u32, bool),
    queue: Queue<Job>,
    done: Done,
}

impl Art {
    pub fn new(sender: Sender) -> Art {
        let (queue, jobs) = mpsc::channel::<Job>();
        let done: Done = Arc::default();
        let out = done.clone();
        // Waits without using the processor; ends with the program.
        _ = std::thread::Builder::new().spawn(move || {
            // SAFETY: this thread uses COM until it ends.
            _ = unsafe { CoInitializeEx(None, COINIT_MULTITHREADED) };
            for j in jobs {
                let pixels = make(&j);
                lock(&out).push((j.key, pixels));
                sender.send(READY, 0);
            }
        });
        Art { have: HashMap::new(), look: (0, false), queue, done }
    }

    /// Call for [`READY`].
    pub fn collect(&mut self) {
        for (key, pixels) in lock(&self.done).drain(..) {
            if let Some(slot) = self.have.get_mut(&key) {
                *slot = Picture::new(key.w, key.h, &pixels);
            }
        }
    }

    /// Draws the picture, or nothing while it is being made. `focus`: which part of a picture that is too tall stays.
    pub fn draw(&mut self, c: &mut Gdi, path: &str, name: &str, r: Rect, hero: bool) {
        let look = (c.scale().to_bits(), theme::is_dark());
        if self.look != look {
            self.look = look;
            self.have.clear();
        }
        let px = |v: f32| (v * c.scale()).round().clamp(1.0, 8192.0) as u32;
        let key = Key { path: path.into(), seed: name_hash(name), w: px(r.w), h: px(r.h), hero };
        match self.have.get(&key) {
            Some(Some(p)) => c.picture(p, r.x, r.y),
            Some(None) => {}
            None => {
                let job = Job { key: key.clone(), radius: 4.0 * c.scale(), bg: palette().bg.0, dark: look.1 };
                self.have.insert(key, None);
                _ = self.queue.send(job);
            }
        }
    }
}

/// The same colors for a name every time.
pub fn name_hash(s: &str) -> u32 {
    s.encode_utf16().fold(2_166_136_261, |h, c| (h ^ u32::from(c)).wrapping_mul(16_777_619))
}

fn hue(h: f32, s: f32, l: f32) -> [f32; 3] {
    let a = s * l.min(1.0 - l);
    let f = |n: f32| {
        let k = (n + h / 30.0) % 12.0;
        l - a * (k - 3.0).min(9.0 - k).clamp(-1.0, 1.0)
    };
    // Blue, green, red.
    [f(4.0) * 255.0, f(8.0) * 255.0, f(0.0) * 255.0]
}

fn make(j: &Job) -> Vec<u8> {
    let k = &j.key;
    let mut px = match (!k.path.is_empty()).then(|| load(&k.path, k.w, k.h, if k.hero { 0.3 } else { 0.5 })) {
        Some(Some(px)) => px,
        _ => colors(k.seed, k.w, k.h, j.dark),
    };
    if k.hero {
        shade(&mut px, k.w, k.h, Color(j.bg), j.dark)
    } else {
        round(&mut px, k.w, k.h, j.radius)
    }
    px
}

fn colors(seed: u32, w: u32, h: u32, dark: bool) -> Vec<u8> {
    let h1 = (seed % 360) as f32;
    let h2 = (h1 + 40.0 + ((seed >> 9) % 60) as f32) % 360.0;
    let (a, b) = (hue(h1, 0.55, if dark { 0.32 } else { 0.42 }), hue(h2, 0.6, if dark { 0.22 } else { 0.36 }));
    let row: Vec<u8> = (0..w)
        .flat_map(|x| {
            let t = x as f32 / w as f32;
            let m = |i: usize| (a[i] + (b[i] - a[i]) * t) as u8;
            [m(0), m(1), m(2), 255]
        })
        .collect();
    row.repeat(h as usize)
}

/// Fades the picture into the page: down to the bottom, and stronger at the left where the title stands.
fn shade(px: &mut [u8], w: u32, h: u32, bg: Color, dark: bool) {
    let to = [(bg.0 & 255) as f32, (bg.0 >> 8 & 255) as f32, (bg.0 >> 16 & 255) as f32];
    let (top, left, right) = if dark { (0.25, 0.8, 0.1) } else { (0.15, 0.92, 0.25) };
    for (y, row) in px.chunks_exact_mut(w as usize * 4).enumerate() {
        let v = top + (1.0 - top) * y as f32 / (h.max(2) - 1) as f32;
        for (x, p) in row.as_chunks_mut::<4>().0.iter_mut().enumerate() {
            let across = left + (right - left) * x as f32 / w as f32;
            let keep = (1.0 - v) * (1.0 - across);
            for (c, to) in p.iter_mut().zip(to) {
                *c = (to + (f32::from(*c) - to) * keep) as u8;
            }
            p[3] = 255;
        }
    }
}

fn round(px: &mut [u8], w: u32, h: u32, radius: f32) {
    let r = radius.min(w as f32 / 2.0).min(h as f32 / 2.0);
    for (y, row) in px.chunks_exact_mut(w as usize * 4).enumerate() {
        let y = y as f32 + 0.5;
        let dy = (r - y).max(y - (h as f32 - r)).max(0.0);
        if dy == 0.0 {
            continue;
        }
        for (x, p) in row.as_chunks_mut::<4>().0.iter_mut().enumerate() {
            let x = x as f32 + 0.5;
            let dx = (r - x).max(x - (w as f32 - r)).max(0.0);
            let cover = (r - dx.hypot(dy) + 0.5).clamp(0.0, 1.0);
            if cover < 1.0 {
                p.iter_mut().for_each(|c| *c = (f32::from(*c) * cover) as u8);
            }
        }
    }
}

/// The picture scaled to cover the box, cut to it. None when it can't be read.
fn load(path: &str, w: u32, h: u32, focus: f32) -> Option<Vec<u8>> {
    let file = Wide::new(path);
    let mut out = vec![0; w as usize * h as usize * 4];
    // SAFETY: COM objects used on this thread only; the buffer and its row length fit the box asked for.
    unsafe {
        let wic: IWICImagingFactory = CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER).ok()?;
        let dec = wic.CreateDecoderFromFilename(file.p(), None, GENERIC_READ, WICDecodeMetadataCacheOnDemand).ok()?;
        let frame = dec.GetFrame(0).ok()?;
        let (mut iw, mut ih) = (0, 0);
        frame.GetSize(&mut iw, &mut ih).ok()?;
        if iw == 0 || ih == 0 || iw > 16384 || ih > 16384 {
            return None;
        }
        let s = (w as f32 / iw as f32).max(h as f32 / ih as f32);
        let (sw, sh) = (((iw as f32 * s).round() as u32).max(w), ((ih as f32 * s).round() as u32).max(h));
        let scaler = wic.CreateBitmapScaler().ok()?;
        scaler.Initialize(&frame, sw, sh, WICBitmapInterpolationModeFant).ok()?;
        let conv = wic.CreateFormatConverter().ok()?;
        conv.Initialize(
            &scaler,
            &GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            None,
            0.0,
            WICBitmapPaletteTypeCustom,
        )
        .ok()?;
        let cut = WICRect {
            X: ((sw - w) / 2) as i32,
            Y: ((sh - h) as f32 * focus) as i32,
            Width: w as i32,
            Height: h as i32,
        };
        conv.CopyPixels(&cut, w * 4, &mut out).ok()?;
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pictures_have_the_size_asked_for() {
        for (w, h) in [(1, 1), (56, 26), (300, 7)] {
            for hero in [false, true] {
                let key = Key { path: String::new(), seed: name_hash("Some game"), w, h, hero };
                assert_eq!(make(&Job { key, radius: 4.0, bg: 0xFF0D_0F13, dark: true }).len(), (w * h * 4) as usize);
            }
        }
    }

    #[test]
    fn corners_are_round_and_the_middle_is_not() {
        let mut px = vec![200; 20 * 10 * 4];
        round(&mut px, 20, 10, 4.0);
        assert!(px[3] < 40, "corner {}", px[3]);
        assert_eq!(px[(5 * 20 + 10) * 4 + 3], 200);
    }

    #[test]
    fn a_file_that_is_no_picture_gives_none() {
        let _data = crate::base::test_data();
        let f = std::path::PathBuf::from(crate::base::data_dir()).join("x.jpg");
        std::fs::write(&f, b"\xFF\xD8\xFF\xE0 not really").unwrap();
        // SAFETY: balanced by the end of the test's thread.
        _ = unsafe { CoInitializeEx(None, COINIT_MULTITHREADED) };
        assert!(load(&f.to_string_lossy(), 56, 26, 0.5).is_none());
        assert!(load("C:\\no such file.jpg", 56, 26, 0.5).is_none());
    }
}

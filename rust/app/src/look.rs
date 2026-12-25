//! Surreal's colors and small line icons.

use appkit::canvas::Canvas;
use appkit::theme::{self, Color, DARK, LIGHT, Palette, palette, rgb};

/// Called once at the start, before anything is drawn.
pub fn use_colors() {
    let dark = Palette {
        bg: rgb(0x0D0F13),
        surface: rgb(0x161A20),
        surface2: rgb(0x1C2129),
        surface3: rgb(0x222833),
        border: rgb(0x262C36),
        border_hi: rgb(0x343C48),
        text: rgb(0xECEFF4),
        text2: rgb(0xA3ACB9),
        text3: rgb(0x8A92A0),
        accent: rgb(0x8B93FF),
        accent_hi: rgb(0x9EA5FF),
        accent_dim: rgb(0x272B4A),
        on_accent: rgb(0x0D0F13),
        success: rgb(0x43D08A),
        warning: rgb(0xF0B44C),
        danger: rgb(0xF26D6D),
        danger_dim: rgb(0x2B1719),
        ..DARK
    };
    let light = Palette {
        bg: rgb(0xF6F7F9),
        surface2: rgb(0xF1F3F6),
        surface3: rgb(0xE8EBF0),
        border: rgb(0xDDE1E7),
        border_hi: rgb(0xC9CFD8),
        text: rgb(0x14171C),
        text2: rgb(0x4A5260),
        text3: rgb(0x5D6470),
        accent: rgb(0x4F58E8),
        accent_hi: rgb(0x434BD6),
        accent_dim: rgb(0xE8E9FD),
        success: rgb(0x147747),
        warning: rgb(0x8F5A00),
        danger: rgb(0xC23838),
        danger_dim: rgb(0xFBE6E6),
        ..LIGHT
    };
    theme::use_palettes(dark, light);
}

pub fn side() -> Color {
    rgb(if theme::is_dark() { 0x111419 } else { 0xEEF0F4 })
}
pub fn selected_row() -> Color {
    rgb(if theme::is_dark() { 0x1C2129 } else { 0xE1E4EA })
}

/// What a banner, a state label or a row's round icon says.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Tone {
    Plain,
    Good,
    Warn,
    Bad,
}
impl Tone {
    pub fn ink(self) -> Color {
        let p = palette();
        match self {
            Tone::Plain => p.accent,
            Tone::Good => p.success,
            Tone::Warn => p.warning,
            Tone::Bad => p.danger,
        }
    }
    pub fn back(self) -> Color {
        let dark = theme::is_dark();
        rgb(match self {
            Tone::Plain => {
                if dark {
                    0x1A1D33
                } else {
                    0xE9EBFD
                }
            }
            Tone::Good => {
                if dark {
                    0x13261D
                } else {
                    0xE4F5EC
                }
            }
            Tone::Warn => {
                if dark {
                    0x2A2214
                } else {
                    0xFCF1DC
                }
            }
            Tone::Bad => {
                if dark {
                    0x2B1719
                } else {
                    0xFBE6E6
                }
            }
        })
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Icon {
    Check,
    Dash,
    Question,
    Warn,
    Info,
    Play,
    Folder,
    Search,
    Bolt,
    Eye,
    Spark,
    Sun,
    Target,
    Shield,
    Restore,
    Tool,
    Lock,
}

/// Draws an icon of `size` units around (cx, cy). The shapes are made on a 16 x 16 grid.
pub fn icon(c: &mut dyn Canvas, i: Icon, cx: f32, cy: f32, size: f32, ink: Color) {
    let u = size / 16.0;
    let w = (1.6 * u).max(1.2);
    let at = |x: f32, y: f32| (cx + (x - 8.0) * u, cy + (y - 8.0) * u);
    let ring = |c: &mut dyn Canvas, x: f32, y: f32, r: f32| {
        let (x, y) = at(x, y);
        c.stroke_circle(x, y, r * u, ink, w);
    };
    let dot = |c: &mut dyn Canvas, x: f32, y: f32, r: f32| {
        let (x, y) = at(x, y);
        c.fill_circle(x, y, r * u, ink);
    };
    let lines = |c: &mut dyn Canvas, points: &[(f32, f32)], closed: bool| {
        for p in points.windows(2) {
            c.line(at(p[0].0, p[0].1), at(p[1].0, p[1].1), ink, w);
        }
        if closed && let (Some(a), Some(b)) = (points.first(), points.last()) {
            c.line(at(b.0, b.1), at(a.0, a.1), ink, w);
        }
    };
    match i {
        Icon::Check => lines(c, &[(3.0, 8.5), (6.5, 12.0), (13.0, 4.5)], false),
        Icon::Dash => lines(c, &[(4.0, 8.0), (12.0, 8.0)], false),
        Icon::Question => {
            lines(
                c,
                &[(5.2, 5.8), (6.0, 3.8), (8.0, 3.0), (10.0, 3.8), (10.6, 5.6), (9.6, 7.4), (8.0, 8.6), (8.0, 10.0)],
                false,
            );
            dot(c, 8.0, 13.0, 1.1);
        }
        Icon::Warn => {
            lines(c, &[(8.0, 2.0), (14.5, 13.5), (1.5, 13.5)], true);
            lines(c, &[(8.0, 6.3), (8.0, 9.6)], false);
            dot(c, 8.0, 11.6, 0.9);
        }
        Icon::Info => {
            ring(c, 8.0, 8.0, 6.5);
            lines(c, &[(8.0, 7.5), (8.0, 11.5)], false);
            dot(c, 8.0, 5.0, 1.0);
        }
        Icon::Play => {
            let path = appkit::canvas::Path::parse("M 5 3.5 L 13 8 L 5 12.5 Z");
            c.fill_path(&path, appkit::canvas::Place { x: cx - 8.0 * u, y: cy - 8.0 * u, scale: u }, ink);
        }
        Icon::Folder => lines(c, &[(2.0, 4.0), (6.5, 4.0), (8.0, 5.5), (14.0, 5.5), (14.0, 12.5), (2.0, 12.5)], true),
        Icon::Search => {
            ring(c, 7.0, 7.0, 4.2);
            lines(c, &[(10.2, 10.2), (13.5, 13.5)], false);
        }
        Icon::Bolt => lines(c, &[(9.5, 1.5), (3.5, 9.0), (8.0, 9.0), (6.5, 14.5), (12.5, 7.0), (8.0, 7.0)], true),
        Icon::Eye => {
            lines(
                c,
                &[(1.5, 8.0), (4.4, 4.9), (8.0, 3.8), (11.6, 4.9), (14.5, 8.0), (11.6, 11.1), (8.0, 12.2), (4.4, 11.1)],
                true,
            );
            ring(c, 8.0, 8.0, 2.0);
        }
        Icon::Spark => lines(
            c,
            &[(8.0, 1.5), (9.6, 6.4), (14.5, 8.0), (9.6, 9.6), (8.0, 14.5), (6.4, 9.6), (1.5, 8.0), (6.4, 6.4)],
            true,
        ),
        Icon::Sun => {
            ring(c, 8.0, 8.0, 3.0);
            for (x, y) in [
                (0.0, 1.0f32),
                (0.71, 0.71),
                (1.0, 0.0),
                (0.71, -0.71),
                (0.0, -1.0),
                (-0.71, -0.71),
                (-1.0, 0.0),
                (-0.71, 0.71),
            ] {
                lines(c, &[(8.0 + x * 5.2, 8.0 + y * 5.2), (8.0 + x * 7.0, 8.0 + y * 7.0)], false);
            }
        }
        Icon::Target => {
            ring(c, 8.0, 8.0, 6.3);
            ring(c, 8.0, 8.0, 3.2);
            dot(c, 8.0, 8.0, 1.0);
        }
        Icon::Shield => lines(
            c,
            &[(8.0, 1.5), (13.5, 3.5), (13.5, 8.0), (11.8, 11.6), (8.0, 14.5), (4.2, 11.6), (2.5, 8.0), (2.5, 3.5)],
            true,
        ),
        Icon::Restore => {
            lines(
                c,
                &[(2.8, 8.4), (4.4, 4.6), (8.4, 3.2), (12.0, 5.0), (13.2, 8.4), (11.8, 11.8), (8.4, 13.2), (5.4, 12.2)],
                false,
            );
            lines(c, &[(0.8, 6.0), (2.8, 8.4), (5.4, 6.8)], false);
        }
        Icon::Tool => {
            lines(c, &[(3.0, 13.0), (8.5, 7.5)], false);
            ring(c, 10.5, 5.5, 3.0);
        }
        Icon::Lock => {
            let (x, y) = at(3.0, 7.0);
            c.stroke_round(appkit::geom::rect(x, y, 10.0 * u, 7.5 * u), 2.0 * u, ink, w);
            lines(c, &[(5.2, 7.0), (5.2, 4.6), (6.4, 2.6), (8.0, 2.1), (9.6, 2.6), (10.8, 4.6), (10.8, 7.0)], false);
        }
    }
}

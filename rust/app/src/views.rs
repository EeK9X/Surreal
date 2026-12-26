//! What the window shows: the frame around the pages, small shared pieces, and the Settings page.
//! The tabs of a game are in `pages`.

use appkit::canvas::{CENTER, Canvas, Font, LEFT, RIGHT};
use appkit::geom::{Rect, rect};
use appkit::theme::{Color, Palette};
use appkit::ui::{Id, Kind, TextBox, TextEvent, Ui};
use appkit::update;

use crate::app::{Act, Main};
use crate::base;
use crate::catalog;
use crate::games;
use crate::look::{Icon, Tone, icon, selected_row, side};
use crate::pages;
use crate::state::Current;
use crate::types::*;

/// The page is laid out for this size at 100%.
pub const DESIGN: (f32, f32) = (1320.0, 860.0);
const SIDE_W: f32 = 280.0;
const PAD: f32 = 32.0;
const HEAD_H: f32 = 112.0;
const TABS_H: f32 = 44.0;
pub const SEG_H: f32 = 32.0;

/// Numbers of the controls. Tests press them, so they stay the same.
pub mod id {
    use appkit::ui::Id;
    pub const SEARCH: Id = 1;
    pub const ADD: Id = 2;
    pub const SETTINGS: Id = 3;
    pub const PLAY: Id = 4;
    pub const FOLDER: Id = 5;
    pub const APPLY: Id = 6;
    pub const DISCARD: Id = 7;
    pub const RESCAN: Id = 8;
    pub const TOAST: Id = 9;
    pub const CANCEL: Id = 10;
    pub const UPDATE_PILL: Id = 11;
    pub const PROFILE: Id = 20;
    pub const VERIFY: Id = 30;
    pub const TABS: Id = 40;
    pub const CARDS: Id = 60;
    pub const LIVE: Id = 70;
    pub const LOCK: Id = 71;
    pub const LAYER: Id = 72;
    pub const PROOF: Id = 73;
    pub const MEASURE: Id = 77;
    pub const CLEAR_RUNS: Id = 78;
    pub const TECH: Id = 79;
    pub const TOOLS: Id = 80;
    pub const BACKUPS: Id = 120;
    pub const MY_SAVE: Id = 140;
    pub const MY_SWITCH: Id = 141;
    pub const MY_AGAIN: Id = 144;
    pub const MY_PREVIOUS: Id = 145;
    pub const MY_ADD_ALL: Id = 146;
    pub const MY_FILTER: Id = 150;
    pub const CUSTOM: Id = 160;
    pub const ARGS: Id = 161;
    pub const THEME: Id = 170;
    pub const TEXT_SIZE: Id = 180;
    pub const SIZE_RESET: Id = 186;
    pub const COPY: Id = 187;
    pub const IMPORT: Id = 188;
    pub const UNINSTALL: Id = 189;
    pub const KOFI: Id = 190;
    pub const SOURCE: Id = 191;
    pub const UPDATES: Id = 200;
    pub const PAGE: Id = 300;
    pub const SIDEBAR: Id = 301;
    pub const WHY: Id = 1_000;
    pub const TWEAKS: Id = 10_000;
    pub const COMPARE: Id = 50_000;
    pub const GAMES: Id = 100_000;
}

#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub enum Tab {
    #[default]
    Overview,
    MySetup,
    Cat(Cat),
    Verify,
    Tools,
    Advanced,
}
impl Tab {
    pub const ALL: [Tab; 10] = [
        Tab::Overview,
        Tab::MySetup,
        Tab::Cat(Cat::Stutter),
        Tab::Cat(Cat::Clarity),
        Tab::Cat(Cat::Quality),
        Tab::Cat(Cat::Lighting),
        Tab::Cat(Cat::Input),
        Tab::Verify,
        Tab::Tools,
        Tab::Advanced,
    ];
    fn name(self) -> &'static str {
        match self {
            Tab::Overview => "Overview",
            Tab::MySetup => "My setup",
            Tab::Cat(Cat::Stutter) => "Stutter",
            Tab::Cat(Cat::Clarity) => "Clarity",
            Tab::Cat(Cat::Quality) => "Quality",
            Tab::Cat(Cat::Lighting) => "Lighting",
            Tab::Cat(Cat::Input) => "Input lag",
            Tab::Verify => "Verify",
            Tab::Tools => "Tools",
            Tab::Advanced => "Advanced",
        }
    }
    /// The tab applies to this game's engine.
    pub fn shown(self, g: &Game) -> bool {
        match self {
            Tab::MySetup => g.unreal(),
            Tab::Cat(c) if !g.unreal() => catalog::tab_count_for(g, c) > 0,
            _ => true,
        }
    }
}

/// One pass over the page: what it shows, where it draws, and what the user asked for.
pub struct View<'a> {
    pub m: &'a Main,
    pub ui: &'a mut Ui,
    pub acts: &'a mut Vec<Act>,
    pub p: &'static Palette,
}

impl View<'_> {
    /// Runs after the page, when nothing of it is in use any more.
    pub fn act(&mut self, f: impl FnOnce(&mut Main) + 'static) {
        self.acts.push(Box::new(f));
    }

    // ---- small pieces ----

    pub fn icon(&mut self, i: Icon, x: f32, y: f32, size: f32, ink: Color) {
        icon(&mut self.ui.c, i, x, y, size, ink);
    }
    pub fn text(&mut self, s: &str, r: Rect, font: Font, ink: Color) {
        self.ui.text(s, r, font, ink, LEFT);
    }
    /// A name or path from outside: cut with "..." when it is too long, then the pointer shows all of it.
    pub fn cut(&mut self, s: &str, r: Rect, font: Font, ink: Color) {
        self.ui.text_cut(s, r, font, ink, LEFT);
    }
    pub fn height(&self, s: &str, font: Font, w: f32) -> f32 {
        self.ui.c.wrapped(s, font, w).1.ceil()
    }
    pub fn width(&self, s: &str, font: Font) -> f32 {
        self.ui.c.text_width(s, font).ceil() + 1.0
    }
    pub fn para(&mut self, s: &str, x: f32, y: f32, w: f32, ink: Color) -> f32 {
        self.ui.paragraph(s, rect(x, y, w, 0.0), Font::Small, ink).ceil()
    }
    pub fn seg_w(&self, labels: &[&str]) -> f32 {
        labels.iter().map(|l| self.ui.c.text_width(l, Font::Bold) + 24.0).sum::<f32>().ceil() + 2.0
    }
    pub fn label(&mut self, s: &str, x: f32, y: f32) {
        self.text(s, rect(x, y, 600.0, 18.0), Font::Bold, self.p.text2);
    }
    /// A small label with a state. Returns its width.
    pub fn tag(&mut self, s: &str, x: f32, y: f32, tone: Tone) -> f32 {
        let w = self.width(s, Font::Small) + 14.0;
        let (ink, back) = match tone {
            Tone::Plain => (self.p.text2, self.p.surface2),
            t => (t.ink(), t.back()),
        };
        self.ui.c.fill_round(rect(x, y, w, 20.0), 4.0, back);
        self.ui.text(s, rect(x, y, w, 20.0), Font::Small, ink, CENTER);
        w
    }
    pub fn badge(&mut self, i: Icon, x: f32, y: f32, r: f32, tone: Option<Tone>) {
        let (ink, back) = match tone {
            Some(t) => (t.ink(), t.back()),
            None => (self.p.text3, self.p.surface2),
        };
        self.ui.c.fill_circle(x, y, r, back);
        self.icon(i, x, y, r, ink);
    }
    /// A button as wide as its label. Returns the click and where the next one goes.
    pub fn button(&mut self, id: Id, x: f32, y: f32, label: &str, kind: Kind, on: bool) -> (bool, f32) {
        let w = self.ui.button_w(label);
        let hit = self.ui.enabled(on, |ui| ui.button(id, rect(x, y, w, 32.0), label, kind));
        (hit, x + w + 8.0)
    }
    /// An On/Off switch in the middle of `r`, 80 units wide. True: it was clicked.
    pub fn switch(&mut self, id: Id, r: Rect, on: bool, enabled: bool) -> bool {
        let p = self.p;
        let r = rect(r.x, r.y + (r.h - 32.0) / 2.0, 80.0, 32.0);
        self.ui.enabled(enabled, |ui| {
            let hit = ui.click(id, r);
            if ui.painting() {
                let k = rect(r.x, r.y + 4.0, 44.0, 24.0);
                let (fill, knob) = match (on, enabled) {
                    (true, true) => (p.accent, p.on_accent),
                    (true, false) => (p.control, p.surface),
                    _ => (p.surface3, p.text2),
                };
                ui.c.fill_round(k, 12.0, fill);
                if !on {
                    ui.c.stroke_round(k, 12.0, p.control, 1.0);
                }
                let x = if on { k.right() - 12.0 } else { k.x + 12.0 };
                ui.c.fill_circle(x, k.y + 12.0, 8.0, knob);
                let ink = if on && enabled { p.text } else { p.text2 };
                ui.text(if on { "On" } else { "Off" }, rect(k.right() + 8.0, k.y, 28.0, 24.0), Font::Small, ink, LEFT);
                ui.ring(id, r, 8.0);
            }
            hit
        })
    }
    pub fn link(&mut self, id: Id, x: f32, y: f32, label: &str) -> (bool, f32) {
        let (hit, r) = self.ui.link(id, x, y, label, Font::Small);
        (hit, r.right())
    }

    /// A tinted note across the page. Returns its height and whether its button was clicked.
    pub fn banner(&mut self, at: Rect, tone: Tone, title: &str, body: &str, button: Option<(Id, &str)>) -> (f32, bool) {
        let bw = button.map_or(0.0, |b| self.ui.button_w(b.1) + 16.0);
        let tw = at.w - 72.0 - bw;
        let bh = self.height(body, Font::Small, tw);
        let h = (56.0 + bh).max(64.0);
        let r = rect(at.x, at.y, at.w, h);
        let i = match tone {
            Tone::Plain => Icon::Info,
            Tone::Good => Icon::Check,
            _ => Icon::Warn,
        };
        self.ui.c.fill_round(r, 12.0, tone.back());
        self.ui.c.stroke_round(r, 12.0, tone.ink().alpha(72), 1.0);
        self.ui.c.fill_circle(r.x + 30.0, r.y + 30.0, 14.0, tone.ink().alpha(40));
        self.icon(i, r.x + 30.0, r.y + 30.0, 15.0, tone.ink());
        let ink = if tone == Tone::Plain { self.p.text } else { tone.ink() };
        self.text(title, rect(r.x + 56.0, r.y + 14.0, tw, 22.0), Font::Bold, ink);
        self.para(body, r.x + 56.0, r.y + 38.0, tw, self.p.text2);
        let hit = button.is_some_and(|(id, label)| {
            self.button(id, r.right() - bw, r.y + (h - 32.0) / 2.0, label, Kind::Normal, true).0
        });
        (h, hit)
    }

    /// A card with a title and text at the left and room for one control at the right. Returns the card.
    fn row_card(&mut self, x: f32, y: f32, w: f32, title: &str, body: &str, control: f32) -> Rect {
        let tw = w - 40.0 - control - 24.0;
        let h = (62.0 + self.height(body, Font::Small, tw)).max(84.0);
        let r = rect(x, y, w, h);
        self.ui.card(r);
        self.text(title, rect(x + 20.0, y + 16.0, tw, 22.0), Font::Bold, self.p.text);
        self.para(body, x + 20.0, y + 42.0, tw, self.p.text2);
        r
    }

    // ---- the window ----

    pub fn draw(&mut self, up: &mut update::Updater) {
        let (w, h) = (self.ui.w, self.ui.h);
        let blocked = self.m.busy.is_some();
        self.ui.block_page(blocked);
        self.sidebar(rect(0.0, 0.0, SIDE_W, h), up);
        let main = rect(SIDE_W, 0.0, w - SIDE_W, h);
        let m = self.m;
        match &m.cur {
            _ if m.settings_open => self.settings(main, up),
            None => self.empty(main),
            Some(c) => self.game(c, main),
        }
        self.toast();
        if blocked {
            self.busy();
        }
    }

    fn sidebar(&mut self, r: Rect, up: &mut update::Updater) {
        let (m, p) = (self.m, self.p);
        self.ui.c.fill_rect(r, side());
        self.ui.c.fill_rect(rect(r.right() - 1.0, 0.0, 1.0, r.h), p.border);
        self.ui.c.fill_round(rect(20.0, 18.0, 26.0, 26.0), 8.0, p.accent);
        self.icon(Icon::Spark, 33.0, 31.0, 15.0, p.on_accent);
        self.text("Surreal", rect(56.0, 16.0, 80.0, 30.0), Font::Heading, p.text);
        // Also while it downloads, and when that failed.
        if update::pill(self.ui, id::UPDATE_PILL, 136.0, 15.0, up) == 0.0 {
            self.ui.text(base::VERSION, rect(130.0, 16.0, r.w - 150.0, 30.0), Font::Small, p.text3, RIGHT);
        }

        let mut search = m.search.clone();
        let o = TextBox { hint: "Search games", ..Default::default() };
        if self.ui.text_box(id::SEARCH, rect(16.0, 60.0, r.w - 32.0, 36.0), &mut search, o).is_some() {
            self.act(move |m| m.search = search);
        }

        let list = rect(0.0, 108.0, r.w, r.h - 108.0 - 56.0);
        let mut picked = None;
        let v = View { m, ui: &mut *self.ui, acts: &mut *self.acts, p };
        // The closure needs the ui it is called with, so the view is rebuilt inside.
        let acts = &mut *v.acts;
        v.ui.scroll(id::SIDEBAR, list, |ui, r| {
            let mut v = View { m, ui, acts, p };
            v.games(r, &mut picked)
        });
        if let Some(i) = picked {
            self.act(move |m| {
                m.settings_open = false;
                m.select(i);
            });
        }

        self.ui.divider(0.0, r.h - 57.0, r.w - 1.0);
        let half = (r.w - 24.0) / 2.0;
        if self.ui.button(id::ADD, rect(8.0, r.h - 44.0, half, 32.0), "Add game", Kind::Normal) {
            self.act(Main::add_game);
        }
        let b = rect(16.0 + half, r.h - 44.0, half, 32.0);
        let kind = if m.settings_open { Kind::Primary } else { Kind::Normal };
        if self.ui.button(id::SETTINGS, b, "Settings", kind) {
            self.act(|m| {
                m.settings_open = !m.settings_open;
                m.to_top = true;
            });
        }
    }

    fn games(&mut self, r: Rect, picked: &mut Option<usize>) -> f32 {
        const GROUPS: [&str; 6] =
            ["Unreal Engine 5", "Unreal Engine 4", "Unity", "Frostbite", "RE Engine", "Other games"];
        let (m, p) = (self.m, self.p);
        let mut y = r.y;
        let mut last = usize::MAX;
        for (i, g) in m.games.iter().enumerate() {
            if !m.search.trim().is_empty() && !base::contains_i(&g.name, m.search.trim()) {
                continue;
            }
            let group = games::game_group(g).min(5);
            if group != last {
                y += if last == usize::MAX { 4.0 } else { 14.0 };
                self.ui.text(GROUPS[group], rect(20.0, y, r.w - 40.0, 18.0), Font::Small, p.text3, LEFT);
                y += 24.0;
                last = group;
            }
            let row = rect(8.0, y, r.w - 16.0, 52.0);
            y += 54.0;
            let id = id::GAMES + i as Id;
            if self.ui.click(id, row) {
                *picked = Some(i);
            }
            if !self.ui.painting() || !self.ui.is_visible(row) {
                continue;
            }
            let chosen = m.sel == Some(i) && !m.settings_open;
            if chosen {
                self.ui.c.fill_round(row, 8.0, selected_row());
                self.ui.c.fill_round(rect(8.0, row.y + 14.0, 3.0, 24.0), 1.5, p.accent);
            } else if self.ui.hovered(id) {
                self.ui.c.fill_round(row, 8.0, p.surface3);
            }
            self.ui.ring(id, row, 8.0);
            let art = if g.art_capsule.is_empty() { &g.art_hero } else { &g.art_capsule };
            let tile = rect(20.0, row.y + 13.0, 56.0, 26.0);
            m.art.borrow_mut().draw(&mut self.ui.c, art, &g.name, tile, false);
            if art.is_empty() {
                let first: String = g.name.chars().next().map(|c| c.to_uppercase().collect()).unwrap_or("?".into());
                self.ui.text(&first, tile, Font::Bold, appkit::theme::rgb(0xFFFFFF), CENTER);
            }
            self.cut(&g.name, rect(88.0, row.y + 7.0, r.w - 104.0, 20.0), Font::Bold, p.text);
            let store = match games::store_text(g) {
                "" => "Added by you",
                s => s,
            };
            let meta = format!("{}  \u{B7}  {store}", m.kinds.get(i).map_or("", String::as_str));
            let mw = self.width(&meta, Font::Small).min(r.w - 128.0);
            self.cut(&meta, rect(88.0, row.y + 27.0, mw, 18.0), Font::Small, p.text3);
            let (sx, sy) = (88.0 + mw + 12.0, row.y + 36.0);
            let mark = match m.status.get(i).copied().unwrap_or(0) {
                _ if !g.anticheat.is_empty() => Some((Icon::Shield, p.text3, format!("Anti-cheat: {}", g.anticheat))),
                2 => Some((Icon::Check, p.success, "Verified in the game".to_string())),
                3 => Some((Icon::Warn, p.warning, "A setting was overridden".to_string())),
                1 => {
                    self.ui.c.fill_circle(sx, sy, 3.5, p.accent);
                    None
                }
                _ => None,
            };
            if let Some((i, ink, _)) = &mark {
                self.icon(*i, sx, sy, 12.0, *ink);
            }
            let status = mark.map_or(String::new(), |m| m.2);
            let applied = m.status.get(i) == Some(&1);
            self.ui.tip(&match (status.as_str(), applied) {
                ("", false) => g.name.clone(),
                ("", true) => format!("{}\nApplied, not checked yet", g.name),
                (s, _) => format!("{}\n{s}", g.name),
            });
        }
        if m.games.is_empty() {
            let (a, b) = if m.scanning {
                ("Looking for games", m.scan_text.as_str())
            } else {
                ("No games found yet", "Select Add game and pick the game's program file.")
            };
            self.text(a, rect(20.0, y + 12.0, r.w - 40.0, 20.0), Font::Bold, p.text2);
            y += 34.0 + self.para(b, 20.0, y + 34.0, r.w - 40.0, p.text3);
        }
        y - r.y + 12.0
    }

    fn empty(&mut self, r: Rect) {
        let (m, p) = (self.m, self.p);
        let (cx, cy) = (r.x + r.w / 2.0, r.h / 2.0 - 40.0);
        self.ui.c.fill_circle(cx, cy - 30.0, 28.0, p.accent_dim);
        self.icon(Icon::Search, cx, cy - 30.0, 24.0, p.accent);
        let (title, text) = if m.scanning {
            ("Looking for games", m.scan_text.as_str())
        } else if m.games.is_empty() {
            (
                "No games found yet",
                "Surreal looks for Unreal Engine, Unity, Frostbite and RE Engine games in Steam, Epic Games, GOG, the \
                 Xbox app and the EA app. Select Add game and pick any game's program file.",
            )
        } else {
            ("Pick a game", "Choose a game on the left to see what Surreal can fix and upgrade.")
        };
        self.ui.text(title, rect(r.x, cy + 14.0, r.w, 28.0), Font::Title, p.text, CENTER);
        let style = appkit::canvas::Style { align: appkit::canvas::Align::Center, ..appkit::canvas::WRAP };
        self.ui.text(text, rect(cx - 260.0, cy + 48.0, 520.0, 60.0), Font::Body, p.text2, style);
        if m.games.is_empty() && !m.scanning {
            let w = self.ui.button_w("Add game") + self.ui.button_w("Look again") + 8.0;
            let (add, x) = self.button(id::ADD + 1000, cx - w / 2.0, cy + 118.0, "Add game", Kind::Primary, true);
            if add {
                self.act(Main::add_game);
            }
            if self.button(id::RESCAN + 1000, x, cy + 118.0, "Look again", Kind::Normal, true).0 {
                self.act(Main::scan);
            }
        }
    }

    // ---- a game ----

    fn game(&mut self, c: &Current, r: Rect) {
        let m = self.m;
        let pending = m.pending;
        self.head(c, rect(r.x, 0.0, r.w, HEAD_H));
        self.tabs(c, rect(r.x, HEAD_H, r.w, TABS_H));
        let bar_h = if pending > 0 { 72.0 } else { 32.0 };
        let top = HEAD_H + TABS_H;
        let view = rect(r.x, top, r.w, r.h - top - bar_h);
        let (p, acts) = (self.p, &mut *self.acts);
        self.ui.scroll(id::PAGE, view, |ui, r| {
            let mut v = View { m, ui, acts, p };
            let (x, w) = (r.x + PAD, (r.w - 2.0 * PAD).min(1040.0));
            let mut y = r.y + 20.0;
            y += v.profile(c, x, y, w);
            y = pages::draw(&mut v, c, x, y, w);
            y - r.y + 24.0
        });

        let bar = rect(r.x, r.h - bar_h, r.w, bar_h);
        self.ui.c.fill_rect(bar, if pending > 0 { self.p.surface } else { self.p.bg });
        self.ui.divider(bar.x, bar.y, bar.w);
        if pending == 0 {
            let s = format!("Portable  \u{B7}  Saved in {}", base::no_slash(&base::app_dir()));
            self.cut(&s, rect(bar.x + PAD, bar.y, bar.w - 2.0 * PAD, bar.h), Font::Small, self.p.text3);
            return;
        }
        self.ui.c.fill_circle(bar.x + PAD + 12.0, bar.y + 36.0, 13.0, self.p.accent_dim);
        let n = pending.min(99).to_string();
        self.ui.text(&n, rect(bar.x + PAD - 3.0, bar.y, 30.0, 72.0), Font::Bold, self.p.accent_hi, CENTER);
        let s = format!("{pending} {} not applied yet", if pending == 1 { "change" } else { "changes" });
        let tw = bar.w - 340.0;
        self.text(&s, rect(bar.x + PAD + 36.0, bar.y + 15.0, tw, 22.0), Font::Bold, self.p.text);
        let s = if m.running {
            "Close the game to apply. Settings take effect at the next start."
        } else {
            "Takes effect next time the game starts. A backup is made first."
        };
        self.text(s, rect(bar.x + PAD + 36.0, bar.y + 37.0, tw, 20.0), Font::Small, self.p.text3);
        let b = rect(bar.right() - PAD - 96.0, bar.y + 20.0, 96.0, 32.0);
        if self.ui.enabled(!m.running, |ui| ui.button(id::APPLY, b, "Apply", Kind::Primary)) {
            self.act(|m| m.apply(false));
        }
        if self.ui.button(id::DISCARD, b.moved(-104.0, 0.0), "Discard", Kind::Normal) {
            self.act(Main::discard);
        }
    }

    fn head(&mut self, c: &Current, r: Rect) {
        let (m, p, g) = (self.m, self.p, &c.game);
        if self.ui.painting() {
            let art = if g.art_hero.is_empty() { &g.art_capsule } else { &g.art_hero };
            m.art.borrow_mut().draw(&mut self.ui.c, art, &g.name, r, true);
        }
        let label = match (m.running, m.pending > 0) {
            (true, _) => "Running",
            (_, true) => "Apply & Play",
            _ => "Play",
        };
        let pw = self.ui.button_w(label) + 12.0;
        let play = rect(r.right() - PAD - pw, r.bottom() - 52.0, pw, 32.0);
        if self.ui.enabled(!m.running, |ui| ui.button(id::PLAY, play, label, Kind::Primary)) {
            self.act(|m| if m.pending > 0 { m.apply(true) } else { m.play() });
        }
        let fw = self.ui.button_w("Open folder");
        let folder = rect(play.x - 8.0 - fw, play.y, fw, 32.0);
        if self.ui.enabled(!g.config_dir.is_empty(), |ui| ui.button(id::FOLDER, folder, "Open folder", Kind::Normal)) {
            self.act(Main::open_config_folder);
        }
        self.ui.tip("The folder with the game's settings files.");

        let tw = folder.x - r.x - PAD - 16.0;
        self.cut(&g.name, rect(r.x + PAD, r.bottom() - 72.0, tw, 34.0), Font::Big, p.text);
        let mut meta = vec![if g.unreal() {
            format!("Unreal Engine {}{}", g.ver_text(), if g.ver_guessed { " (estimated)" } else { "" })
        } else {
            games::engine_name(g)
        }];
        let store = games::store_text(g);
        if !store.is_empty() {
            meta.push(store.into());
        }
        meta.push(if g.anticheat.is_empty() { "No anti-cheat".into() } else { g.anticheat.clone() });
        let last = match g.engine {
            Engine::Unreal if g.config_confirmed => "Settings folder found",
            Engine::Unreal => "Settings folder not confirmed",
            Engine::Unity => m.unity_files,
            _ if crate::engines::ishimura_game(g) => {
                if c.ishimura.installed {
                    "Ishimura Patch installed"
                } else {
                    "Ishimura Patch not installed"
                }
            }
            _ if !catalog::engine_has_tweaks(g) => "Stutter check and tools only",
            _ => "",
        };
        if !last.is_empty() {
            meta.push(last.into());
        }
        let r = rect(r.x + PAD, r.bottom() - 34.0, tw, 20.0);
        self.cut(&meta.join("   \u{B7}   "), r, Font::Small, p.text2);
    }

    /// The profiles with a line about the chosen one. Returns the height, with the space below.
    fn profile(&mut self, c: &Current, x: f32, y: f32, w: f32) -> f32 {
        let g = &c.game;
        if !g.unreal() && !catalog::engine_has_tweaks(g) {
            return 0.0;
        }
        let now = catalog::detect_profile(&c.selection, g, &c.caps);
        let choices: &[Profile] = if g.unreal() {
            &[Profile::Game, Profile::Fixes, Profile::Recommended, Profile::Max]
        } else {
            &[Profile::Game, Profile::Recommended]
        };
        let mut labels: Vec<&str> = choices.iter().map(|p| p.name()).collect();
        let sel = choices.iter().position(|&p| p == now).unwrap_or_else(|| {
            if now == Profile::Custom {
                labels.push("Custom");
                labels.len() - 1
            } else {
                1
            }
        });
        let text = match now {
            Profile::Game if c.my.have && !c.my_state.surreal && c.my_state.mine_off => {
                "The game's own settings. Your saved lines are switched off: see My setup."
            }
            Profile::Game if c.my.have && !c.my_state.surreal => {
                "My setup is in the game. Pick a profile to use Surreal's settings instead."
            }
            Profile::Game if c.my_now > 0 => {
                "The game's own settings plus the lines already in its files. My setup can save and compare them."
            }
            Profile::Game => "The game exactly as it shipped.",
            Profile::Custom => "Your own mix. Pick a profile to start again from it.",
            _ if g.engine == Engine::Unity => {
                "Stutter and input-lag fixes. Visuals unchanged. Experimental options stay off."
            }
            _ if !g.unreal() => {
                "Smoother frame pacing and an even frame-rate cap. Visuals unchanged except motion blur off."
            }
            Profile::Fixes => "Stutter fixes and the effects most people turn off. Visuals otherwise unchanged.",
            Profile::Recommended => {
                "Fixes plus quality and lighting upgrades that are worth their cost on a modern PC."
            }
            Profile::Max => "Everything at its highest, including settings past the game's menus. Costs frame rate.",
        };
        let r = rect(x, y, self.seg_w(&labels), SEG_H);
        if let Some(i) = self.ui.segmented(id::PROFILE, r, &labels, sel)
            && let Some(&p) = choices.get(i)
        {
            self.act(move |m| m.set_profile(p));
        }
        SEG_H + 8.0 + self.para(text, x, y + SEG_H + 8.0, w, self.p.text2) + 18.0
    }

    fn tabs(&mut self, c: &Current, r: Rect) {
        let (m, p) = (self.m, self.p);
        self.ui.divider(r.x, r.bottom() - 1.0, r.w);
        let shown: Vec<(usize, Tab)> = Tab::ALL.into_iter().enumerate().filter(|t| t.1.shown(&c.game)).collect();
        // Name, how many settings are on, and a dot for changes that wait.
        let parts: Vec<(f32, Option<(String, bool)>)> = shown
            .iter()
            .map(|(_, t)| {
                let w = self.width(t.name(), Font::Bold);
                match t {
                    Tab::Cat(cat) => {
                        let (n, changed) = m.counts[*cat as usize];
                        let s = n.to_string();
                        (w + 5.0 + self.width(&s, Font::Small) + if changed { 9.0 } else { 0.0 }, Some((s, changed)))
                    }
                    _ => (w, None),
                }
            })
            .collect();
        let need: f32 = parts.iter().map(|t| t.0).sum();
        let pad = ((r.w - 2.0 * PAD - need) / (2 * shown.len()) as f32).clamp(4.0, 12.0);
        let mut x = r.x + PAD - pad;
        for ((i, tab), (w, cat)) in shown.into_iter().zip(parts) {
            let t = rect(x, r.y, w + 2.0 * pad, r.h);
            x = t.right();
            let id = id::TABS + i as Id;
            if self.ui.click(id, t) {
                self.act(move |m| m.go(tab));
            }
            let on = m.tab == tab;
            let ink = if on || self.ui.hovered(id) { p.text } else { p.text2 };
            let nw = self.width(tab.name(), Font::Bold);
            self.text(tab.name(), rect(t.x + pad, t.y, nw, t.h), Font::Bold, ink);
            if let Some((n, changed)) = cat {
                let sw = self.width(&n, Font::Small);
                self.text(&n, rect(t.x + pad + nw + 5.0, t.y + 1.0, sw, t.h), Font::Small, p.text3);
                if changed {
                    self.ui.c.fill_circle(t.right() - pad - 3.0, t.y + 18.0, 3.0, p.accent);
                }
            }
            if on {
                self.ui.c.fill_round(
                    rect(t.x + pad - 2.0, t.bottom() - 3.0, t.w - 2.0 * pad + 4.0, 3.0),
                    1.5,
                    p.accent,
                );
            }
            self.ui.ring(id, t.inset_xy(0.0, 6.0), 6.0);
        }
    }

    // ---- over the page ----

    fn toast(&mut self) {
        let Some(t) = &self.m.toast else { return };
        let area = rect(SIDE_W, 0.0, self.ui.w - SIDE_W, self.ui.h);
        let w = (self.width(&t.text, Font::Body) + 104.0).min(560.0);
        let th = self.height(&t.text, Font::Body, w - 104.0);
        let h = (th + 26.0).max(48.0);
        let bar = if self.m.pending > 0 && !self.m.settings_open { 72.0 } else { 32.0 };
        let r = rect(area.right() - PAD - w, area.h - bar - 16.0 - h, w, h);
        // Takes the clicks meant for it, so nothing under it answers.
        if self.ui.click(id::TOAST, r) {
            self.act(Main::hide_toast);
        }
        self.ui.tip("Select to hide this message.");
        self.ui.c.fill_round(r, 10.0, self.p.surface3);
        self.ui.c.stroke_round(r, 10.0, self.p.control, 1.0);
        self.ui.ring(id::TOAST, r, 10.0);
        let i = if t.tone == Tone::Good { Icon::Check } else { Icon::Warn };
        self.icon(i, r.x + 24.0, r.y + h / 2.0, 14.0, t.tone.ink());
        let at = rect(r.x + 46.0, r.y + (h - th) / 2.0, w - 104.0, th);
        self.ui.paragraph(&t.text, at, Font::Body, self.p.text);
        let (cx, cy) = (r.right() - 24.0, r.y + h / 2.0);
        for (a, b) in [(-4.0, 4.0), (4.0, -4.0)] {
            self.ui.c.line((cx - 4.0, cy + a), (cx + 4.0, cy + b), self.p.text2, 1.5);
        }
    }

    fn busy(&mut self) {
        let (m, p) = (self.m, self.p);
        let Some(b) = &m.busy else { return };
        let bh = self.height(&b.body, Font::Body, 464.0);
        let acts = &mut *self.acts;
        self.ui.panel(id::CANCEL + 1000, 520.0, 208.0 + bh, |ui, r| {
            let mut v = View { m, ui, acts, p };
            let (x, w) = (r.x + 28.0, r.w - 56.0);
            v.text(&b.title, rect(x, r.y + 24.0, w, 30.0), Font::Title, p.text);
            v.ui.paragraph(&b.body, rect(x, r.y + 64.0, w, 0.0), Font::Body, p.text2);
            let y = r.y + 64.0 + bh + 24.0;
            v.ui.progress(rect(x, y, w, 6.0), b.part.max(0.0) as f32);
            v.cut(&b.detail, rect(x, y + 14.0, w, 20.0), Font::Small, p.text3);
            let label = if b.canceled { "Canceling" } else { "Cancel" };
            let bw = v.ui.button_w(label);
            if v.button(id::CANCEL, r.right() - 28.0 - bw, y + 48.0, label, Kind::Normal, !b.canceled).0 {
                v.act(Main::cancel_busy);
            }
        });
    }

    // ---- Settings ----

    fn settings(&mut self, r: Rect, up: &mut update::Updater) {
        let (m, p, acts) = (self.m, self.p, &mut *self.acts);
        self.ui.scroll(id::PAGE + 2, r, |ui, r| {
            let mut v = View { m, ui, acts, p };
            v.settings_page(rect(r.x + PAD, r.y, (r.w - 2.0 * PAD).min(1040.0), r.h), up)
        });
    }

    fn settings_page(&mut self, r: Rect, up: &mut update::Updater) -> f32 {
        let (m, p) = (self.m, self.p);
        let (x, w) = (r.x, r.w);
        let mut y = r.y + 24.0;
        self.text("Settings", rect(x, y, w, 34.0), Font::Title, p.text);
        y += 48.0;

        // Appearance
        let hint = "Size of all text and of the window. Surreal always opens at this size; dragging its width resizes \
                    everything until it closes.";
        let lw = self.width("Text size", Font::Body).max(self.width("Theme", Font::Body));
        let hx = x + 20.0 + lw + 16.0;
        let hh = self.height(hint, Font::Small, x + w - 20.0 - hx);
        let card = rect(x, y, w, 158.0 + hh);
        self.ui.card(card);
        self.text("Appearance", rect(x + 20.0, y + 16.0, 300.0, 22.0), Font::Bold, p.text);
        let ry = y + 50.0;
        self.text("Theme", rect(x + 20.0, ry, lw, SEG_H), Font::Body, p.text2);
        let tw = self.seg_w(&appkit::theme::Mode::LABELS);
        if let Some(mode) = self.ui.theme_choice(id::THEME, rect(hx, ry, tw, SEG_H)) {
            self.act(move |m| m.set_look(mode, appkit::theme::text_size()));
        }
        self.text("Dark is the default.", rect(hx + tw + 12.0, ry, 200.0, SEG_H), Font::Small, p.text3);
        let ry = ry + SEG_H + 16.0;
        self.text("Text size", rect(x + 20.0, ry, lw, SEG_H), Font::Body, p.text2);
        if let Some(t) = self.ui.text_size_choice(id::TEXT_SIZE, rect(hx, ry, 340.0, SEG_H)) {
            self.act(move |m| m.set_look(appkit::theme::mode(), t));
        }
        if self.button(id::SIZE_RESET, hx + 356.0, ry, "Reset window size", Kind::Normal, true).0 {
            self.act(|m| m.set_look(appkit::theme::mode(), appkit::theme::text_size()));
        }
        self.ui.tip("Puts the window back to its size for this text size.");
        self.para(hint, hx, ry + SEG_H + 8.0, x + w - 20.0 - hx, p.text2);
        y = card.bottom() + 12.0;

        // Settings copy
        let copy = m.home.copy.as_ref().map(|c| c.display().to_string());
        let body = match &copy {
            None => {
                "Off. Surreal keeps everything in its own folder; deleting the folder removes it completely.".into()
            }
            Some(c) => format!(
                "A copy of your choices is kept in {c} each time they change, so it survives deleting the Surreal folder."
            ),
        };
        let bw = self.ui.button_w("Change...");
        let c = self.row_card(x, y, w, "Settings copy", &body, bw);
        if self.button(id::COPY, c.right() - 20.0 - bw, c.y + (c.h - 32.0) / 2.0, "Change...", Kind::Normal, true).0 {
            self.act(Main::change_copy);
        }
        y = c.bottom() + 12.0;

        // The normal version's choices
        let bw = self.ui.button_w("Copy from Surreal...");
        let body = "Copies your choices for each game from the Surreal you use now. Its files are only read, never changed, \
                    and nothing is written into your games until you apply here.";
        let c = self.row_card(x, y, w, "Choices from the normal version", body, bw);
        let b = (c.right() - 20.0 - bw, c.y + (c.h - 32.0) / 2.0);
        if self.button(id::IMPORT, b.0, b.1, "Copy from Surreal...", Kind::Normal, !m.scanning).0 {
            self.act(Main::import_normal);
        }
        y = c.bottom() + 12.0;

        // Games
        let n = m.games.len();
        let body = format!(
            "{n} {} found in Steam, Epic Games, GOG, the Xbox app, the EA app and your own list.",
            if n == 1 { "game" } else { "games" }
        );
        let label = if m.scanning { "Looking..." } else { "Look again" };
        let bw = self.ui.button_w(label);
        let c = self.row_card(x, y, w, "Games", &body, bw);
        if self.button(id::RESCAN, c.right() - 20.0 - bw, c.y + (c.h - 32.0) / 2.0, label, Kind::Normal, !m.scanning).0
        {
            self.act(Main::scan);
        }
        y = c.bottom() + 12.0;

        // Updates
        let c = rect(x, y, w, update::UPDATE_ROW_H + 16.0);
        self.ui.card(c);
        update::row(self.ui, id::UPDATES, rect(c.x + 4.0, c.y + 8.0, c.w - 8.0, update::UPDATE_ROW_H), up);
        y = c.bottom() + 12.0;

        // About
        let top = format!(
            "Surreal {} (Rust preview), portable: everything it keeps is in {}.\nA rebuild of Surreal that runs next to \
             the normal version. It doesn't touch games the normal version has changed.\nDeveloped by EeK9X. License: \
             GPL-3.0 \u{B7} \u{A9} 2026 EeK9X.",
            base::VERSION,
            base::no_slash(base::data_dir())
        );
        let credits = "The in-game check downloads UE4SS and the stutter check downloads PresentMon (both MIT license) from \
                       GitHub when you use them. The stutter check asks for administrator rights because Windows only \
                       lets administrators read frame timing; everything else works without them. SCSKiller, UUU, \
                       Ishimura Patch and REFramework are separate apps.\nSettings come from Epic's and Unity's \
                       documentation, the engine source and community findings (Digital Foundry, the Ishimura Patch, the \
                       21 Sacraments Patch).";
        let tw = w - 40.0;
        let (th, ch) = (self.height(&top, Font::Small, tw), self.height(credits, Font::Small, tw));
        let c = rect(x, y, w, 42.0 + th + 6.0 + 48.0 + 6.0 + ch + 18.0);
        self.ui.card(c);
        self.text("About", rect(x + 20.0, y + 16.0, tw, 22.0), Font::Bold, p.text);
        self.para(&top, x + 20.0, y + 42.0, tw, p.text2);
        let ly = y + 48.0 + th;
        if self.link(id::KOFI, x + 20.0, ly, "Support me on Ko-fi: ko-fi.com/eek9x").0 {
            appkit::sys::open("https://ko-fi.com/eek9x");
        }
        self.ui.tip("Opens ko-fi.com/eek9x in your browser.");
        if self.link(id::SOURCE, x + 20.0, ly + 24.0, "Source code: github.com/EeK9X/Surreal").0 {
            appkit::sys::open("https://github.com/EeK9X/Surreal");
        }
        self.ui.tip("Opens Surreal's GitHub page in your browser.");
        self.para(credits, x + 20.0, ly + 54.0, tw, p.text2);
        y = c.bottom() + 12.0;

        // Uninstall
        let bw = self.ui.button_w("Uninstall Surreal...");
        let body = "Takes Surreal out of your games and removes it. You can keep your choices.";
        let c = self.row_card(x, y, w, "Uninstall", body, bw);
        let b = (c.right() - 20.0 - bw, c.y + (c.h - 32.0) / 2.0);
        if self.button(id::UNINSTALL, b.0, b.1, "Uninstall Surreal...", Kind::Danger, true).0 {
            self.act(Main::uninstall);
        }
        y = c.bottom() + 24.0;
        y - r.y
    }
}

/// The answer of a text box that keeps its text in the settings.
pub fn changed(e: Option<TextEvent>) -> bool {
    e == Some(TextEvent::Changed)
}

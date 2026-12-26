//! The tabs of the selected game.

use appkit::canvas::{Canvas, Font, LEFT, RIGHT};
use appkit::geom::{Rect, rect};
use appkit::ui::{Id, Kind, TextBox};

use crate::app::Main;
use crate::base;
use crate::catalog;
use crate::engines;
use crate::look::{Icon, Tone};
use crate::measure;
use crate::state::{self, Current};
use crate::tools;
use crate::types::*;
use crate::views::{SEG_H, Tab, View, changed, id};

/// Draws the open tab from `y` on and returns where it ends.
pub fn draw(v: &mut View, c: &Current, x: f32, y: f32, w: f32) -> f32 {
    let at = At { x, y, w };
    match v.m.tab {
        Tab::Overview if c.game.unreal() => overview(v, c, at),
        Tab::Overview => overview_other(v, c, at),
        Tab::MySetup => my_setup(v, c, at),
        Tab::Cat(cat) => category(v, c, at, cat),
        Tab::Verify => verify(v, c, at),
        Tab::Tools => tool_page(v, c, at),
        Tab::Advanced => advanced(v, c, at),
    }
}

/// Where the next card goes.
struct At {
    x: f32,
    y: f32,
    w: f32,
}
impl At {
    fn banner(&mut self, v: &mut View, tone: Tone, title: &str, body: &str, button: Option<(Id, &str)>) -> bool {
        let (h, hit) = v.banner(rect(self.x, self.y, self.w, 0.0), tone, title, body, button);
        self.y += h + 12.0;
        hit
    }
    fn card(&mut self, v: &mut View, h: f32) -> Rect {
        let r = rect(self.x, self.y, self.w, h);
        v.ui.card(r);
        self.y += h + 12.0;
        r
    }
}

fn many(n: usize, one: &str, more: &str) -> String {
    format!("{n} {}", if n == 1 { one } else { more })
}

// ---- how the settings are doing ----

fn counts(r: &Report) -> String {
    let mut s = format!("{} confirmed", r.confirmed);
    for (n, what) in
        [(r.overridden, "overridden"), (r.absent, "not in this game's engine"), (r.unchecked, "not checked")]
    {
        if n > 0 {
            s += &format!("  \u{B7}  {n} {what}");
        }
    }
    s
}

/// One note per tab: the anti-cheat line joins whichever shows.
fn status(v: &mut View, c: &Current, at: &mut At) {
    let (g, r, pending) = (&c.game, &c.report, v.m.pending);
    if !g.unreal() && !catalog::engine_has_tweaks(g) {
        return;
    }
    let mut ac = String::new();
    if !g.anticheat.is_empty() {
        ac = format!(
            "\n{} is in this game, so Surreal only edits its settings files and never loads anything into it.",
            g.anticheat
        );
        if !g.unreal() && g.store == Store::Steam {
            ac += " Steam's Verify integrity of game files can undo the edits: Apply again afterward.";
        }
    }
    let on_verify = v.m.tab == Tab::Verify;
    let report = (!on_verify).then_some((id::VERIFY, "See report"));
    let open = (!on_verify).then_some((id::VERIFY, "Open Verify"));
    let when = base::time_text(c.applied.when);
    let from = format!("From {}, {}: {}.", r.source, base::time_text(r.when), counts(r));

    if g.unreal() && !g.config_confirmed {
        let text = format!(
            "This game hasn't written its settings folder yet. Surreal watches for it while the game runs. Start the \
             game, get to its main menu and close it.{ac}"
        );
        let title = "Start the game once so Surreal can find its settings";
        if at.banner(v, Tone::Warn, title, &text, Some((id::VERIFY, "Start and find it"))) {
            v.act(Main::find_config);
        }
        return;
    }
    if !c.applied.ever && pending == 0 {
        at.banner(
            v,
            Tone::Plain,
            "Nothing of Surreal's in this game",
            &format!(
                "The game runs with {} settings.{ac}",
                if c.my.have && !c.my_state.mine_off { "your own" } else { "its own" }
            ),
            None,
        );
        return;
    }
    if !c.applied.ever {
        let to = match g.engine {
            Engine::Unreal => "into the game's settings",
            Engine::Unity => "into the game's boot.config and its start-up options",
            _ if c.ishimura.installed => "into the game's user.cfg and Ishimura Patch's settings",
            _ => "into the game's user.cfg",
        };
        let what = many(pending, "change is", "changes are");
        let text = format!(
            "{what} selected for this game. Apply writes them {to}; nothing changes until you do. Backups are kept.{ac}"
        );
        at.banner(v, Tone::Plain, "Not applied yet", &text, None);
        return;
    }
    if pending > 0 {
        let title = format!("{} not applied yet", many(pending, "change", "changes"));
        let text = format!(
            "What's in the game now is what you applied on {when}. Apply to update it, or Discard to go back.{ac}"
        );
        at.banner(v, Tone::Plain, &title, &text, None);
        return;
    }
    let (tone, title, text, button) = if !r.ini_intact {
        if g.unreal() {
            let text = "The game rewrote its settings file and dropped Surreal's lines. Turn on Lock the settings file \
                        under Verify and apply again, or turn on the in-game check.";
            (Tone::Bad, "The game removed Surreal's settings".into(), text.into(), open)
        } else {
            let text = "The game's files no longer hold Surreal's lines, usually after a game update. Apply again to put \
                        them back.";
            (Tone::Bad, "A game update replaced Surreal's settings".into(), text.into(), None)
        }
    } else if g.engine == Engine::Frostbite {
        frostbite(c, &when, open)
    } else if !r.have {
        let text = if g.unreal() {
            "Start the game once. When it closes, Surreal checks what actually took effect. For proof right away, run \
             the proof test under Verify."
        } else {
            "Start the game with Play here. When it closes, Surreal reads the game's log to check what took effect."
        };
        (Tone::Good, format!("Applied {when}"), text.into(), open.filter(|_| g.unreal()))
    } else if r.overridden > 0 {
        let title = if g.unreal() {
            format!("{} overridden by the game", many(r.overridden, "setting is", "settings are"))
        } else {
            format!("{} take effect", many(r.overridden, "setting didn't", "settings didn't"))
        };
        let more = match (g.unreal(), c.selection.live) {
            (true, true) => " The in-game check is on; start the game again to re-check.",
            (true, false) => " Turn on the in-game check to set them at the highest priority.",
            _ => " See the report for why.",
        };
        (Tone::Warn, title, format!("{from}{more}"), report)
    } else {
        let title = if g.unreal() { "Verified in the running game" } else { "Checked in the game's log" };
        (Tone::Good, title.into(), from, report)
    };
    if at.banner(v, tone, &title, &format!("{text}{ac}"), button) {
        v.act(|m| m.go(Tab::Verify));
    }
}

type Note = (Tone, String, String, Option<(Id, &'static str)>);

fn frostbite(c: &Current, when: &str, open: Option<(Id, &'static str)>) -> Note {
    match c.proof_result.as_str() {
        "yes" => {
            let text = "The proof test showed that the game reads Surreal's file. Frostbite doesn't report values back, \
                        so this is the check.";
            (Tone::Good, format!("Applied {when}"), text.into(), None)
        }
        "no" => (Tone::Bad, "This game ignores user.cfg".into(), ignored(c), None),
        _ => (
            Tone::Warn,
            "Not confirmed yet".into(),
            "Newer Frostbite games can ignore this file. Run the proof test under Verify to check.".into(),
            open,
        ),
    }
}
fn ignored(c: &Current) -> String {
    let more = if c.ishimura.installed { " Ishimura Patch's settings still apply." } else { "" };
    format!("So the user.cfg settings have no effect. The stutter check and tools still work.{more}")
}

// ---- Overview ----

fn cat_icon(c: Cat) -> Icon {
    match c {
        Cat::Stutter => Icon::Bolt,
        Cat::Clarity => Icon::Eye,
        Cat::Quality => Icon::Spark,
        Cat::Lighting => Icon::Sun,
        Cat::Input => Icon::Target,
    }
}

/// How many settings of each kind are on. A click opens the tab.
fn category_cards(v: &mut View, at: &mut At, cats: &[(Cat, &str)]) {
    const H: f32 = 140.0;
    let n = cats.len().max(3);
    for (i, &(cat, about)) in cats.iter().enumerate() {
        let r = rect(at.x, at.y, at.w, H).column(i, n, 12.0);
        let id = id::CARDS + i as Id;
        if v.ui.click(id, r) {
            v.act(move |m| m.go(Tab::Cat(cat)));
        }
        let p = v.p;
        v.ui.c.fill_round(r, 12.0, if v.ui.hovered(id) { p.surface2 } else { p.surface });
        v.ui.c.stroke_round(r, 12.0, p.border, 1.0);
        v.ui.ring(id, r, 12.0);
        let (on, changed) = v.m.counts[cat as usize];
        v.badge(cat_icon(cat), r.x + 30.0, r.y + 28.0, 14.0, Some(Tone::Plain));
        if changed {
            v.ui.c.fill_circle(r.right() - 18.0, r.y + 18.0, 3.5, p.accent);
        }
        v.text(catalog::cat_name(cat), rect(r.x + 52.0, r.y + 16.0, r.w - 72.0, 24.0), Font::Heading, p.text);
        if on > 0 {
            let s = on.to_string();
            let nw = v.width(&s, Font::Big);
            v.text(&s, rect(r.x + 18.0, r.y + 48.0, nw, 40.0), Font::Big, p.text);
            let unit = if matches!(cat, Cat::Quality | Cat::Lighting) { "changed" } else { "on" };
            v.text(unit, rect(r.x + 24.0 + nw, r.y + 60.0, 60.0, 22.0), Font::Small, p.text2);
        } else {
            v.text("None yet", rect(r.x + 18.0, r.y + 48.0, r.w - 36.0, 40.0), Font::Heading, p.text3);
        }
        v.para(about, r.x + 18.0, r.y + 94.0, r.w - 36.0, p.text3);
    }
    at.y += H + 12.0;
}

struct Fact {
    icon: Icon,
    tone: Option<Tone>,
    title: String,
    text: String,
}
fn fact(icon: Icon, tone: Option<Tone>, title: impl Into<String>, text: impl Into<String>) -> Fact {
    Fact { icon, tone, title: title.into(), text: text.into() }
}

/// A card with a heading and lines of an icon, a title and a detail, in one or two columns.
fn facts(v: &mut View, at: &mut At, title: &str, list: &[Fact], columns: usize, foot: &str) {
    let cw = (at.w - 40.0) / columns as f32;
    let tw = cw - 48.0;
    let rows: Vec<f32> = list
        .chunks(columns)
        .map(|r| r.iter().map(|f| 34.0 + v.height(&f.text, Font::Small, tw)).fold(48.0, f32::max))
        .collect();
    let fh = if foot.is_empty() { 0.0 } else { v.height(foot, Font::Small, at.w - 40.0) + 8.0 };
    let r = at.card(v, 60.0 + rows.iter().sum::<f32>() + fh);
    let p = v.p;
    v.text(title, rect(r.x + 20.0, r.y + 16.0, r.w - 40.0, 24.0), Font::Heading, p.text);
    let mut y = r.y + 52.0;
    for (line, h) in list.chunks(columns).zip(rows) {
        for (i, f) in line.iter().enumerate() {
            let x = r.x + 20.0 + i as f32 * cw;
            v.badge(f.icon, x + 12.0, y + 14.0, 12.0, f.tone);
            v.text(&f.title, rect(x + 36.0, y + 2.0, tw, 20.0), Font::Bold, p.text);
            v.para(&f.text, x + 36.0, y + 22.0, tw, p.text3);
        }
        y += h;
    }
    if !foot.is_empty() {
        v.para(foot, r.x + 20.0, y, r.w - 40.0, p.text3);
    }
}

fn cap(title: &str, has: Option<bool>, yes: &str, no: &str) -> Fact {
    match has {
        Some(true) => fact(Icon::Check, Some(Tone::Good), title, yes),
        Some(false) => fact(Icon::Dash, None, title, no),
        None => fact(Icon::Question, None, title, "Not checked yet"),
    }
}

fn overview(v: &mut View, c: &Current, mut at: At) -> f32 {
    let g = &c.game;
    status(v, c, &mut at);
    let lighting = if g.ue5() {
        "Ray-traced lighting, reflections and detail."
    } else {
        "Ray-traced reflections, shadows and more."
    };
    let cats = [
        (Cat::Stutter, "Shader caching, streaming and memory."),
        (Cat::Clarity, "Lens effects, blur and sharpness."),
        (Cat::Quality, "Shadows, distance and detail past the menus."),
        (Cat::Lighting, lighting),
        (Cat::Input, "Input lag, mouse and startup."),
    ];
    category_cards(v, &mut at, &cats);

    let caps = &c.caps;
    let mut list = vec![cap(
        "Ray tracing built in",
        caps.rt,
        "Shipped with ray tracing: upgrades are possible",
        "Shipped without it: can't be added from outside",
    )];
    if g.ue5() {
        let own = caps.hw_lumen == Some(true);
        let on = if own || catalog::hw_lumen_active(&c.selection, g, caps) { Some(true) } else { caps.hw_lumen };
        list.push(cap("Dynamic lighting (Lumen)", caps.lumen_gi, "The game uses it", "The game doesn't use it"));
        list.push(cap(
            "Ray-traced lighting",
            on,
            if own { "The game already uses it" } else { "Turned on by Surreal" },
            if caps.rt == Some(false) { "Needs ray tracing built in" } else { "Available: turn it on under Lighting" },
        ));
        let old = "Uses older reflections";
        list.push(cap("Dynamic reflections (Lumen)", caps.lumen_refl, "The game uses them", old));
        list.push(cap("High-detail geometry (Nanite)", caps.nanite, "The game uses it", "The game doesn't use it"));
        list.push(cap("High-detail shadows", caps.vsm, "The game uses them", "Uses classic shadows"));
    } else {
        let title = "Dynamic lighting and high-detail geometry";
        list.push(cap(title, Some(false), "", "Unreal Engine 5 only"));
    }
    let foot = if caps.source.is_empty() {
        "Not checked yet. Turn on the in-game check under Verify and start the game once; Surreal reads what the game \
         shipped with."
            .to_string()
    } else {
        format!("Checked by {}, {}.", caps.source, base::time_text(caps.when))
    };
    facts(v, &mut at, "Lighting this game can use", &list, 2, &foot);

    let live = c.live.installed;
    let file = match (c.applied.ever, c.report.ini_intact) {
        (true, true) => Some(Tone::Good),
        (true, false) => Some(Tone::Warn),
        _ => None,
    };
    let list = [
        fact(
            Icon::Lock,
            file,
            format!("Settings file, {}", if c.selection.lock_file { "locked after writing" } else { "not locked" }),
            "The game's last settings layer. Beats its presets and menus.",
        ),
        fact(
            Icon::Shield,
            (c.selection.device_profile && c.applied.ever).then_some(Tone::Good),
            if c.selection.device_profile { "Second settings layer" } else { "Second settings layer (off)" },
            "Ranks above the settings file, for games that set the same values themselves.",
        ),
        fact(
            Icon::Target,
            live.then_some(if c.live_error.is_empty() { Tone::Good } else { Tone::Warn }),
            if live { "In-game check (on)" } else { "In-game check" },
            if !g.anticheat.is_empty() {
                "Not available with anti-cheat.".to_string()
            } else if !live {
                "Off. Turn it on under Verify for the strongest guarantee.".into()
            } else if c.live_error.is_empty() {
                "Sets every value inside the game at the highest priority and reads it back each start.".into()
            } else {
                format!("The helper reported a problem: {}", c.live_error)
            },
        ),
    ];
    facts(v, &mut at, "How settings reach the game", &list, 1, "");
    at.y
}

fn overview_other(v: &mut View, c: &Current, mut at: At) -> f32 {
    let g = &c.game;
    status(v, c, &mut at);
    let (mut cats, mut missing) = (Vec::new(), Vec::new());
    for cat in Cat::ALL {
        if catalog::tab_count_for(g, cat) == 0 {
            missing.push(catalog::cat_name(cat));
            continue;
        }
        cats.push((
            cat,
            match (g.engine, cat) {
                (Engine::Unity, Cat::Stutter) => "Processor load and graphics mode.",
                (Engine::Unity, _) => "Fullscreen mode and which screen the game opens on.",
                (_, Cat::Stutter) if c.ishimura.installed => "Frame pacing, frame-rate cap and Ishimura Patch.",
                (_, Cat::Stutter) => "Frame pacing and frame-rate cap.",
                (_, Cat::Clarity) => "Motion blur.",
                _ => "Triple buffering.",
            },
        ));
    }
    if cats.is_empty() {
        let text = "Play for one minute and Surreal counts the hitches, so you can compare driver settings, game updates \
                    or tools like SCSKiller.";
        let r = tool(v, &mut at, Icon::Bolt, "Measure stutter", None, text, true);
        if v.button(id::MEASURE + 1000, r.x + 60.0, r.bottom() - 50.0, "Measure one minute", Kind::Primary, true).0 {
            v.act(|m| {
                m.go(Tab::Verify);
                m.measure();
            });
        }
    } else {
        category_cards(v, &mut at, &cats);
        let text = format!(
            "This game has no settings for {} that Surreal can change. Each engine keeps its settings differently, so \
             Surreal only shows what works for this one.",
            missing.join(", ")
        );
        at.y += v.para(&text, at.x + 4.0, at.y, at.w - 8.0, v.p.text3) + 18.0;
    }

    let good = Some(Tone::Good);
    let mut list = Vec::new();
    match g.engine {
        Engine::Unity => {
            let text = if g.eng_text.is_empty() {
                "Version not found in the game's files.".into()
            } else {
                format!("Version {}, read from the game's files.", g.eng_text)
            };
            list.push(fact(Icon::Info, good, crate::games::engine_name(g), text));
            list.push(if c.unity_log.have && !c.unity_log.api.is_empty() {
                let text = format!("From the game's log, {}.", base::time_text(c.unity_log.when));
                fact(Icon::Spark, good, format!("Last used {}", c.unity_log.api), text)
            } else {
                let text = "Start the game once; Surreal reads its log when it closes.";
                fact(Icon::Spark, None, "Graphics mode not known yet", text)
            });
        }
        Engine::Frostbite => {
            list.push(if v.m.user_cfg {
                fact(Icon::Info, good, "user.cfg is there", "Next to the game's program.")
            } else {
                fact(Icon::Info, None, "No user.cfg yet", "Surreal creates it when you apply.")
            });
            if engines::ishimura_game(g) {
                let ran = c.ishimura.ran || c.ishimura.log.is_empty();
                list.push(if !c.ishimura.installed {
                    let text = "A free community fix for Dead Space stutter. See Tools.";
                    fact(Icon::Tool, None, "Ishimura Patch: not installed", text)
                } else {
                    let text = if c.ishimura.log.is_empty() {
                        "It hasn't run yet.".into()
                    } else if c.ishimura.ran {
                        let (when, n) = (base::time_text(c.ishimura.log_time), c.ishimura.hitches);
                        format!("Loaded last time, {when}. {n} hitches logged.")
                    } else {
                        "It didn't load last time. See Tools.".into()
                    };
                    let tone = if ran { Tone::Good } else { Tone::Warn };
                    fact(Icon::Tool, Some(tone), "Ishimura Patch: installed", text)
                });
            }
        }
        Engine::Re => {
            list.push(if c.reframework {
                fact(Icon::Tool, good, "REFramework: found", "The community mod framework is installed.")
            } else {
                let text = "A free community tool some RE Engine fixes need. See Tools.";
                fact(Icon::Tool, None, "REFramework: not found", text)
            });
            list.push(if c.shader_cache.is_empty() {
                fact(Icon::Bolt, None, "No shader cache yet", "The game makes one on its first start.")
            } else {
                let text = "Rebuild it under Tools if stutter started after a driver or game update.";
                fact(Icon::Bolt, good, "Shader cache found", text)
            });
        }
        _ => {
            let text = "The stutter check and the upscaler list work with any game.";
            list.push(fact(Icon::Info, None, "Not an engine Surreal has fixes for", text));
        }
    }
    list.push(if c.upscalers.is_empty() {
        fact(Icon::Spark, None, "No DLSS, FSR or XeSS files", "The game may use its own upscaler.")
    } else {
        let title = many(c.upscalers.len(), "upscaler file", "upscaler files");
        fact(Icon::Spark, good, title, "Versions are listed under Tools.")
    });
    facts(v, &mut at, "What Surreal found", &list, 1, "");

    let done = c.applied.ever.then_some(Tone::Good);
    let mut list = Vec::new();
    match g.engine {
        Engine::Unity => {
            let text = "Read by the game when it starts. A game update can replace it: Surreal tells you.";
            list.push(fact(Icon::Folder, done, "boot.config in the game's data folder", text));
            let text = "Only when you start the game with Play here. For Steam, copy them from Advanced into the game's \
                        launch options.";
            list.push(fact(Icon::Play, None, "Start-up options", text));
        }
        Engine::Frostbite => {
            let text = "Read by Frostbite at startup. Newer Frostbite games may ignore it: the proof test under Verify \
                        tells you.";
            list.push(fact(Icon::Folder, done, "user.cfg next to the game", text));
            if c.ishimura.installed {
                let text = "Surreal changes only the lines for the options you pick, and puts them back on Restore.";
                list.push(fact(Icon::Tool, done, "Ishimura Patch's settings file", text));
            }
        }
        _ => {
            let text = "Surreal can't safely change this game's settings. It measures stutter and points you to tools \
                        that help.";
            list.push(fact(Icon::Shield, None, "Nothing in the game is changed", text));
        }
    }
    facts(v, &mut at, "Where changes go", &list, 1, "");
    at.y
}

// ---- the settings of a category ----

fn note_of(t: &Tweak) -> String {
    let lines = [
        (flag::COSTLY, "Costs frame rate."),
        (flag::MENU, "Replaces the game's own menu setting."),
        (flag::RISKY, "Can change how the game plays."),
        (flag::LIVE, "Only works inside the running game: turn on the in-game check (Verify) or use UUU (Tools)."),
        (flag::LAG, "Adds a little input lag."),
        (flag::DLSS, "Choose DLSS in the game's menu. With another upscaler, reflections and shadows get grainy."),
        (flag::ARGS, "Only works when you start the game with Play here."),
    ];
    lines.iter().filter(|l| t.flags & l.0 != 0).map(|l| l.1).collect::<Vec<_>>().join(" ")
}

struct Row {
    t: &'static Tweak,
    id: Id,
    usable: bool,
    /// Why it can't be used, or what to know about it.
    note: String,
    why: bool,
    labels: Vec<&'static str>,
    control: f32,
    h: f32,
}

fn category(v: &mut View, c: &Current, mut at: At, cat: Cat) -> f32 {
    let g = &c.game;
    if g.engine == Engine::Frostbite && c.proof_result != "yes" {
        // Newer Frostbite games may ignore the file: say so until the proof test settles it.
        let (tone, title, text, button) = frostbite(c, "", Some((id::VERIFY, "Open Verify")));
        if at.banner(v, tone, &title, &text, button) {
            v.act(|m| m.go(Tab::Verify));
        }
    }
    if cat == Cat::Stutter && g.unreal() {
        let have = !v.m.tools.scs.is_empty();
        let text = "The settings below make the game prepare shaders earlier. SCSKiller goes further: it compiles them \
                    into your driver's cache before you play.";
        let title = "Shader compilation stutter: pre-compile with SCSKiller";
        let label = if have { "Compile now" } else { "Get SCSKiller" };
        if at.banner(v, Tone::Plain, title, text, Some((id::VERIFY, label))) {
            v.act(move |m| if have { m.compile_shaders() } else { m.go(Tab::Tools) });
        }
    }
    if cat == Cat::Lighting && g.unreal() && g.ue_major == 4 && c.caps.rt != Some(true) {
        let text = "Unreal Engine 4 games can only use ray tracing if they were built with it. Surreal turns on every \
                    ray-traced effect the game contains; where it wasn't built in, nothing can add it from outside.";
        at.banner(v, Tone::Plain, "Lighting upgrades depend on what the game shipped with", text, None);
    }
    at.y += 4.0;

    let mut groups: Vec<(&str, Vec<Row>)> = Vec::new();
    let hw = catalog::hw_lumen_active(&c.selection, g, &c.caps);
    for (i, t) in catalog::TWEAKS.iter().enumerate().filter(|(_, t)| t.cat == cat) {
        let a = catalog::tweak_available(t, g, &c.caps);
        if !a.shown {
            continue;
        }
        let needs_hw = t.needs & need::HWRT_LUMEN != 0 && !hw && a.usable;
        let why = if needs_hw { "Needs Ray-traced lighting turned on above.".into() } else { a.why };
        let is_why = !why.is_empty();
        let note = if is_why { why } else { note_of(t) };
        let labels: Vec<&str> = t.choices.iter().map(|c| c.label).collect();
        let control = if is_toggle(t) { 80.0 } else { v.seg_w(&labels) };
        let tw = at.w - 72.0 - control;
        let mut h = 56.0 + v.height(t.desc, Font::Small, tw);
        if !note.is_empty() {
            h += 6.0 + v.height(&note, Font::Small, tw - 20.0);
        }
        let row = Row {
            t,
            id: id::TWEAKS + i as Id * 16,
            usable: a.usable && !needs_hw,
            note,
            why: is_why,
            labels,
            control,
            h: h.max(64.0),
        };
        match groups.iter_mut().find(|g| g.0 == t.group) {
            Some(g) => g.1.push(row),
            None => groups.push((t.group, vec![row])),
        }
    }
    if groups.is_empty() {
        let text = "Nothing in this section applies to this game's engine version.";
        v.text(text, rect(at.x, at.y, at.w, 40.0), Font::Body, v.p.text3);
        at.y += 40.0;
    }
    for (name, rows) in &groups {
        v.label(name, at.x + 4.0, at.y);
        let rt = rows.iter().filter(|r| r.t.needs & (need::RT | need::HWRT_LUMEN) != 0).count();
        if rt > 0 {
            let s = if rt == rows.len() {
                "Needs a ray-tracing graphics card"
            } else {
                "Ray-traced options need a ray-tracing graphics card"
            };
            v.ui.text(s, rect(at.x + at.w - 404.0, at.y, 400.0, 18.0), Font::Small, v.p.text3, RIGHT);
        }
        at.y += 26.0;
        let r = at.card(v, rows.iter().map(|r| r.h).sum());
        let mut y = r.y;
        for (k, row) in rows.iter().enumerate() {
            setting(v, c, row, rect(r.x, y, r.w, row.h));
            y += row.h;
            if k + 1 < rows.len() {
                v.ui.divider(r.x + 20.0, y, r.w - 40.0);
            }
        }
        at.y += 12.0;
    }
    at.y
}

fn is_toggle(t: &Tweak) -> bool {
    t.choices.len() == 2 && t.choices[1].label.eq_ignore_ascii_case("on")
}

fn setting(v: &mut View, c: &Current, row: &Row, r: Rect) {
    let (p, t) = (v.p, row.t);
    let now = catalog::effective_choice(t, &c.selection, &c.game, &c.caps);
    let is_changed = state::tweak_changed(c, t);
    if is_changed {
        v.ui.c.fill_round(rect(r.x + 4.0, r.y + 12.0, 3.0, r.h - 24.0), 1.5, p.accent);
    }
    let tw = r.w - 72.0 - row.control;
    let (x, mut y) = (r.x + 20.0, r.y + 14.0);
    let (ink, ink2) = if row.usable { (p.text, p.text2) } else { (p.text3, p.text3) };
    let nw = v.width(t.title, Font::Bold).min(tw);
    v.text(t.title, rect(x, y, nw, 20.0), Font::Bold, ink);
    let mut tx = x + nw + 8.0;
    if t.flags & flag::EXPERIMENTAL != 0 {
        tx += v.tag("Experimental", tx, y, Tone::Warn) + 6.0;
    }
    if is_changed {
        v.tag("Changed", tx, y, Tone::Plain);
    }
    y += 24.0;
    y += v.para(t.desc, x, y, tw, ink2);
    if !row.note.is_empty() {
        v.icon(if row.why { Icon::Dash } else { Icon::Info }, x + 6.0, y + 14.0, 11.0, p.text3);
        v.para(&row.note, x + 20.0, y + 6.0, tw - 20.0, p.text3);
    }
    let cx = r.right() - 20.0 - row.control;
    if is_toggle(t) {
        if v.switch(row.id, rect(cx, r.y, row.control, r.h), now > 0, row.usable) {
            v.act(move |m| m.pick(t, usize::from(now == 0)));
        }
    } else {
        let at = rect(cx, r.y + (r.h - SEG_H) / 2.0, row.control, SEG_H);
        let shown = if row.usable { now } else { 0 };
        if let Some(i) = v.ui.enabled(row.usable, |ui| ui.segmented(row.id, at, &row.labels, shown)) {
            v.act(move |m| m.pick(t, i));
        }
    }
}

// ---- Verify ----

fn verify(v: &mut View, c: &Current, mut at: At) -> f32 {
    let g = &c.game;
    status(v, c, &mut at);
    at.y += 4.0;
    if g.unreal() {
        ways(v, c, &mut at);
    }
    if g.unreal() || g.engine == Engine::Frostbite {
        proof(v, c, &mut at);
    }
    stutter(v, c, &mut at);
    if g.unreal() || catalog::engine_has_tweaks(g) {
        results(v, c, &mut at);
    }
    at.y
}

fn ways(v: &mut View, c: &Current, at: &mut At) {
    let g = &c.game;
    let note = if !c.live_error.is_empty() {
        format!("The helper reported: {}", c.live_error)
    } else if !g.anticheat.is_empty() {
        let left = if c.live_left { " It's still in the game from before: press Apply to take it out." } else { "" };
        format!(
            "Not available: {} is in this game, and loading anything into it could get you banned.{left}",
            g.anticheat
        )
    } else if c.live.ue4ss && !c.live.ours {
        "This game already has the helper (UE4SS); Surreal only adds its own small mod.".into()
    } else {
        String::new()
    };
    let rows = [
        (
            id::LIVE,
            "In-game check",
            "Sets every value inside the running game at the highest priority, reads it back, and sets it again if the \
             game changes it. Also learns which lighting the game shipped with. Downloads a free helper (UE4SS, 9 MB) \
             once.",
            c.selection.live,
        ),
        (
            id::LOCK,
            "Lock the settings file",
            "Makes the settings file read-only after Apply, so a game that rewrites its settings on exit can't drop \
             Surreal's lines.",
            c.selection.lock_file,
        ),
        (
            id::LAYER,
            "Second settings layer",
            "Also writes a second settings layer that ranks higher, for games that set the same values themselves.",
            c.selection.device_profile,
        ),
    ];
    let tw = at.w - 72.0 - 80.0;
    let hs = rows.map(|r| {
        let extra = if r.0 == id::LIVE && !note.is_empty() { 6.0 + v.height(&note, Font::Small, tw) } else { 0.0 };
        (54.0 + v.height(r.2, Font::Small, tw) + extra).max(64.0)
    });
    v.label("How Surreal makes sure", at.x + 4.0, at.y);
    at.y += 26.0;
    let r = at.card(v, hs.iter().sum());
    let (p, mut y) = (v.p, r.y);
    for ((id, title, text, on), h) in rows.into_iter().zip(hs) {
        let x = r.x + 20.0;
        let usable = id != id::LIVE || g.anticheat.is_empty();
        v.text(title, rect(x, y + 14.0, tw, 20.0), Font::Bold, if usable { p.text } else { p.text3 });
        let th = v.para(text, x, y + 38.0, tw, if usable { p.text2 } else { p.text3 });
        if id == id::LIVE && !note.is_empty() {
            v.para(&note, x, y + 44.0 + th, tw, p.warning);
        }
        if v.switch(id, rect(r.right() - 100.0, y, 80.0, h), on, usable) {
            v.act(move |m| match id {
                id::LIVE => m.set_live(!on),
                id::LOCK => m.edit(|s| s.lock_file = !on),
                _ => m.edit(|s| s.device_profile = !on),
            });
        }
        y += h;
        if id != id::LAYER {
            v.ui.divider(x, y, r.w - 40.0);
        }
    }
    at.y += 12.0;
}

/// A picture nobody can miss for one start: 25% resolution, or Frostbite's own frame-rate counter.
fn proof(v: &mut View, c: &Current, at: &mut At) {
    let g = &c.game;
    let fb = g.engine == Engine::Frostbite;
    let text = match (fb, c.proof_on) {
        (true, true) => {
            "The proof test is on. Start the game and look at the corners of the screen. Did a frame-rate counter appear?"
        }
        (true, false) => {
            "Turns on the game's own frame-rate counter for one start. If a counter appears in a corner, the game is \
             reading Surreal's file. Surreal turns it off afterward."
        }
        (false, true) => {
            "The proof test is on. Start the game: it should look very blurry (25% resolution). Then come back and say \
             what you saw; Surreal turns it off."
        }
        (false, false) => {
            "Starts the game once at 25% resolution: the quickest way to see that the game reads Surreal's settings. \
             Turn off DLSS or FSR for the test."
        }
    };
    let last = match (c.proof_on, c.proof_result.as_str(), fb) {
        (true, ..) | (_, "", _) => "",
        (_, "yes", true) => "\nLast result: the game reads Surreal's file.",
        (_, _, true) => "\nLast result: the game ignored the file.",
        (_, "yes", _) => "\nLast result: the game read the file.",
        _ => "\nLast result: the game didn't read the file from this folder.",
    };
    let text = format!("{text}{last}");
    let r = at.card(v, 104.0 + v.height(&text, Font::Small, at.w - 40.0));
    v.text("Proof test", rect(r.x + 20.0, r.y + 14.0, r.w - 40.0, 22.0), Font::Bold, v.p.text);
    v.para(&text, r.x + 20.0, r.y + 40.0, r.w - 40.0, v.p.text2);
    let (x, y) = (r.x + 20.0, r.bottom() - 48.0);
    if !c.proof_on {
        let on = g.config_confirmed && !v.m.running;
        if v.button(id::PROOF, x, y, "Start proof test", Kind::Normal, on).0 {
            v.act(Main::proof_start);
        }
    } else {
        let (yes, no) = if fb { ("Yes, I saw it", "No counter") } else { ("It looked blurry", "It looked normal") };
        let buttons =
            [(yes, Kind::Primary, Some(true)), (no, Kind::Normal, Some(false)), ("Turn off", Kind::Normal, None)];
        let mut x = x;
        for (i, (label, kind, answer)) in buttons.into_iter().enumerate() {
            let (hit, next) = v.button(id::PROOF + 1 + i as Id, x, y, label, kind, true);
            x = next;
            if hit {
                v.act(move |m| m.proof_end(answer));
            }
        }
    }
    at.y += 12.0;
}

/// Measurements, newest first, compared with other settings.
fn stutter(v: &mut View, c: &Current, at: &mut At) {
    const SHOWN: usize = 4;
    const ROW: f32 = 32.0;
    let (m, p, runs) = (v.m, v.p, &c.runs);
    let tech = m.show_tech;
    let about = "Records one minute of play and counts the stutters. Uses PresentMon, Intel's free frame-timing tool, \
                 downloaded once. Play the same route with Game's own, then with your Surreal settings, to compare.";
    let (mut verdict, better) = measure::run_compare(runs);
    if verdict.is_empty() && !runs.is_empty() && !runs.iter().any(|r| r.label == Profile::Game.name()) {
        verdict = "Measure once with Game's own too, to compare.".into();
    }
    let defs = "Stutter: a frame that takes at least 2.5 times as long as the ones around it. Freeze: a frame that takes \
                over 33 ms, long enough to see.";
    let tw = at.w - 40.0;
    let ah = v.height(about, Font::Small, tw);
    let vh = if verdict.is_empty() { 0.0 } else { v.height(&verdict, Font::Bold, tw - 24.0) + 12.0 };
    let n = runs.len().min(SHOWN);
    let dh = v.height(defs, Font::Small, tw);
    let th = if n == 0 { 0.0 } else { ROW * (n + 1) as f32 + 8.0 + dh + 14.0 };
    let r = at.card(v, 104.0 + ah + vh + th);
    let x = r.x + 20.0;
    v.text("Stutter check", rect(x, r.y + 14.0, tw, 22.0), Font::Bold, p.text);
    v.para(about, x, r.y + 40.0, tw, p.text2);
    let mut y = r.y + 54.0 + ah;
    if !verdict.is_empty() {
        let (i, ink) = match better {
            1.. => (Icon::Check, p.success),
            0 => (Icon::Info, p.text2),
            _ => (Icon::Warn, p.warning),
        };
        v.icon(i, x + 8.0, y + 10.0, 13.0, ink);
        v.ui.paragraph(&verdict, rect(x + 24.0, y, tw - 24.0, 0.0), Font::Bold, ink);
        y += vh;
    }
    if n > 0 {
        let low = if tech { "1% low" } else { "Slowest 1%" };
        let mut heads = vec!["When", "Settings", "Average fps", low, "Stutters a minute", "Freezes"];
        if tech {
            heads.insert(4, "0.1% low");
        }
        let rest = tw * 0.58 / (heads.len() - 2) as f32;
        let col = |i: usize| match i {
            0 => (0.0, tw * 0.18),
            1 => (tw * 0.18, tw * 0.24),
            _ => (tw * 0.42 + rest * (i - 2) as f32, rest),
        };
        for (i, s) in heads.iter().enumerate() {
            let (cx, w) = col(i);
            v.text(s, rect(x + cx, y, w - 8.0, ROW), Font::Small, p.text3);
        }
        v.ui.divider(x, y + ROW - 1.0, tw);
        y += ROW;
        for run in runs.iter().rev().take(SHOWN) {
            let minute = if run.seconds > 0.0 { f64::from(run.stutters) * 60.0 / run.seconds } else { 0.0 };
            let mut cells = vec![
                base::time_text(run.when),
                run.label.clone(),
                format!("{:.0}", run.avg_fps),
                format!("{:.0} fps", run.low1),
                format!("{minute:.0}"),
                run.freezes.to_string(),
            ];
            if tech {
                cells.insert(4, format!("{:.0} fps", run.low01));
            }
            for (i, s) in cells.iter().enumerate() {
                let (cx, w) = col(i);
                v.cut(s, rect(x + cx, y, w - 8.0, ROW), Font::Small, if i == 1 { p.text } else { p.text2 });
            }
            y += ROW;
        }
        v.para(defs, x, y + 8.0, tw, p.text3);
    }
    let y = r.bottom() - 48.0;
    match &m.measuring {
        Some(job) if job.game == c.game.id => {
            let total = u64::from(measure::MEASURE_LEAD + measure::MEASURE_SECONDS) * 1000;
            let (text, part) = match job.since {
                None => ("Waiting for Windows permission.".to_string(), 0.0),
                Some(t0) => {
                    let ms = appkit::sys::ticks().saturating_sub(t0);
                    let lead = u64::from(measure::MEASURE_LEAD) * 1000;
                    let left = total.saturating_sub(ms).div_ceil(1000);
                    let text = if ms < lead {
                        format!("Switch to the game: starting in 0:{:02}.", (lead - ms).div_ceil(1000))
                    } else {
                        format!("Measuring. Keep playing: {}:{:02} left.", left / 60, left % 60)
                    };
                    (text, ms as f32 / total as f32)
                }
            };
            v.ui.progress(rect(x, y + 13.0, 160.0, 6.0), part);
            let bw = v.ui.button_w("Stop");
            v.text(&text, rect(x + 172.0, y, tw - 190.0 - bw, 32.0), Font::Small, p.text2);
            if v.button(id::MEASURE, r.right() - 20.0 - bw, y, "Stop", Kind::Normal, true).0 {
                v.act(Main::measure_stop);
            }
        }
        job => {
            let on = job.is_none();
            let (hit, next) = v.button(id::MEASURE, x, y, "Measure one minute", Kind::Normal, on);
            if hit {
                v.act(Main::measure);
            }
            if n > 0 && v.button(id::CLEAR_RUNS, next, y, "Clear results...", Kind::Normal, true).0 {
                v.act(Main::clear_runs);
            }
        }
    }
    at.y += 12.0;
}

/// A line of the report: a setting of ours with everything it writes, or one value with technical names on.
struct Line<'a> {
    name: String,
    wanted: String,
    got: String,
    worst: &'a VRow,
}

fn rank(s: VStat) -> u8 {
    match s {
        VStat::Overridden => 5,
        VStat::StartupMismatch => 4,
        VStat::NotChecked => 3,
        VStat::Absent => 2,
        _ => 1,
    }
}

fn lines(r: &Report, tech: bool) -> Vec<Line<'_>> {
    let plain = |s: &str| match s {
        _ if tech => s.to_string(),
        "1" => "On".into(),
        "0" => "Off".into(),
        _ if s.eq_ignore_ascii_case("true") => "On".into(),
        _ if s.eq_ignore_ascii_case("false") => "Off".into(),
        "" => "\u{2014}".into(),
        _ => s.into(),
    };
    let mut groups: Vec<Vec<&VRow>> = Vec::new();
    for row in &r.rows {
        let single = tech || row.tweak == "custom";
        let same = |g: &&mut Vec<&VRow>| g[0].tweak == row.tweak && (!single || g[0].name == row.name);
        match groups.iter_mut().find(same) {
            Some(g) => g.push(row),
            None => groups.push(vec![row]),
        }
    }
    let make = |g: Vec<&'_ VRow>| -> (String, String, String, usize) {
        let mut worst = 0;
        for (i, x) in g.iter().enumerate() {
            if rank(x.stat) > rank(g[worst].stat) {
                worst = i;
            }
        }
        let first = g[0];
        let name = match catalog::tweak(&first.tweak) {
            _ if tech => first.name.clone(),
            Some(t) => t.title.into(),
            None if first.tweak == "custom" => format!("Your line: {}", first.name),
            None => first.name.clone(),
        };
        if g.len() == 1 {
            let got = if first.got.is_empty() { "\u{2014}".into() } else { plain(&first.got) };
            return (name, plain(&first.wanted), got, worst);
        }
        let good = g.iter().filter(|x| matches!(x.stat, VStat::Confirmed | VStat::SetNoReadback)).count();
        let got = if g[worst].stat == VStat::NotChecked {
            "\u{2014}".into()
        } else {
            format!("{good} of {} applied", g.len())
        };
        (name, format!("{} settings", g.len()), got, worst)
    };
    groups
        .into_iter()
        .map(|g| {
            let (name, wanted, got, worst) = make(g.clone());
            Line { name, wanted, got, worst: g[worst] }
        })
        .collect()
}

fn results(v: &mut View, c: &Current, at: &mut At) {
    const ROW: f32 = 38.0;
    let (p, g, r) = (v.p, &c.game, &c.report);
    let tech = v.m.show_tech;
    let title = if g.unreal() { "What the game is using" } else { "What the game actually used" };
    v.text(title, rect(at.x, at.y, at.w - 260.0, 32.0), Font::Heading, p.text);
    let t = rect(at.x + at.w - 250.0, at.y, 250.0, 32.0);
    v.ui.text("Show technical names", rect(t.x, t.y, 158.0, t.h), Font::Small, p.text2, RIGHT);
    if v.switch(id::TECH, rect(t.right() - 80.0, t.y, 80.0, t.h), tech, true) {
        v.act(|m| m.show_tech = !m.show_tech);
    }
    at.y += 36.0;
    let from = if r.have {
        let engine = if r.engine.is_empty() { String::new() } else { format!(" Engine reported {}.", r.engine) };
        format!("From {}, {}.{engine}", r.source, base::time_text(r.when))
    } else {
        match g.engine {
            Engine::Unity => {
                "Read from the game's own log after it runs: graphics mode and processor cores used. Start the game with \
                 Play here, then close it."
            }
            Engine::Frostbite => {
                "Frostbite doesn't report settings back. The proof test above shows whether the game reads Surreal's file."
            }
            _ => {
                "Nothing checked yet. Start the game with the in-game check on, or let the game write its log, then \
                 close it."
            }
        }
        .into()
    };
    at.y += v.para(&from, at.x, at.y, at.w, p.text3) + 10.0;

    let rows = lines(r, tech);
    let card = at.card(v, ROW * (rows.len().max(1) + 1) as f32);
    let x = card.x + 20.0;
    let cols = [0.0, card.w * 0.50, card.w * 0.66, card.w * 0.82];
    let width = [card.w * 0.49, card.w * 0.15, card.w * 0.15, card.w * 0.18 - 40.0];
    for (i, s) in ["Setting", "Wanted", "In the game", "Status"].into_iter().enumerate() {
        v.text(s, rect(x + cols[i], card.y, width[i], ROW), Font::Small, p.text3);
    }
    let mut y = card.y + ROW;
    v.ui.divider(card.x, y, card.w);
    if rows.is_empty() {
        v.text("Apply something first.", rect(x, y, 300.0, ROW), Font::Small, p.text3);
    }
    for (k, l) in rows.iter().enumerate() {
        v.cut(&l.name, rect(x, y, width[0], ROW), Font::Body, p.text);
        v.cut(&l.wanted, rect(x + cols[1], y, width[1], ROW), Font::Small, p.text2);
        v.cut(&l.got, rect(x + cols[2], y, width[2], ROW), Font::Small, p.text2);
        let (i, ink, word) = match l.worst.stat {
            VStat::Confirmed => (Icon::Check, p.success, "Confirmed"),
            VStat::SetNoReadback => (Icon::Check, p.success, "Read by game"),
            VStat::Overridden => (Icon::Warn, p.warning, "Overridden"),
            VStat::StartupMismatch => (Icon::Warn, p.warning, "Different at start"),
            VStat::Absent => (Icon::Dash, p.text3, "Not in this game"),
            VStat::NotChecked => (Icon::Question, p.text3, "Not checked"),
        };
        let sx = x + cols[3];
        v.icon(i, sx + 6.0, y + ROW / 2.0, 12.0, ink);
        let ww = v.width(word, Font::Small);
        v.text(word, rect(sx + 20.0, y, ww, ROW), Font::Small, ink);
        if matches!(l.worst.stat, VStat::Overridden | VStat::StartupMismatch)
            && v.link(id::WHY + k as Id, sx + 28.0 + ww, y + (ROW - 20.0) / 2.0, "Why?").0
        {
            let (name, note, unreal) = (l.name.clone(), l.worst.note.clone(), g.unreal());
            v.act(move |m| m.explain(&name, &note, unreal));
        }
        y += ROW;
        if k + 1 < rows.len() {
            v.ui.divider(x, y, card.w - 40.0);
        }
    }
    at.y += 12.0;
}

// ---- Tools ----

/// A card with an icon, a title, a state and a text; `buttons`: room for a line of them at the bottom.
fn tool(
    v: &mut View,
    at: &mut At,
    i: Icon,
    title: &str,
    state: Option<(&str, Tone)>,
    text: &str,
    buttons: bool,
) -> Rect {
    let tw = at.w - 80.0;
    let h = 58.0 + v.height(text, Font::Small, tw) + if buttons { 52.0 } else { 0.0 };
    let r = at.card(v, h);
    v.badge(i, r.x + 32.0, r.y + 30.0, 14.0, Some(Tone::Plain));
    let w = v.width(title, Font::Heading);
    v.text(title, rect(r.x + 60.0, r.y + 14.0, w, 24.0), Font::Heading, v.p.text);
    if let Some((s, tone)) = state {
        v.tag(s, r.x + 70.0 + w, r.y + 16.0, tone);
    }
    v.para(text, r.x + 60.0, r.y + 42.0, tw, v.p.text2);
    r
}

fn found(yes: bool, a: &'static str, b: &'static str) -> Option<(&'static str, Tone)> {
    Some(if yes { (a, Tone::Good) } else { (b, Tone::Plain) })
}

fn tool_page(v: &mut View, c: &Current, mut at: At) -> f32 {
    use id::TOOLS as T;
    let (g, m) = (&c.game, v.m);
    let idle = !m.running;
    if tools::scs_supports(g) {
        let have = !m.tools.scs.is_empty();
        let text = "Compiles this game's shaders into your graphics driver's cache before you play, so the game doesn't \
                    stop to compile them mid-game. A separate free app by BlueHeisenberg; Surreal drives it. Run it after \
                    game and driver updates.";
        let r = tool(v, &mut at, Icon::Bolt, "SCSKiller", found(have, "Installed", "Not installed"), text, true);
        let (x, y) = (r.x + 60.0, r.bottom() - 48.0);
        if have {
            let (hit, x) = v.button(T, x, y, "Compile shaders now", Kind::Primary, idle);
            if hit {
                v.act(Main::compile_shaders);
            }
            if v.button(T + 1, x, y, "Raise its cache limit to 100 GB", Kind::Normal, true).0 {
                v.act(Main::raise_scs_cache);
            }
        } else {
            let (hit, x) = v.button(T + 2, x, y, "Get SCSKiller", Kind::Primary, true);
            if hit {
                v.act(Main::get_scskiller);
            }
            if v.button(T + 3, x, y, "I have a portable copy...", Kind::Normal, true).0 {
                v.act(Main::locate_scskiller);
            }
        }
    }
    if g.unreal() {
        let have = !m.tools.uuu.is_empty();
        let text = "For games that ignore settings files. UUU (a paid app by Otis_Inf) connects to the running game. \
                    Surreal copies its commands for you: start the game, open UUU and inject, paste into its console, \
                    then press Dump CVars so Surreal can verify.";
        let state = found(have, "Found", "Not found");
        let r = tool(v, &mut at, Icon::Tool, "Universal Unreal Engine Unlocker", state, text, true);
        let (mut x, y) = (r.x + 60.0, r.bottom() - 48.0);
        let (hit, next) = v.button(T + 4, x, y, "Copy commands", Kind::Normal, !c.entries.is_empty());
        x = next;
        if hit {
            v.act(Main::copy_commands);
        }
        if have {
            let (hit, next) = v.button(T + 5, x, y, "Open UUU", Kind::Normal, true);
            x = next;
            if hit {
                v.act(Main::open_uuu);
            }
        }
        let (hit, next) = v.button(T + 6, x, y, "List hidden settings", Kind::Normal, m.tools.dump);
        v.ui.tip("Press Dump CVars in UUU first to list the game's hidden settings.");
        if hit {
            v.act(Main::list_hidden);
        }
        let label = if have { "Change..." } else { "Locate UUU..." };
        if v.button(T + 7, next, y, label, Kind::Normal, true).0 {
            v.act(Main::locate_uuu);
        }
    }
    if engines::ishimura_game(g) {
        ishimura(v, c, &mut at);
    }
    if g.engine == Engine::Frostbite {
        let text = "A Windows security protection. Some players report that turning it off for one game reduces stutter \
                    in Frostbite games running DirectX 12. It lowers that protection for this one game only. Surreal \
                    doesn't change Windows settings itself.";
        let state = Some(("Windows setting", Tone::Plain));
        let r = tool(v, &mut at, Icon::Shield, "Control Flow Guard", state, text, true);
        if v.button(T + 12, r.x + 60.0, r.bottom() - 48.0, "Show me how", Kind::Normal, true).0 {
            v.act(Main::flow_guard_steps);
        }
    }
    if g.engine == Engine::Re {
        re_engine(v, c, &mut at);
    }
    upscalers(v, c, &mut at);
    if g.unreal() {
        let text = format!(
            "{}\nSurreal writes Engine.ini, Game.ini, Input.ini and DeviceProfiles.ini here. If the game keeps its \
             settings somewhere unusual, let Surreal find it by starting the game, or choose the folder.",
            g.config_dir
        );
        let state = if g.config_confirmed { ("Found", Tone::Good) } else { ("Not confirmed", Tone::Warn) };
        let r = tool(v, &mut at, Icon::Folder, "Settings folder", Some(state), &text, true);
        let (x, y) = (r.x + 60.0, r.bottom() - 48.0);
        let (open, x) = v.button(T + 18, x, y, "Open", Kind::Normal, !g.config_dir.is_empty());
        let (find, x) = v.button(T + 19, x, y, "Find by starting the game", Kind::Normal, idle);
        let (choose, _) = v.button(T + 20, x, y, "Choose folder...", Kind::Normal, true);
        if open {
            v.act(Main::open_config_folder);
        } else if find {
            v.act(Main::find_config);
        } else if choose {
            v.act(Main::choose_config_folder);
        }
    } else if catalog::engine_has_tweaks(g) {
        let files: Vec<String> = ["Boot", "UserCfg", "Ishimura"]
            .iter()
            .map(|f| engines::other_file_path(g, f))
            .filter(|f| !f.is_empty())
            .collect();
        let text = format!("{}\nSurreal only writes these files and backs each one up first.", files.join("\n"));
        let r = tool(v, &mut at, Icon::Folder, "Files Surreal changes", None, &text, true);
        if v.button(T + 18, r.x + 60.0, r.bottom() - 48.0, "Open folder", Kind::Normal, true).0 {
            v.act(Main::open_config_folder);
        }
    } else {
        return at.y;
    }
    backups(v, c, &mut at);
    let text = if g.unreal() {
        "Takes every Surreal line out of this game's settings files, unlocks them and removes the in-game check. The \
         game's own settings stay as they are."
    } else {
        "Puts back every line Surreal changed in this game's files and removes the files it created. The game's own \
         settings stay as they are."
    };
    let r = tool(v, &mut at, Icon::Restore, "Restore the game's own settings", None, text, true);
    if v.button(T + 22, r.x + 60.0, r.bottom() - 48.0, "Restore game's own settings...", Kind::Danger, idle).0 {
        v.act(Main::restore_game);
    }
    at.y
}

fn ishimura(v: &mut View, c: &Current, at: &mut At) {
    use id::TOOLS as T;
    let is = &c.ishimura;
    let text = if !is.installed {
        "A free community fix for Dead Space stutter, by lukeman3000. Surreal can't include it, but works with it once \
         installed: its options appear under Stutter."
            .to_string()
    } else {
        let loader =
            if is.loader.is_empty() { "nothing: its loader file (winmm.dll) is missing" } else { is.loader.as_str() };
        let ran = if is.log.is_empty() {
            "It hasn't run yet: start the game once.".to_string()
        } else if is.ran {
            format!("Last session ({}): {} hitches logged.", base::time_text(is.log_time), is.hitches)
        } else {
            "It didn't load last time. Copies from the EA app need the EA app version.".into()
        };
        format!(
            "Loaded through {loader}. {ran}\nKnown issue: the game can crash with NVIDIA Smooth Motion or AMD Fluid \
             Motion Frames turned on alongside the patch."
        )
    };
    let state = if !is.installed {
        ("Not installed", Tone::Plain)
    } else if is.ran || is.log.is_empty() {
        ("Installed", Tone::Good)
    } else {
        ("Installed", Tone::Warn)
    };
    let r = tool(v, at, Icon::Tool, "Ishimura Patch", Some(state), &text, true);
    let (x, y) = (r.x + 60.0, r.bottom() - 48.0);
    let kind = if is.installed { Kind::Normal } else { Kind::Primary };
    let (hit, x) = v.button(T + 9, x, y, "Open its page", kind, true);
    if hit {
        appkit::sys::open("https://ishimurapatch.com");
    }
    if !is.installed {
        return;
    }
    let (hit, x) = v.button(T + 10, x, y, "Open its log", Kind::Normal, !is.log.is_empty());
    if hit {
        appkit::sys::open_in_notepad(std::path::Path::new(&is.log));
    }
    let back = is.loader.eq_ignore_ascii_case("dinput8.dll") && c.ishimura_switched;
    let label = if back { "Switch back..." } else { "Switch to EA app version..." };
    let on = !v.m.running && (back || is.loader.eq_ignore_ascii_case("winmm.dll"));
    if v.button(T + 11, x, y, label, Kind::Normal, on).0 {
        v.act(move |m| m.switch_ishimura(back));
    }
}

fn re_engine(v: &mut View, c: &Current, at: &mut At) {
    use id::TOOLS as T;
    let idle = !v.m.running;
    let text = if c.reframework {
        "The free community mod framework for RE Engine games is installed. Its menu opens with the Insert key in the \
         game."
    } else {
        "A free community tool some RE Engine fixes need, by praydog. Download the build for this game from its page."
    };
    let r = tool(v, at, Icon::Tool, "REFramework", found(c.reframework, "Found", "Not found"), text, true);
    if v.button(T + 13, r.x + 60.0, r.bottom() - 48.0, "Open its page", Kind::Normal, true).0 {
        appkit::sys::open("https://github.com/praydog/REFramework/releases/latest");
    }
    let have = !c.shader_cache.is_empty();
    let text = if have {
        "If stutter started after a graphics driver or game update, the game's shader cache may be stale. Rebuilding \
         moves it into Surreal's backups; the game builds a fresh one on its next start, which can stutter at first."
    } else {
        "The game hasn't made a shader cache yet. It builds one on its first start."
    };
    let r = tool(v, at, Icon::Bolt, "Shader cache", found(have, "Found", "None yet"), text, true);
    let (x, y) = (r.x + 60.0, r.bottom() - 48.0);
    let (hit, x) = v.button(T + 14, x, y, "Rebuild shader cache...", Kind::Normal, have && idle);
    if hit {
        v.act(Main::rebuild_cache);
    }
    if c.shader_saved && v.button(T + 15, x, y, "Put the old one back", Kind::Normal, idle).0 {
        v.act(Main::restore_cache);
    }
}

fn upscaler_hint(u: &Upscaler) -> &'static str {
    let is = |f: &str| u.file.eq_ignore_ascii_case(f);
    if is("nvngx_dlss.dll") && !u.version.is_empty() && base::atoi(&u.version) < 310 {
        "Older than DLSS 4. The NVIDIA app can use the newest model: Graphics > Program settings > this game > DLSS \
         Override."
    } else if is("amd_fidelityfx_dx12.dll") {
        "On Radeon RX 9000 cards, AMD's driver can upgrade this to FSR 4."
    } else {
        ""
    }
}

fn upscalers(v: &mut View, c: &Current, at: &mut At) {
    let (p, ups) = (v.p, &c.upscalers);
    let intro = match (ups.is_empty(), c.game.unreal()) {
        (false, _) => "What the game folder ships, with each file's version.",
        (_, true) => "No DLSS, FSR or XeSS files in the game folder. The game may use Unreal's own upscaler (TSR).",
        _ => "No DLSS, FSR or XeSS files in the game folder. The game may use its own upscaler.",
    };
    let tw = at.w - 80.0;
    let hint_h = |v: &View, s: &str| if s.is_empty() { 0.0 } else { v.height(s, Font::Small, tw) + 8.0 };
    let rows: f32 = ups.iter().map(|u| 32.0 + hint_h(v, upscaler_hint(u))).sum();
    let r = at.card(v, 116.0 + v.height(intro, Font::Small, tw) + rows);
    v.badge(Icon::Spark, r.x + 32.0, r.y + 30.0, 14.0, Some(Tone::Plain));
    let title = "Upscalers in this game";
    let w = v.width(title, Font::Heading);
    v.text(title, rect(r.x + 60.0, r.y + 14.0, w, 24.0), Font::Heading, p.text);
    let (state, tone) =
        if ups.is_empty() { ("None found".into(), Tone::Plain) } else { (format!("{} found", ups.len()), Tone::Good) };
    v.tag(&state, r.x + 70.0 + w, r.y + 16.0, tone);
    let x = r.x + 60.0;
    let mut y = r.y + 50.0 + v.para(intro, x, r.y + 42.0, tw, p.text2);
    for u in ups {
        v.cut(&u.what, rect(x, y, tw - 300.0, 32.0), Font::Body, p.text);
        let s = if v.m.show_tech { format!("{}  {}", u.file, u.version) } else { u.version.clone() };
        v.ui.text_cut(&s, rect(x + tw - 300.0, y, 300.0, 32.0), Font::Small, p.text3, RIGHT);
        y += 32.0;
        let hint = upscaler_hint(u);
        if !hint.is_empty() {
            v.para(hint, x, y, tw, p.text3);
            y += hint_h(v, hint);
        }
    }
    if v.button(id::TOOLS + 16, x, r.bottom() - 48.0, "Look again", Kind::Normal, true).0 {
        v.act(Main::rescan_upscalers);
    }
}

fn backups(v: &mut View, c: &Current, at: &mut At) {
    const SHOWN: usize = 5;
    let text = if c.backups.is_empty() {
        "No backups yet. Surreal saves the game's settings files before every change."
    } else {
        "Surreal saves the game's settings files before every change. Newest first:"
    };
    let n = c.backups.len().min(SHOWN);
    let r = at.card(v, 66.0 + v.height(text, Font::Small, at.w - 80.0) + n as f32 * 38.0);
    v.badge(Icon::Restore, r.x + 32.0, r.y + 30.0, 14.0, Some(Tone::Plain));
    v.text("Backups", rect(r.x + 60.0, r.y + 14.0, 200.0, 24.0), Font::Heading, v.p.text);
    let mut y = r.y + 50.0 + v.para(text, r.x + 60.0, r.y + 42.0, r.w - 80.0, v.p.text2);
    let bw = v.ui.button_w("Restore...");
    for (i, stamp) in c.backups.iter().take(SHOWN).enumerate() {
        v.cut(&stamp_text(stamp), rect(r.x + 60.0, y, 300.0, 32.0), Font::Body, v.p.text);
        let on = !v.m.running;
        if v.button(id::BACKUPS + i as Id, r.right() - 20.0 - bw, y, "Restore...", Kind::Normal, on).0 {
            let stamp = stamp.clone();
            v.act(move |m| m.restore_backup(&stamp));
        }
        y += 38.0;
    }
}

/// "20261224-221405" as "Dec 24, 2026  22:14:05".
fn stamp_text(s: &str) -> String {
    const MONTHS: [&str; 12] = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    let part = |a: usize, b: usize| s.get(a..b).filter(|t| t.bytes().all(|c| c.is_ascii_digit()));
    let nice = || {
        let month = MONTHS.get(part(4, 6)?.parse::<usize>().ok()?.checked_sub(1)?)?;
        let (year, day) = (part(0, 4)?, part(6, 8)?.trim_start_matches('0'));
        Some(format!("{month} {day}, {year}  {}:{}:{}", part(9, 11)?, part(11, 13)?, part(13, 15)?))
    };
    nice().unwrap_or_else(|| s.to_string())
}

// ---- My setup ----

fn my_setup(v: &mut View, c: &Current, mut at: At) -> f32 {
    if c.my.have {
        my_switch(v, c, &mut at);
        my_compare(v, c, &mut at);
        return at.y;
    }
    let p = v.p;
    let about = "Surreal copies this game's settings files as they are now, including changes you made by hand or with other \
                 tools. Nothing in the game changes, and your mods are not touched.";
    let mut found = if c.my_now > 0 {
        format!("Found {} of your own lines in {}.", c.my_now, c.my_now_files)
    } else {
        "No lines of your own found yet: the game's files only hold the game's own settings.".into()
    };
    if c.surreal_lines {
        found += " Surreal's own lines are not included.";
    }
    let ready = c.game.config_confirmed && !c.game.config_dir.is_empty();
    if !ready {
        found += "\nStart the game once so it creates its settings files.";
    }
    let tw = at.w - 48.0;
    let (ah, fh) = (v.height(about, Font::Body, tw), v.height(&found, Font::Small, tw));
    let r = at.card(v, 150.0 + ah + fh);
    let x = r.x + 24.0;
    v.text("Save your current setup", rect(x, r.y + 20.0, tw, 28.0), Font::Title, p.text);
    v.ui.paragraph(about, rect(x, r.y + 56.0, tw, 0.0), Font::Body, p.text2);
    v.para(&found, x, r.y + 68.0 + ah, tw, p.text3);
    if v.button(id::MY_SAVE, x, r.bottom() - 56.0, "Save my setup", Kind::Primary, ready).0 {
        v.act(Main::my_save);
    }
    at.y
}

fn my_switch(v: &mut View, c: &Current, at: &mut At) {
    let (p, m) = (v.p, v.m);
    let target = c.compare_profile.name();
    let (sel, desc) = match (c.my_state.surreal, c.my_state.mine_off, c.my_state.matches) {
        (false, true, _) => {
            (Some(0), "The game's own settings. Your lines and Surreal's are switched off.".to_string())
        }
        (true, true, _) => (Some(2), format!("The game's own settings plus Surreal's {target} profile.")),
        (false, false, true) => (Some(1), "Your saved files, exactly as they were. Surreal adds nothing.".into()),
        (true, false, _) => {
            let s = "Surreal's lines are in the game together with your own. Pick one of the three to switch cleanly.";
            (None, s.into())
        }
        _ => {
            let s = "The game's files have changed since you saved My setup (by hand, another tool or the game). Save \
                     again to keep the changes.";
            (None, s.into())
        }
    };
    let mods: Vec<String> = c.upscalers.iter().map(|u| format!("{} {} ({})", u.what, u.version, u.file)).collect();
    let mods = if mods.is_empty() {
        "Your mods and game files are not touched. Switching only changes settings files.".to_string()
    } else {
        format!("Your mods are not touched: {}. Switching only changes settings files.", mods.join(", "))
    };
    let tw = at.w - 48.0;
    let (dh, mh) = (v.height(&desc, Font::Small, tw), v.height(&mods, Font::Small, tw - 24.0));
    let r = at.card(v, 158.0 + dh + mh);
    let x = r.x + 24.0;
    v.label("In the game now", x, r.y + 16.0);
    let labels = ["Game's own", "My setup", "Surreal's settings"];
    let s = rect(x, r.y + 42.0, v.seg_w(&labels), SEG_H);
    // Nothing chosen: the files hold a mix, and each of the three is a switch.
    let hit = v.ui.enabled(!m.running, |ui| ui.segmented(id::MY_SWITCH, s, &labels, sel.unwrap_or(usize::MAX)));
    if let Some(i) = hit {
        v.act(move |m| m.my_switch(i));
    }
    let nx = s.right() + 12.0;
    if m.running {
        v.text("Close the game to switch.", rect(nx, s.y, 300.0, SEG_H), Font::Small, p.text3);
    } else if sel.is_none() {
        let s2 = if c.my_state.surreal { "Surreal's settings plus your lines" } else { "Changed since you saved it" };
        v.tag(s2, nx, s.y + 6.0, Tone::Warn);
    }
    v.para(&desc, x, r.y + 84.0, tw, p.text2);
    let y = r.y + 96.0 + dh;
    v.icon(Icon::Shield, x + 8.0, y + 8.0, 13.0, p.success);
    v.para(&mods, x + 24.0, y, tw - 24.0, p.text2);
    let y = y + mh + 14.0;
    v.ui.divider(x, y, tw);
    let y = y + 14.0;
    let s =
        format!("My setup saved {}  \u{B7}  {}", base::time_text(c.my.when), many(c.my.lines.len(), "line", "lines"));
    let w = v.width(&s, Font::Small);
    v.text(&s, rect(x, y, w, 20.0), Font::Small, p.text3);
    let (hit, x) = v.link(id::MY_AGAIN, x + w + 14.0, y, "Save again");
    if hit {
        v.act(Main::my_save);
    }
    if !c.my_previous.is_empty() {
        let s = format!("Previous copy: {}", c.my_previous);
        let w = v.width(&s, Font::Small);
        v.text(&s, rect(x + 28.0, y, w, 20.0), Font::Small, p.text3);
        if v.link(id::MY_PREVIOUS, x + 42.0 + w, y, "Put back").0 {
            v.act(Main::my_previous);
        }
    }
}

fn my_compare(v: &mut View, c: &Current, at: &mut At) {
    const ROW: f32 = 50.0;
    let (p, m) = (v.p, v.m);
    let count = |k: CmpKind| c.compare.iter().filter(|r| r.kind == k).count();
    const KINDS: [CmpKind; 4] = [CmpKind::Diff, CmpKind::Mine, CmpKind::Rec, CmpKind::Same];
    let n = KINDS.map(count);
    let filter = m.cmp_filter.unwrap_or(if n[0] > 0 { 0 } else { 4 });
    let labels = [
        format!("Different ({})", n[0]),
        format!("Only in mine ({})", n[1]),
        format!("Only in Surreal's ({})", n[2]),
        format!("Same ({})", n[3]),
        "All".to_string(),
    ];
    let labels: Vec<&str> = labels.iter().map(String::as_str).collect();
    let rows: Vec<(usize, &CmpRow)> =
        c.compare.iter().enumerate().filter(|(_, r)| KINDS.get(filter).is_none_or(|&k| r.kind == k)).collect();
    let mine = |r: &CmpRow| matches!(r.kind, CmpKind::Diff | CmpKind::Mine);
    let addable: Vec<usize> =
        rows.iter().filter(|(_, r)| mine(r) && !state::mysetup_added(c, r)).map(|r| r.0).collect();
    let intro = if n[0] + n[1] == 0 {
        "Your setup matches Surreal's settings: nothing of yours is missing from them.".to_string()
    } else {
        format!(
            "Your saved lines next to Surreal's {} profile. \"Game decides\" means the line isn't set, so the game uses \
             its own value.",
            c.compare_profile.name()
        )
    };
    let tw = at.w - 48.0;
    let ih = v.height(&intro, Font::Small, tw);
    let r = at.card(v, 186.0 + ih + rows.len().max(1) as f32 * ROW);
    let x = r.x + 24.0;
    v.text("Compare", rect(x, r.y + 18.0, 200.0, 26.0), Font::Heading, p.text);
    if !addable.is_empty() {
        let label = match addable.len() {
            1 => "Add 1 of mine to Surreal".to_string(),
            n => format!("Add all {n} of mine to Surreal..."),
        };
        let bw = v.ui.button_w(&label);
        if v.button(id::MY_ADD_ALL, r.right() - 24.0 - bw, r.y + 16.0, &label, Kind::Normal, true).0 {
            v.act(move |m| m.my_add(&addable));
        }
    }
    v.para(&intro, x, r.y + 50.0, tw, p.text2);
    let mut y = r.y + 62.0 + ih;
    if let Some(i) = v.ui.segmented(id::MY_FILTER, rect(x, y, v.seg_w(&labels).min(tw), SEG_H), &labels, filter) {
        v.act(move |m| m.cmp_filter = Some(i));
    }
    y += SEG_H + 12.0;
    let cols = [0.0, tw * 0.36, tw * 0.53, tw * 0.70, tw * 0.87];
    v.ui.c.fill_rect(rect(r.x + 1.0, y, r.w - 2.0, 32.0), p.surface2);
    for (i, s) in ["Setting", "Game's own", "Mine", "Surreal's"].into_iter().enumerate() {
        v.text(s, rect(x + cols[i], y, tw * 0.16, 32.0), Font::Small, p.text3);
    }
    y += 32.0;
    if rows.is_empty() {
        v.text("Nothing in this list.", rect(x, y, tw, ROW), Font::Small, p.text3);
        y += ROW;
    }
    for (k, (i, row)) in rows.into_iter().enumerate() {
        let line = rect(x, y, tw, ROW);
        y += ROW;
        // The controls of rows off the screen stay reachable with the keyboard; their texts aren't drawn.
        if k > 0 {
            v.ui.divider(line.x, line.y, tw);
        }
        let place = if row.cvar && base::ieq(&row.file, "DeviceProfiles") {
            "DeviceProfiles.ini  \u{B7}  +CVars".to_string()
        } else if row.cvar {
            format!("Engine.ini  \u{B7}  [{}]", row.section)
        } else {
            format!("{}.ini  \u{B7}  [{}]", row.file, row.section)
        };
        let (name, detail) = if row.title.is_empty() {
            (row.key.as_str(), place)
        } else {
            (row.title.as_str(), format!("{}  \u{B7}  {place}", row.key))
        };
        let w = cols[1] - 12.0;
        v.cut(name, rect(x, line.y + 7.0, w, 20.0), Font::Bold, p.text);
        v.cut(&detail, rect(x, line.y + 27.0, w, 18.0), Font::Small, p.text3);
        for (i, value) in [(1, ""), (2, row.mine.as_str()), (3, row.rec.as_str())] {
            let mut cell = rect(x + cols[i], line.y, cols[i + 1] - cols[i] - 8.0, ROW);
            if i == 2 && row.kind == CmpKind::Diff {
                v.ui.c.fill_circle(cell.x + 3.0, cell.y + ROW / 2.0, 3.0, p.accent);
                cell.take_left(12.0);
            }
            let (s, font, ink) = match value {
                "" => ("Game decides", Font::Small, p.text3),
                s => (s, Font::Body, p.text),
            };
            v.cut(s, cell, font, ink);
        }
        if !mine(row) {
            continue;
        }
        let (added, lx, ly) = (state::mysetup_added(c, row), x + cols[4], line.y + 15.0);
        let id = id::COMPARE + i as Id;
        if added {
            let w = v.tag("Added", lx, ly, Tone::Good);
            if v.link(id, lx + w + 8.0, ly, "Undo").0 {
                v.act(move |m| m.my_remove(i));
            }
        } else if v.link(id, lx, ly, "Add to Surreal").0 {
            v.act(move |m| m.my_add(&[i]));
        }
        if !row.title.is_empty() {
            v.ui.tip(&format!("{} = {}", row.key, row.mine));
        }
    }
    let s = "To compare smoothness, switch to each one and run the stutter check.";
    let w = v.width(s, Font::Small);
    v.text(s, rect(x, y + 14.0, w, 20.0), Font::Small, p.text3);
    if v.link(id::VERIFY + 1, x + w + 10.0, y + 14.0, "Open Verify").0 {
        v.act(|m| m.go(Tab::Verify));
    }
}

// ---- Advanced ----

fn advanced(v: &mut View, c: &Current, mut at: At) -> f32 {
    let (g, p) = (&c.game, v.p);
    let tw = at.w - 40.0;
    if g.unreal() || matches!(g.engine, Engine::Unity | Engine::Frostbite) {
        let (help, example) = match g.engine {
            Engine::Unity => (
                "One line each, added to the game's boot.config after Surreal's own: key=value, for example \
                 job-worker-count=6. Start-up options go on a line starting with [Args], for example \
                 [Args]-force-d3d11."
                    .to_string(),
                "job-worker-count=6",
            ),
            Engine::Frostbite => {
                let more = if c.ishimura.installed {
                    " Ishimura Patch settings name their section: [Ishimura:Fix]Suballocate=0."
                } else {
                    ""
                };
                let s = "One command per line, added to user.cfg after Surreal's lines, for example \
                         GameTime.MaxVariableFps 90.";
                (format!("{s}{more}"), "GameTime.MaxVariableFps 90")
            }
            _ => (
                "One setting per line, applied after Surreal's own and winning over them. Lines start with a console \
                 variable (r.Name=1 or r.Name 1) for Engine.ini [SystemSettings], or name another file and section: \
                 [Engine:/Script/Engine.RendererSettings]r.Name=1. A [Section] line on its own switches section. Start \
                 with ^ for values only read at startup, and {500-} to limit a line to Unreal Engine 5.0 and later."
                    .to_string(),
                "r.Tonemapper.Sharpen=0.8",
            ),
        };
        let hh = v.height(&help, Font::Small, tw);
        let eh = if c.entry_errors.is_empty() { 0.0 } else { v.height(&c.entry_errors, Font::Small, tw) + 8.0 };
        let r = at.card(v, 290.0 + hh + eh);
        v.text("Your own lines", rect(r.x + 20.0, r.y + 14.0, tw, 24.0), Font::Heading, p.text);
        v.para(&help, r.x + 20.0, r.y + 42.0, tw, p.text2);
        let b = rect(r.x + 20.0, r.y + 54.0 + hh, tw, 220.0);
        let mut text = c.selection.custom.clone();
        let o = TextBox { hint: example, multiline: true, max: 200_000, ..Default::default() };
        if changed(v.ui.text_box(id::CUSTOM, b, &mut text, o)) {
            v.act(move |m| m.typed(|s| s.custom = text));
        }
        v.para(&c.entry_errors, r.x + 20.0, b.bottom() + 8.0, tw, p.warning);
    }

    let mut help = if g.unreal() {
        "Added when Surreal starts the game, for example -dx12 to force DirectX 12 (needed for ray tracing) or -dx11. \
         Steam keeps its own launch options as well."
            .to_string()
    } else {
        "Added when Surreal starts the game, after the options Surreal's own settings need. Steam keeps its own launch \
         options as well."
            .to_string()
    };
    let args = if g.unreal() { String::new() } else { engines::launch_args_for(&Selection::default(), &c.entries) };
    if !args.is_empty() && g.store == Store::Steam {
        help += &format!(
            "\nWith Play here, Steam asks once to confirm the options. Starting from Steam instead? After Apply, copy \
             these into the game's Launch Options in Steam (right-click the game > Properties): {args}\nRestore can't \
             remove options you copied into Steam: delete them there."
        );
    }
    let hh = v.height(&help, Font::Small, tw);
    let r = at.card(v, 106.0 + hh);
    v.text("Launch options", rect(r.x + 20.0, r.y + 14.0, tw, 24.0), Font::Heading, p.text);
    v.para(&help, r.x + 20.0, r.y + 42.0, tw, p.text2);
    let mut text = c.selection.launch_args.clone();
    let o = TextBox { hint: "None, for example -dx12", max: 2_000, ..Default::default() };
    if changed(v.ui.text_box(id::ARGS, rect(r.x + 20.0, r.y + 54.0 + hh, tw, 36.0), &mut text, o)) {
        v.act(move |m| m.typed(|s| s.launch_args = text));
    }

    let lines = &v.m.preview;
    const LINE: f32 = 19.0;
    let r = at.card(v, 68.0 + lines.len() as f32 * LINE);
    v.text("What Apply writes", rect(r.x + 20.0, r.y + 14.0, tw, 24.0), Font::Heading, p.text);
    for (i, s) in lines.iter().enumerate() {
        let l = rect(r.x + 20.0, r.y + 48.0 + i as f32 * LINE, tw, LINE);
        if v.ui.is_visible(l) {
            v.ui.text_cut(s, l, Font::Body, if s.starts_with(';') { p.text3 } else { p.text2 }, LEFT);
        }
    }
    at.y
}

/// The lines Apply writes, for the Advanced tab.
pub fn preview(c: &Current) -> Vec<String> {
    let g = &c.game;
    let mut out: Vec<String> = Vec::new();
    let (mut file, mut section) = ("", "");
    for e in c.entries.iter().filter(|e| !base::ieq(&e.file, "Args")) {
        if e.file != file {
            if !out.is_empty() {
                out.push(String::new());
            }
            let path =
                if g.unreal() { crate::apply::config_file(g, &e.file) } else { engines::other_file_path(g, &e.file) };
            out.push(format!("; {path}"));
            (file, section) = (&e.file, "");
        }
        if e.section != section && !e.section.is_empty() {
            out.push(format!("[{}]", e.section));
            section = &e.section;
        }
        let sep = if base::ieq(&e.file, "UserCfg") { ' ' } else { '=' };
        out.push(format!("{}{sep}{}", e.key, e.value));
    }
    let args = if g.unreal() { String::new() } else { engines::launch_args_for(&Selection::default(), &c.entries) };
    if !args.is_empty() {
        if !out.is_empty() {
            out.push(String::new());
        }
        out.push("; Start-up options, when the game starts with Play here".into());
        out.push(args);
    }
    if out.is_empty() {
        out.push("Nothing: the game's own settings.".into());
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn backup_names_read_as_dates() {
        assert_eq!(stamp_text("20261224-221405"), "Dec 24, 2026  22:14:05");
        for odd in ["", "2026", "20261324-221405", "abcdefgh-ijklmn", "é0261224-22140", "20260024-221405"] {
            assert_eq!(stamp_text(odd), odd);
        }
    }

    #[test]
    fn a_setting_shows_its_worst_value() {
        let row = |name: &str, stat| VRow {
            name: name.into(),
            wanted: "1".into(),
            got: "1".into(),
            stat,
            tweak: "t".into(),
            note: String::new(),
        };
        let mut r =
            Report { rows: vec![row("a", VStat::Confirmed), row("b", VStat::Overridden)], ..Default::default() };
        let l = lines(&r, false);
        assert_eq!((l.len(), l[0].got.as_str(), l[0].worst.stat), (1, "1 of 2 applied", VStat::Overridden));
        assert_eq!(lines(&r, true).len(), 2);
        r.rows.truncate(1);
        assert_eq!(lines(&r, false)[0].wanted, "On");
        assert!(lines(&Report::default(), false).is_empty());
    }
}

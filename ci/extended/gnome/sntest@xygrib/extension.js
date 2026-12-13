// Test-only GNOME Shell extension: launches the desktop entry named in
// SNTEST_DESKTOP the way the dock does (with a startup notification and an
// XDG activation token) and logs when GNOME considers the launch finished.
// While a startup sequence is pending, GNOME shows the busy (spinning) cursor.
import GLib from 'gi://GLib';
import Shell from 'gi://Shell';
import Clutter from 'gi://Clutter';
import St from 'gi://St';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

export default class SnTest extends Extension {
    enable() {
        const id = GLib.getenv('SNTEST_DESKTOP');
        const t0 = GLib.get_monotonic_time();
        const log = m => printerr(`[sntest] ${((GLib.get_monotonic_time() - t0) / 1000).toFixed(0)} ms ${m}`);
        const tracker = Shell.WindowTracker.get_default();
        tracker.connect('startup-sequence-changed', (_o, seq) =>
            log(`sequence ${seq.get_id()} completed=${seq.get_completed()}`));
        // A virtual mouse, so the application gets pointer focus and sets
        // its cursor as it would under a real mouse.
        const seat = (global.stage.context?.get_backend() ?? Clutter.get_default_backend()).get_default_seat();
        const mouse = seat.create_virtual_device(Clutter.InputDeviceType.POINTER_DEVICE);
        const moveTo = (x, y) => mouse.notify_absolute_motion(GLib.get_monotonic_time(), x, y);
        // A virtual keyboard: with SNTEST_KEYS set, press the listed keys
        // (Clutter key names, e.g. "Right Right Left") one per second once
        // the application has a window.
        const keyboard = seat.create_virtual_device(Clutter.InputDeviceType.KEYBOARD_DEVICE);
        const keys = (GLib.getenv('SNTEST_KEYS') ?? '').split(' ').filter(k => k);
        let keysStarted = false;
        const pressKeys = () => {
            if (keysStarted || !keys.length) return;
            keysStarted = true;
            keys.forEach((k, i) => GLib.timeout_add(GLib.PRIORITY_DEFAULT, 3500 + 1000 * i, () => {
                const sym = Clutter[`KEY_${k}`];
                const focus = global.display.get_focus_window();
                log(`key ${k} (focus: ${focus?.get_title()} type=${focus?.get_window_type()})`);
                const t = GLib.get_monotonic_time();
                keyboard.notify_keyval(t, sym, Clutter.KeyState.PRESSED);
                keyboard.notify_keyval(t + 1000, sym, Clutter.KeyState.RELEASED);
                return false;
            }));
        };
        moveTo(5, 5);
        global.display.connect('window-created', (_d, w) => {
            log(`window-created title=${w.get_title()} wm_class=${w.get_wm_class()} type=${w.get_window_type()}`);
            if (keys.length) {
                // Give the window the keyboard focus, as a click on it would
                GLib.timeout_add(GLib.PRIORITY_DEFAULT, 500, () => {
                    if (w.get_window_type() === 0 && !w.get_transient_for())
                        w.activate(global.get_current_time());
                    return false;
                });
            }
            // SNTEST_CLICK="x,y": click there (window client coordinates)
            const click = GLib.getenv('SNTEST_CLICK');
            if (click && click.includes(',') && w.get_window_type() === 0 && !w.get_transient_for()) {
                const [cx, cy] = click.split(',').map(Number);
                GLib.timeout_add(GLib.PRIORITY_DEFAULT, 2500, () => {
                    const r = w.get_buffer_rect();
                    const fr = w.get_frame_rect();
                    // client area = buffer minus client-side shadow; use the frame rect
                    const x = fr.x + cx, y = fr.y + cy;
                    moveTo(x, y);
                    GLib.timeout_add(GLib.PRIORITY_DEFAULT, 200, () => {
                        const t = GLib.get_monotonic_time();
                        const [px, py] = global.get_pointer();
                        log(`click at ${x},${y} (pointer now ${px},${py}; frame ${fr.x},${fr.y} buffer ${r.x},${r.y})`);
                        mouse.notify_button(t, Clutter.BUTTON_PRIMARY, Clutter.ButtonState.PRESSED);
                        mouse.notify_button(t + 50000, Clutter.BUTTON_PRIMARY, Clutter.ButtonState.RELEASED);
                        return false;
                    });
                    return false;
                });
            }
            pressKeys();
            w.connect('notify::wm-class', () => log(`window app_id/wm_class=${w.get_wm_class()}`));
            const checkTitle = () => {
                if (w.get_title() === 'wayland-check' && !w._sntestMoved) {
                    w._sntestMoved = true;
                    GLib.timeout_add(GLib.PRIORITY_DEFAULT, 1500, () => { tryMove(w); return false; });
                }
            };
            w.connect('notify::title', checkTitle);
            checkTitle();
            // Which app GNOME gives the window (dock icon and name)
            for (const ms of [2500, 6000]) {
                GLib.timeout_add(GLib.PRIORITY_DEFAULT, ms, () => {
                    if (!w.get_title()?.startsWith('XyGrib'))
                        return false;
                    const app = tracker.get_window_app(w);
                    const known = Shell.AppSystem.get_default().lookup_app('org.opengribs.XyGrib.desktop');
                    let file = null;
                    try {
                        const name = known?.get_app_info()?.get_string('Icon');
                        file = name ? new St.IconTheme().lookup_icon(name, 48, 0)?.get_filename() : null;
                    } catch (e) { file = `lookup error ${e}`; }
                    log(`window app: id=${app?.get_id()} name=${app?.get_name()} window-backed=${app?.is_window_backed()} ` +
                        `icon=${app?.get_icon()?.to_string()} | launcher known=${!!known} icon file=${file}`);
                    return false;
                });
            }
        });
        // Move the test dialog as a title-bar drag would, and see whether
        // GNOME lets it go (an attached modal dialog stays on its parent).
        const tryMove = w => {
            const parent = w.get_transient_for();
            const r = w.get_frame_rect();
            log(`dialog: transient_for="${parent?.get_title()}" type=${w.get_window_type()} attached=${w.is_attached_dialog()}`);
            w.move_frame(true, r.x + 150, r.y + 100);
            GLib.timeout_add(GLib.PRIORITY_DEFAULT, 500, () => {
                const n = w.get_frame_rect();
                const moved = Math.abs(n.x - r.x - 150) <= 2 && Math.abs(n.y - r.y - 100) <= 2;
                log(`dialog moved: ${moved ? 'yes' : 'no'} (${r.x},${r.y} -> ${n.x},${n.y})`);
                return false;
            });
        };
        // Every second hover the centre of the largest window (the main
        // window), moving a little so the application sees motion.
        let k = 0;
        GLib.timeout_add(GLib.PRIORITY_DEFAULT, 1000, () => {
            const wins = global.get_window_actors().map(a => a.get_meta_window());
            let best = null, area = 0;
            for (const w of wins) {
                const r = w.get_frame_rect();
                if (r.width * r.height > area) { area = r.width * r.height; best = w; }
            }
            if (best) {
                const r = best.get_frame_rect();
                const x = r.x + r.width / 2 + (k % 2 ? 20 : -20), y = r.y + r.height / 2;
                moveTo(x, y);
                if (k % 5 === 0)
                    log(`pointer at ${x},${y} over "${best.get_title()}" (${wins.length} windows)`);
            }
            return ++k < 60;
        });
        GLib.timeout_add(GLib.PRIORITY_DEFAULT, 2000, () => {
            // GNOME starts in the overview, which takes all input; leave it
            // so that pointer and keyboard reach the application windows.
            log(`overview visible: ${Main.overview.visible}, leaving it`);
            Main.overview.hide();
            const spawn = GLib.getenv('SNTEST_SPAWN');
            if (spawn) {
                // Started like a double click on the AppImage file
                log(`launching ${spawn}`);
                GLib.spawn_command_line_async(spawn);
            } else {
                const app = Shell.AppSystem.get_default().lookup_app(id);
                log(`launching ${id}`);
                app.get_app_info().launch([], global.create_app_launch_context(0, -1));
            }
            let n = 0, was = -1;
            GLib.timeout_add(GLib.PRIORITY_DEFAULT, 250, () => {
                const pending = tracker.get_startup_sequences().length;
                if (pending !== was)
                    log(`pending startup sequences: ${pending}${pending ? ' (busy cursor)' : ''}`);
                was = pending;
                return ++n < 160;
            });
            return false;
        });
    }
    disable() {}
}

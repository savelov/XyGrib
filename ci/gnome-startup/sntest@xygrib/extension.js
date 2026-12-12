// Test-only GNOME Shell extension: launches the desktop entry named in
// SNTEST_DESKTOP the way the dock does (with a startup notification and an
// XDG activation token) and logs when GNOME considers the launch finished.
// While a startup sequence is pending, GNOME shows the busy (spinning) cursor.
import GLib from 'gi://GLib';
import Shell from 'gi://Shell';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

export default class SnTest extends Extension {
    enable() {
        const id = GLib.getenv('SNTEST_DESKTOP');
        const t0 = GLib.get_monotonic_time();
        const log = m => printerr(`[sntest] ${((GLib.get_monotonic_time() - t0) / 1000).toFixed(0)} ms ${m}`);
        const tracker = Shell.WindowTracker.get_default();
        tracker.connect('startup-sequence-changed', (_o, seq) =>
            log(`sequence ${seq.get_id()} completed=${seq.get_completed()}`));
        global.display.connect('window-created', (_d, w) => {
            log(`window-created title=${w.get_title()} wm_class=${w.get_wm_class()}`);
            w.connect('notify::wm-class', () => log(`window app_id/wm_class=${w.get_wm_class()} -> app=${tracker.get_window_app(w)?.get_id()}`));
        });
        GLib.timeout_add(GLib.PRIORITY_DEFAULT, 2000, () => {
            const app = Shell.AppSystem.get_default().lookup_app(id);
            log(`launching ${id}`);
            app.get_app_info().launch([], global.create_app_launch_context(0, -1));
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

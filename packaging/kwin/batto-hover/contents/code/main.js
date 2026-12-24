// Batto hover for KWin: tells the Batto daemon when the pointer enters or leaves the panel (where the
// tray is). The panel is the approximation: KWin does not expose the tray icon's own geometry.
const SERVICE = "org.batto.Batto";
const OBJECT_PATH = "/org/batto/Flyout";
const INTERFACE = "org.batto.Flyout";
const POLL_MS = 250;  // the hover is a rough approximation; 4 checks a second is enough

let pointerOverPanel = false;

function panels() {
    return workspace.windowList().filter(w => w.dock);
}

function containsPoint(rect, p) {
    return p.x >= rect.x && p.x < rect.x + rect.width && p.y >= rect.y && p.y < rect.y + rect.height;
}

function panelUnderPointer(p) {
    return panels().find(w => containsPoint(w.frameGeometry, p)) || null;
}

// The bottom panel on the active screen: the card is placed above its top edge by the daemon (layer-shell).
function bottomPanel() {
    const screenArea = workspace.activeScreen.geometry;
    const bottom = panels().filter(w => w.frameGeometry.y > screenArea.y + screenArea.height / 2);
    return bottom.length > 0 ? bottom[0] : null;
}

function tick() {
    const p = workspace.cursorPos;
    const panel = panelUnderPointer(p);
    if (panel !== null) {
        // The daemon decides whether this is the icon: it knows the icon position from the last click.
        pointerOverPanel = true;
        // The screen size tells the daemon which saved icon position applies (one per monitor setup).
        const screens = workspace.virtualScreenSize;
        callDBus(SERVICE, OBJECT_PATH, INTERFACE, "TrayPointer", Math.round(p.x), Math.round(p.y),
                 Math.round(screens.width), Math.round(screens.height));
    } else if (pointerOverPanel) {
        pointerOverPanel = false;
        callDBus(SERVICE, OBJECT_PATH, INTERFACE, "HoverTray", false);
    }
}

const timer = new QTimer();
timer.interval = POLL_MS;
timer.timeout.connect(tick);
timer.start();
console.log("batto-hover: started");

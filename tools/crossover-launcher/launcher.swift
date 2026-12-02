// Minimal macOS launcher for a game in a CrossOver bottle. It starts the game with
// CrossOver's wine and, once the game's window is on screen, hands it the focus.
// (Wine apps started from the background open behind other windows on current macOS,
// because an app can't bring itself forward; the launcher, which the user just
// clicked, is allowed to yield activation to it.)
// Settings come from the bundle's Info.plist: LauncherBottle, LauncherWorkdir,
// LauncherExe (Windows paths) and LauncherProcess (macOS app name, e.g. Armada.exe).
// With LauncherFullScreen=true it also puts the game window into macOS full screen (like
// the green button) through the Accessibility API. macOS asks once for permission
// (System Settings > Privacy & Security > Accessibility).
import AppKit

final class Launcher: NSObject, NSApplicationDelegate {
    let info = Bundle.main.infoDictionary ?? [:]
    func setting(_ k: String) -> String { info[k] as? String ?? "" }

    func windowOnScreen(_ pid: pid_t) -> Bool {
        guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] else { return false }
        return list.contains {
            ($0[kCGWindowOwnerPID as String] as? pid_t) == pid && (0..<1000).contains($0[kCGWindowLayer as String] as? Int ?? -1) &&   // fullscreen games may open above level 0
            (($0[kCGWindowBounds as String] as? [String: CGFloat])?["Height"] ?? 0) > 200
        }
    }

    func enterFullScreen(_ pid: pid_t) {
        let app = AXUIElementCreateApplication(pid)
        var value: CFTypeRef?
        AXUIElementCopyAttributeValue(app, kAXWindowsAttribute as CFString, &value)
        // the game's main window is the largest one with a title bar
        let windows = (value as? [AXUIElement]) ?? []
        func area(_ w: AXUIElement) -> CGFloat {
            var v: CFTypeRef?; var size = CGSize.zero
            AXUIElementCopyAttributeValue(w, kAXSizeAttribute as CFString, &v)
            if let v = v { AXValueGetValue(v as! AXValue, .cgSize, &size) }
            return size.width * size.height
        }
        if let main = windows.filter({ var s: DarwinBoolean = false
                AXUIElementIsAttributeSettable($0, "AXFullScreen" as CFString, &s); return s.boolValue })
            .max(by: { area($0) < area($1) }) {
            AXUIElementSetAttributeValue(main, "AXFullScreen" as CFString, kCFBooleanTrue)
        }
    }

    let wineURL = URL(fileURLWithPath: NSHomeDirectory() + "/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine")

    // Runs a program in the bottle and waits for it (used for the steps before the game).
    func runInBottle(_ args: [String]) {
        let p = Process()
        p.executableURL = wineURL
        p.arguments = ["--bottle", setting("LauncherBottle")] + args
        p.standardOutput = FileHandle.nullDevice
        p.standardError = FileHandle.nullDevice
        try? p.run()
        p.waitUntilExit()
    }

    func isRunning(_ name: String) -> Bool {
        NSWorkspace.shared.runningApplications.contains { $0.localizedName == name }
    }

    func applicationDidFinishLaunching(_ note: Notification) {
        // LauncherReleaseKeys: release modifier keys Wine still thinks are held. Cmd+Tab away from
        // a Wine window leaves Alt (the Command key) "down" bottle-wide, and typing stops working.
        if (info["LauncherReleaseKeys"] as? Bool) == true,
           let exe = Bundle.main.path(forResource: "releasekeys", ofType: "exe") {
            runInBottle([exe])
        }
        // LauncherStartSteam: for games started directly (not through steam.exe -applaunch), make
        // sure the bottle's Steam client is running first, because the game needs it.
        if (info["LauncherStartSteam"] as? Bool) == true && !isRunning("steamwebhelper.exe") {
            let steam = Process()
            steam.executableURL = wineURL
            steam.arguments = ["--bottle", setting("LauncherBottle"), "C:\\Program Files (x86)\\Steam\\steam.exe", "-silent"]
            steam.standardOutput = FileHandle.nullDevice
            steam.standardError = FileHandle.nullDevice
            try? steam.run()
            for _ in 0..<120 where !isRunning("steamwebhelper.exe") { Thread.sleep(forTimeInterval: 0.5) }
            Thread.sleep(forTimeInterval: 8)   // let Steam finish logging in
        }
        let wine = Process()
        wine.executableURL = wineURL
        wine.arguments = ["--bottle", setting("LauncherBottle"), "--workdir", setting("LauncherWorkdir"), setting("LauncherExe")]
            + (info["LauncherArgs"] as? [String] ?? [])
        // LauncherArgs: e.g. ["-applaunch", "70"] to start a game through steam.exe. Steam hands
        // the request to its running instance and exits, so then keep waiting for the game.
        let viaHandoff = info["LauncherArgs"] != nil
        // LauncherEnv: extra environment variables for the game (e.g. ARMADA_MOUSE_GAIN)
        if let extra = info["LauncherEnv"] as? [String: String] {
            wine.environment = ProcessInfo.processInfo.environment.merging(extra) { $1 }
        }
        wine.standardOutput = FileHandle.nullDevice
        wine.standardError = FileHandle.nullDevice
        do { try wine.run() } catch { NSApp.terminate(nil); return }
        let name = setting("LauncherProcess")
        var ticks = 0, seen = 0
        Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { timer in
            ticks += 1
            if let game = NSWorkspace.shared.runningApplications.first(where: { $0.localizedName == name }),
               self.windowOnScreen(game.processIdentifier) {
                // Wait 2 s more: activating while the game is still setting up its window
                // leaves that window without keyboard focus (and the menu bar over it).
                seen += 1
                if seen < 5 { return }
                timer.invalidate()
                if NSApp.isActive {   // only if the user hasn't switched to something else meanwhile
                    if #available(macOS 14.0, *) { NSApp.yieldActivation(to: game) }
                    game.activate(options: [.activateAllWindows])
                }
                let fullScreen = (self.info["LauncherFullScreen"] as? Bool) == true
                let trusted = !fullScreen || AXIsProcessTrustedWithOptions(
                    [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary)
                DispatchQueue.main.asyncAfter(deadline: .now() + 1) {
                    if fullScreen && trusted { self.enterFullScreen(game.processIdentifier) }
                    DispatchQueue.main.asyncAfter(deadline: .now() + 1) { NSApp.terminate(nil) }
                }
            } else if ticks > 480 || (!viaHandoff && !wine.isRunning) {   // 4 minutes, or wine gave up
                timer.invalidate(); NSApp.terminate(nil)
            }
        }
    }
}

let app = NSApplication.shared
let delegate = Launcher()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()

// Minimal macOS launcher for a game in a CrossOver bottle. It starts the game with
// CrossOver's wine and, once the game's window is on screen, hands it the focus.
// (Wine apps started from the background open behind other windows on current macOS,
// because an app can't bring itself forward; the launcher, which the user just
// clicked, is allowed to yield activation to it.)
// Settings come from the bundle's Info.plist: LauncherBottle, LauncherWorkdir,
// LauncherExe (Windows paths) and LauncherProcess (macOS app name, e.g. Armada.exe).
import AppKit

final class Launcher: NSObject, NSApplicationDelegate {
    let info = Bundle.main.infoDictionary ?? [:]
    func setting(_ k: String) -> String { info[k] as? String ?? "" }

    func windowOnScreen(_ pid: pid_t) -> Bool {
        guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] else { return false }
        return list.contains {
            ($0[kCGWindowOwnerPID as String] as? pid_t) == pid && ($0[kCGWindowLayer as String] as? Int) == 0 &&
            (($0[kCGWindowBounds as String] as? [String: CGFloat])?["Height"] ?? 0) > 200
        }
    }

    func applicationDidFinishLaunching(_ note: Notification) {
        let wine = Process()
        wine.executableURL = URL(fileURLWithPath: NSHomeDirectory() + "/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine")
        wine.arguments = ["--bottle", setting("LauncherBottle"), "--workdir", setting("LauncherWorkdir"), setting("LauncherExe")]
        wine.standardOutput = FileHandle.nullDevice
        wine.standardError = FileHandle.nullDevice
        do { try wine.run() } catch { NSApp.terminate(nil); return }
        let name = setting("LauncherProcess")
        var ticks = 0
        Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { timer in
            ticks += 1
            if let game = NSWorkspace.shared.runningApplications.first(where: { $0.localizedName == name }),
               self.windowOnScreen(game.processIdentifier) {
                timer.invalidate()
                if NSApp.isActive {   // only if the user hasn't switched to something else meanwhile
                    if #available(macOS 14.0, *) { NSApp.yieldActivation(to: game) }
                    game.activate(options: [.activateAllWindows])
                }
                DispatchQueue.main.asyncAfter(deadline: .now() + 1) { NSApp.terminate(nil) }
            } else if ticks > 240 || !wine.isRunning {   // 2 minutes, or wine gave up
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

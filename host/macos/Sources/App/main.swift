// Toucan 2 Helper: turns the Toucan2 trackpad's pinch into the macOS magnify
// gesture. See host/macos/README.md.
//
// SPDX-License-Identifier: MIT

import AppKit

let helperVersion = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String
    ?? "dev"
let arguments = Set(CommandLine.arguments.dropFirst())

if arguments.contains("--version") {
    print("Toucan 2 Helper \(helperVersion)")
    exit(0)
}

if arguments.contains("--self-test") {
    SelfTest.run()
}

// One instance is enough; a second tap would see every event twice.
if let bundleID = Bundle.main.bundleIdentifier,
   NSRunningApplication.runningApplications(withBundleIdentifier: bundleID).count > 1 {
    exit(0)
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)

let controller = PinchController(poster: GesturePoster(target: .system))
let statusMenu = StatusMenuController(controller: controller)

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationWillTerminate(_ notification: Notification) {
        controller.shutdown()
    }
}

let delegate = AppDelegate()
app.delegate = delegate

// `kill` and Ctrl-C quit the normal way, so an open gesture is closed first.
let terminationSignals = [SIGTERM, SIGINT].map { number -> DispatchSourceSignal in
    signal(number, SIG_IGN)
    let source = DispatchSource.makeSignalSource(signal: number, queue: .main)
    source.setEventHandler { NSApp.terminate(nil) }
    source.resume()
    return source
}

statusMenu.start()
app.run()
_ = terminationSignals

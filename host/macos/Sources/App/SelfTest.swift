// `--self-test`: checks the whole chain on the running macOS without touching
// any other application. Key events are handed to the controller directly
// (nothing is typed), and the gestures are posted to this process only.
//
// It answers the question a macOS update raises: does the private gesture
// event layout still arrive as a magnify event?
//
// SPDX-License-Identifier: MIT

import AppKit
import ApplicationServices

enum SelfTest {
    private static var failures = 0
    private static var received: [(magnification: Double, phase: NSEvent.Phase)] = []

    private static func check(_ condition: Bool, _ what: String) {
        print("\(condition ? "ok  " : "FAIL") \(what)")
        if !condition {
            failures += 1
        }
    }

    private static func keyEvent(_ keyCode: UInt16, down: Bool, flags: CGEventFlags) -> CGEvent? {
        let event = CGEvent(keyboardEventSource: nil, virtualKey: CGKeyCode(keyCode), keyDown: down)
        event?.flags = flags
        return event
    }

    /// One pinch step as the keyboard sends it. Returns how many of its six
    /// events the controller swallowed.
    private static func feedStep(_ controller: PinchController, key: UInt16) -> Int {
        let sequence: [(CGEventType, UInt16, Bool, CGEventFlags)] = [
            (.keyDown, KeyCode.f20, true, []),
            (.keyUp, KeyCode.f20, false, []),
            (.flagsChanged, 0x37, true, .maskCommand),
            (.keyDown, key, true, .maskCommand),
            (.keyUp, key, false, .maskCommand),
            (.flagsChanged, 0x37, false, []),
        ]
        var swallowed = 0
        for (type, keyCode, down, flags) in sequence {
            guard let event = keyEvent(keyCode, down: down, flags: flags) else {
                continue
            }
            if controller.handle(type: type, event: event) == nil {
                swallowed += 1
            }
        }
        return swallowed
    }

    /// The Chromium check on made-up bundles: by content, not by name.
    private static func checkChromiumDetection() {
        let fileManager = FileManager.default
        let root = fileManager.temporaryDirectory
            .appendingPathComponent("toucan2-helper-selftest-\(getpid())")
        defer { try? fileManager.removeItem(at: root) }

        func bundle(_ name: String, files: [String]) -> URL {
            let url = root.appendingPathComponent("\(name).app")
            for file in files {
                let path = url.appendingPathComponent(file)
                try? fileManager.createDirectory(at: path.deletingLastPathComponent(),
                                                 withIntermediateDirectories: true)
                fileManager.createFile(atPath: path.path, contents: nil)
            }
            return url
        }

        let browser = bundle("Browser", files: [
            "Contents/MacOS/Browser",
            "Contents/Frameworks/Browser Framework.framework/Versions/1.2.3/Helpers/chrome_crashpad_handler",
        ])
        let electron = bundle("Editor", files: [
            "Contents/Frameworks/Electron Framework.framework/Helpers/chrome_crashpad_handler",
        ])
        let shim = bundle("Web App", files: ["Contents/MacOS/app_mode_loader"])
        let native = bundle("Native", files: [
            "Contents/MacOS/Native", "Contents/Frameworks/Other.framework/Versions/A/Other",
        ])
        let bare = bundle("Bare", files: ["Contents/MacOS/Bare"])

        check(ChromiumDetector.isChromium(bundleURL: browser), "a Chromium browser bundle is recognised")
        check(ChromiumDetector.isChromium(bundleURL: electron), "an Electron app bundle is recognised")
        check(ChromiumDetector.isChromium(bundleURL: shim), "a Chrome web app shim is recognised")
        check(!ChromiumDetector.isChromium(bundleURL: native), "an app with other frameworks is not Chromium")
        check(!ChromiumDetector.isChromium(bundleURL: bare), "an app without frameworks is not Chromium")
        check(!ChromiumDetector.isChromium(bundleURL: root.appendingPathComponent("Missing.app")),
              "a missing bundle is not Chromium")

        // The real thing, where installed. Safari is always there.
        let safari = URL(fileURLWithPath: "/Applications/Safari.app")
        if fileManager.fileExists(atPath: safari.path) {
            check(!ChromiumDetector.isChromium(bundleURL: safari), "Safari is not Chromium")
        }
        for path in ["/Applications/Google Chrome.app", "/Applications/Helium.app"]
            where fileManager.fileExists(atPath: path) {
            check(ChromiumDetector.isChromium(bundleURL: URL(fileURLWithPath: path)),
                  "\((path as NSString).lastPathComponent) is recognised as Chromium")
        }
    }

    static func run() -> Never {
        setbuf(stdout, nil)
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)

        let suiteName = "local.toucan2.helper.selftest"
        guard let defaults = UserDefaults(suiteName: suiteName) else {
            print("FAIL could not open a private settings domain")
            exit(1)
        }
        defaults.removePersistentDomain(forName: suiteName)
        var targetIsChromium = false
        let controller = PinchController(poster: GesturePoster(target: .ownProcess), defaults: defaults) {
            PointerTargetInfo(name: "self-test", isChromium: targetIsChromium)
        }
        checkChromiumDetection()
        let step = controller.sensitivity.stepMagnification

        print("Accessibility permission for this process: \(AXIsProcessTrusted() ? "yes" : "no")")

        NSEvent.addLocalMonitorForEvents(matching: [.magnify]) { event in
            received.append((Double(event.magnification), event.phase))
            return event
        }
        var smartZooms = 0
        NSEvent.addLocalMonitorForEvents(matching: [.smartMagnify]) { event in
            smartZooms += 1
            return event
        }

        // Smart zoom: the F19 marker becomes one smart magnify event.
        if let down = keyEvent(KeyCode.f19, down: true, flags: []),
           let up = keyEvent(KeyCode.f19, down: false, flags: []) {
            check(controller.handle(type: .keyDown, event: down) == nil, "the smart zoom marker is swallowed")
            check(controller.handle(type: .keyUp, event: up) == nil, "and so is its key-up")
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) {
            check(smartZooms == 1, "one smart magnify event arrives (\(smartZooms) received)")
            check(received.isEmpty, "smart zoom produces no pinch")
            check(controller.smartZoomsConverted == 1, "it is counted for the menu")
        }

        // A chord typed by hand: no marker, must pass.
        if let typed = keyEvent(KeyCode.equal, down: true, flags: .maskCommand) {
            check(controller.handle(type: .keyDown, event: typed) != nil,
                  "Command+= without a marker is passed through")
        }

        // Three zoom-in steps and one zoom-out step, 60 ms apart.
        let keys = [KeyCode.equal, KeyCode.equal, KeyCode.equal, KeyCode.minus]
        var swallowed = 0
        for (index, key) in keys.enumerated() {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.2 + Double(index) * 0.06) {
                swallowed += feedStep(controller, key: key)
            }
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 1.6) {
            check(swallowed == keys.count * 6, "all \(keys.count * 6) events of the marked steps are swallowed")
            check(controller.stepsConverted == keys.count, "\(keys.count) steps converted")
            check(!received.isEmpty, "magnify events arrive (\(received.count) received)")
            check(received.first?.phase.contains(.began) == true, "the gesture starts with phase began")
            check(received.last?.phase.contains(.ended) == true, "the gesture finishes with phase ended")
            check(received.filter { $0.phase.contains(.began) }.count == 1, "one gesture for the whole pinch")
            let total = received.reduce(0.0) { $0 + $1.magnification }
            let expected = step * 2
            check(abs(total - expected) < 0.002,
                  String(format: "magnification adds up: %.4f, expected %.4f", total, expected))

            // Disabled: nothing is swallowed and no gesture is produced.
            received.removeAll()
            controller.isEnabled = false
            check(feedStep(controller, key: KeyCode.equal) == 0, "disabled: the whole step is passed through")
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 2.2) {
            check(received.isEmpty, "disabled: no magnify event is produced")
            controller.isEnabled = true

            // The system switched the tap off after a marker: the marker is forgotten.
            if let marker = keyEvent(KeyCode.f20, down: true, flags: []),
               let chord = keyEvent(KeyCode.equal, down: true, flags: .maskCommand) {
                _ = controller.handle(type: .keyDown, event: marker)
                _ = controller.handle(type: .tapDisabledByTimeout, event: marker)
                check(controller.handle(type: .keyDown, event: chord) != nil,
                      "after the tap was switched off a half-seen step is passed through")
            }

            // Quitting in the middle of a gesture closes it. The delay is
            // measured from here, so the gesture has begun but not finished.
            _ = feedStep(controller, key: KeyCode.minus)
            Timer.scheduledTimer(withTimeInterval: 0.04, repeats: false) { _ in
                controller.shutdown()
            }
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 3.0) {
            check(received.first?.phase.contains(.began) == true, "a gesture was open when quitting")
            check(received.last?.phase.contains(.ended) == true, "quitting closes the open gesture")
            let delivered = received.reduce(0.0) { $0 + $1.magnification }
            check(delivered < 0 && delivered > -step, "the undelivered rest of the step is dropped")

            // A Chromium browser under the pointer: the gesture is primed.
            received.removeAll()
            targetIsChromium = true
            _ = feedStep(controller, key: KeyCode.equal)
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 4.0) {
            let primed = received.reduce(0.0) { $0 + $1.magnification }
            let expected = step + 0.4995
            check(abs(primed - expected) < 0.002,
                  String(format: "Chromium target: priming frame plus the step arrive (%.4f, expected %.4f)",
                         primed, expected))
            check(received.filter { $0.magnification > 0.4 }.count == 1,
                  "the priming frame arrives as one event, not merged with a real frame")
            check(controller.lastTarget?.isChromium == true, "the target is remembered for the menu")

            // The correction switched off in the menu: no priming frame.
            received.removeAll()
            controller.primesChromium = false
            _ = feedStep(controller, key: KeyCode.equal)
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 5.0) {
            let plain = received.reduce(0.0) { $0 + $1.magnification }
            check(abs(plain - step) < 0.002,
                  String(format: "correction off: only the step arrives (%.4f, expected %.4f)", plain, step))

            // The pointer lookup itself must work without any permission.
            let pointer = PointerTarget().current()
            print("application under the pointer right now: \(pointer?.name ?? "none")"
                + (pointer?.isChromium == true ? " (Chromium)" : ""))

            defaults.removePersistentDomain(forName: suiteName)
            print(failures == 0 ? "PASS: pinch helper self-test" : "FAIL: \(failures) self-test check(s)")
            exit(failures == 0 ? 0 : 1)
        }

        app.run()
        exit(1)
    }
}

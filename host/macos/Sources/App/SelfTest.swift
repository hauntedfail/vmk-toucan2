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
        let controller = PinchController(poster: GesturePoster(target: .ownProcess), defaults: defaults)
        let step = controller.sensitivity.stepMagnification

        print("Accessibility permission for this process: \(AXIsProcessTrusted() ? "yes" : "no")")

        NSEvent.addLocalMonitorForEvents(matching: [.magnify]) { event in
            received.append((Double(event.magnification), event.phase))
            return event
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
            defaults.removePersistentDomain(forName: suiteName)
            print(failures == 0 ? "PASS: pinch helper self-test" : "FAIL: \(failures) self-test check(s)")
            exit(failures == 0 ? 0 : 1)
        }

        app.run()
        exit(1)
    }
}

// A window that shows the magnify gestures it receives. Pinch on the Toucan2
// with the pointer over it to see whether the helper works, without having to
// guess from another application's behaviour.
//
// SPDX-License-Identifier: MIT

import AppKit

final class MagnifyView: NSView {
    private(set) var scale: CGFloat = 1.0
    private(set) var eventCount = 0
    private var lastPhase = "-"

    override var acceptsFirstResponder: Bool { true }

    override func magnify(with event: NSEvent) {
        record(magnification: event.magnification, phase: event.phase)
    }

    func record(magnification: CGFloat, phase: NSEvent.Phase) {
        eventCount += 1
        scale = min(max(scale * (1 + magnification), 0.2), 8.0)
        if phase.contains(.began) {
            lastPhase = "began"
        } else if phase.contains(.ended) {
            lastPhase = "ended"
        } else if phase.contains(.changed) {
            lastPhase = "changed"
        }
        needsDisplay = true
    }

    /// Smart zoom toggles between the plain view and a zoomed one.
    override func smartMagnify(with event: NSEvent) {
        eventCount += 1
        scale = scale > 1.01 ? 1.0 : 2.0
        lastPhase = "smart zoom"
        needsDisplay = true
    }

    func reset() {
        scale = 1.0
        eventCount = 0
        lastPhase = "-"
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        NSColor.windowBackgroundColor.setFill()
        bounds.fill()

        let side = 80 * scale
        let square = NSRect(x: bounds.midX - side / 2, y: bounds.midY - side / 2 + 10,
                            width: side, height: side)
        NSColor.controlAccentColor.setFill()
        NSBezierPath(roundedRect: square, xRadius: 10 * scale, yRadius: 10 * scale).fill()

        let text = String(format: "倍率 %.2f   受信 %d 件   phase %@", scale, eventCount, lastPhase)
        let attributes: [NSAttributedString.Key: Any] = [
            .font: NSFont.monospacedDigitSystemFont(ofSize: 13, weight: .regular),
            .foregroundColor: NSColor.labelColor,
        ]
        let size = text.size(withAttributes: attributes)
        text.draw(at: NSPoint(x: bounds.midX - size.width / 2, y: 14), withAttributes: attributes)
    }
}

final class TestWindowController: NSObject {
    let view = MagnifyView(frame: NSRect(x: 0, y: 0, width: 460, height: 360))
    private var window: NSWindow?

    func show(activate: Bool) {
        if window == nil {
            let created = NSWindow(contentRect: view.frame,
                                   styleMask: [.titled, .closable, .resizable],
                                   backing: .buffered, defer: false)
            created.title = "Toucan 2 Helper テスト: この上で 2 本指 double tap / pinch"
            created.contentView = view
            created.isReleasedWhenClosed = false
            created.center()
            window = created
        }
        view.reset()
        if activate {
            NSApp.activate(ignoringOtherApps: true)
            window?.makeKeyAndOrderFront(nil)
        } else {
            window?.orderFrontRegardless()
        }
    }
}

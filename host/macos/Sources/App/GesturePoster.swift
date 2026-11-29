// Posts magnify (pinch) gesture events, the kind an Apple trackpad produces.
//
// macOS has no public API for creating these. The event layout used here is
// the one WebKit's test runner and several input utilities rely on: a CGEvent
// of type 29 (NSEventTypeGesture) whose private fields carry the HID event
// type "zoom", the magnification and the gesture phase. It may change with a
// macOS update; `--self-test` checks it against the running system.
//
// SPDX-License-Identifier: MIT

import AppKit
import ApplicationServices
import CoreGraphics
import Darwin

enum GestureEventLayout {
    static let gestureEventType: UInt32 = 29
    static let hidEventTypeField: UInt32 = 110
    static let magnificationField: UInt32 = 113
    static let phaseField: UInt32 = 132
    static let hidEventTypeZoom: Int64 = 8
    /// "Zoom toggle": the two-finger double tap, NSEventTypeSmartMagnify.
    static let hidEventTypeZoomToggle: Int64 = 22

    /// IOHIDEventPhaseBits.
    static func phaseBits(_ phase: GesturePhase) -> Int64 {
        switch phase {
        case .began: return 1
        case .changed: return 2
        case .ended: return 4
        }
    }
}

enum GestureTarget {
    /// The window under the pointer, like a real trackpad.
    case system
    /// Only this process. Used by the self-test so no other app is touched.
    case ownProcess
}

struct GesturePoster {
    let target: GestureTarget

    /// Smart zoom at the pointer: the application zooms to the content under
    /// it, or back out. One event, no phases.
    @discardableResult
    func postSmartZoom() -> Bool {
        guard let event = CGEvent(source: nil),
              let type = CGEventType(rawValue: GestureEventLayout.gestureEventType),
              let hidType = CGEventField(rawValue: GestureEventLayout.hidEventTypeField)
        else {
            return false
        }
        event.type = type
        event.flags = []
        event.setIntegerValueField(hidType, value: GestureEventLayout.hidEventTypeZoomToggle)
        send(event)
        return true
    }

    private func send(_ event: CGEvent) {
        switch target {
        case .system:
            event.post(tap: .cghidEventTap)
        case .ownProcess:
            if AXIsProcessTrusted() {
                event.postToPid(getpid())
            } else if let nsEvent = NSEvent(cgEvent: event) {
                // WindowServer drops CGEventPostToPid for untrusted ad-hoc test builds on
                // recent macOS. Converting through NSEvent(cgEvent:) still exercises AppKit's
                // private gesture-event decoder and NSApplication's local event monitor chain.
                DispatchQueue.main.async {
                    NSApplication.shared.postEvent(nsEvent, atStart: false)
                }
            }
        }
    }

    /// Returns false when the event could not be created.
    @discardableResult
    func post(_ frame: GestureFrame) -> Bool {
        guard let event = CGEvent(source: nil),
              let type = CGEventType(rawValue: GestureEventLayout.gestureEventType),
              let hidType = CGEventField(rawValue: GestureEventLayout.hidEventTypeField),
              let magnification = CGEventField(rawValue: GestureEventLayout.magnificationField),
              let phase = CGEventField(rawValue: GestureEventLayout.phaseField)
        else {
            return false
        }

        // A new event carries the current pointer position, which is where the
        // gesture has to land: the window under the pointer.
        event.type = type
        // No modifier may ride along: Command + pinch means something else.
        event.flags = []
        event.setIntegerValueField(hidType, value: GestureEventLayout.hidEventTypeZoom)
        event.setDoubleValueField(magnification, value: frame.magnification)
        event.setIntegerValueField(phase, value: GestureEventLayout.phaseBits(frame.phase))
        send(event)
        return true
    }
}

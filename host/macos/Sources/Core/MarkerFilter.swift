// Decides which key events belong to a pinch step sent by the keyboard.
//
// The Toucan2 firmware (src/cg_zoom.c) sends every pinch step as two taps:
// the F20 marker, then the standard zoom chord (Command+= / Command+-, or
// Ctrl+= / Ctrl+- on an endpoint whose Ctrl/GUI swap is off). This filter
// swallows a chord only when it directly follows a marker, and reports it as
// a zoom step. A chord typed by hand has no marker and passes untouched.
//
// A two-finger double tap on the trackpad arrives as a different marker, F19,
// with nothing after it. It is swallowed and reported as a smart zoom request.
//
// Pure logic: no AppKit, no event tap, no clock. Time is passed in.
//
// SPDX-License-Identifier: MIT

public enum KeyCode {
    /// macOS virtual key codes (kVK_F20, kVK_ANSI_Equal, kVK_ANSI_Minus).
    public static let f20: UInt16 = 0x5A
    public static let f19: UInt16 = 0x50
    public static let equal: UInt16 = 0x18
    public static let minus: UInt16 = 0x1B
}

public struct Modifiers: OptionSet, Sendable {
    public let rawValue: UInt8
    public init(rawValue: UInt8) { self.rawValue = rawValue }

    public static let command = Modifiers(rawValue: 1 << 0)
    public static let control = Modifiers(rawValue: 1 << 1)
    public static let shift = Modifiers(rawValue: 1 << 2)
    public static let option = Modifiers(rawValue: 1 << 3)

    /// The modifier the firmware puts on the zoom chord.
    static let chord: Modifiers = [.command, .control]
}

public enum KeyKind: Sendable {
    case keyDown, keyUp, flagsChanged
}

public struct KeyInput: Sendable {
    public let kind: KeyKind
    public let keyCode: UInt16
    public let modifiers: Modifiers
    public let isRepeat: Bool
    /// Seconds on any monotonic clock.
    public let time: Double

    public init(kind: KeyKind, keyCode: UInt16, modifiers: Modifiers, isRepeat: Bool, time: Double) {
        self.kind = kind
        self.keyCode = keyCode
        self.modifiers = modifiers
        self.isRepeat = isRepeat
        self.time = time
    }
}

public enum ZoomDirection: Sendable {
    case zoomIn, zoomOut
}

public struct FilterDecision: Equatable, Sendable {
    /// True: the event must not reach the applications.
    public let swallow: Bool
    /// Set on the event that completes a pinch step.
    public let step: ZoomDirection?
    /// True on the event that asks for smart zoom.
    public let smartZoom: Bool

    public init(swallow: Bool, step: ZoomDirection?, smartZoom: Bool = false) {
        self.swallow = swallow
        self.step = step
        self.smartZoom = smartZoom
    }

    static let pass = FilterDecision(swallow: false, step: nil)
    static let swallowed = FilterDecision(swallow: true, step: nil)
}

public struct MarkerFilter: Sendable {
    private enum State {
        case idle
        /// A marker was seen; the chord must start before `deadline`.
        case armed(deadline: Double)
        /// The chord key is down and was swallowed; its key-up is due.
        case chord(keyCode: UInt16, deadline: Double)
    }

    /// How long after the marker the chord may start, in seconds. The firmware
    /// sends both back to back; over Bluetooth that is a few tens of ms.
    public let window: Double
    /// How long a swallowed press waits for its release, in seconds. If the
    /// release is lost (the system can switch an event tap off for a moment),
    /// the filter gives up instead of eating a later, unrelated event.
    public let releaseWindow: Double

    private var state: State = .idle
    private var markerHeld = false
    private var smartMarkerHeld = false
    /// Chord modifiers that were already down when the marker arrived. They
    /// belong to the user and are never swallowed.
    private var heldAtMarker: Modifiers = []
    /// Chord modifiers whose press was swallowed and whose release is due.
    private var swallowedModifiers: Modifiers = []
    private var modifierDeadline = 0.0

    public init(window: Double = 0.15, releaseWindow: Double = 0.5) {
        self.window = window
        self.releaseWindow = releaseWindow
    }

    /// `canConvert` is false when the step could not be turned into a gesture
    /// (helper disabled, no permission). Then nothing is swallowed, so the
    /// chord reaches the application and performs the ordinary zoom.
    public mutating func handle(_ input: KeyInput, canConvert: Bool) -> FilterDecision {
        guard canConvert else {
            reset()
            return .pass
        }

        expire(at: input.time)

        switch input.kind {
        case .flagsChanged:
            return handleModifierChange(input)
        case .keyDown, .keyUp:
            if input.keyCode == KeyCode.f20 {
                return handleMarker(input)
            }
            if input.keyCode == KeyCode.f19 {
                return handleSmartZoomMarker(input)
            }
            return handleKey(input)
        }
    }

    /// Forget everything, for example after the event tap was switched off
    /// and events may have been missed.
    public mutating func reset() {
        state = .idle
        markerHeld = false
        smartMarkerHeld = false
        heldAtMarker = []
        swallowedModifiers = []
    }

    /// F19 stands alone, so it does not touch the pinch state.
    private mutating func handleSmartZoomMarker(_ input: KeyInput) -> FilterDecision {
        if input.kind == .keyUp {
            guard smartMarkerHeld else {
                return .pass
            }
            smartMarkerHeld = false
            return .swallowed
        }
        if input.isRepeat {
            return smartMarkerHeld ? .swallowed : .pass
        }
        smartMarkerHeld = true
        return FilterDecision(swallow: true, step: nil, smartZoom: true)
    }

    /// Drop what has waited too long, so a late event is judged on its own.
    private mutating func expire(at time: Double) {
        switch state {
        case let .armed(deadline) where time > deadline:
            state = .idle
        case let .chord(_, deadline) where time > deadline:
            state = .idle
        default:
            break
        }
        if !swallowedModifiers.isEmpty, time > modifierDeadline {
            swallowedModifiers = []
        }
    }

    private mutating func handleMarker(_ input: KeyInput) -> FilterDecision {
        if input.kind == .keyUp {
            guard markerHeld else {
                return .pass
            }
            markerHeld = false
            return .swallowed
        }
        if input.isRepeat {
            // A held marker is swallowed but opens no new window.
            return markerHeld ? .swallowed : .pass
        }
        markerHeld = true
        heldAtMarker = input.modifiers.intersection(.chord).subtracting(swallowedModifiers)
        state = .armed(deadline: input.time + window)
        return .swallowed
    }

    private mutating func handleModifierChange(_ input: KeyInput) -> FilterDecision {
        let chordModifiers = input.modifiers.intersection(.chord)

        // The release of a press we swallowed.
        if !swallowedModifiers.isEmpty, chordModifiers.isDisjoint(with: swallowedModifiers) {
            swallowedModifiers = []
            return .swallowed
        }

        // The chord's modifier going down, ahead of its key.
        if case .armed = state {
            let added = chordModifiers.subtracting(heldAtMarker).subtracting(swallowedModifiers)
            if !added.isEmpty {
                swallowedModifiers.formUnion(added)
                modifierDeadline = input.time + releaseWindow
                return .swallowed
            }
        }
        return .pass
    }

    private mutating func handleKey(_ input: KeyInput) -> FilterDecision {
        switch state {
        case .idle:
            return .pass

        case .armed:
            if input.kind == .keyUp {
                // A key the user let go of while pinching: keep waiting.
                return .pass
            }
            guard !input.isRepeat, !input.modifiers.isDisjoint(with: .chord),
                  let direction = Self.direction(of: input.keyCode)
            else {
                state = .idle
                return .pass
            }
            state = .chord(keyCode: input.keyCode, deadline: input.time + releaseWindow)
            return FilterDecision(swallow: true, step: direction)

        case let .chord(keyCode, _):
            guard input.keyCode == keyCode else {
                return .pass
            }
            if input.kind == .keyUp {
                state = .idle
                return .swallowed
            }
            if input.isRepeat {
                // Auto-repeat of the chord we swallowed; its key-up is still due.
                state = .chord(keyCode: keyCode, deadline: input.time + releaseWindow)
                return .swallowed
            }
            // A fresh press of the same key: our key-up was lost, this is the user's.
            state = .idle
            return .pass
        }
    }

    private static func direction(of keyCode: UInt16) -> ZoomDirection? {
        switch keyCode {
        case KeyCode.equal: return .zoomIn
        case KeyCode.minus: return .zoomOut
        default: return nil
        }
    }
}

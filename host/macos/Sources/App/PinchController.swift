// Connects the keyboard event tap, the marker filter, the smoother and the
// gesture poster. Everything here runs on the main thread.
//
// SPDX-License-Identifier: MIT

import ApplicationServices
import Foundation

enum Setting {
    static let enabled = "enabled"
    static let sensitivity = "sensitivity"
    static let chromiumPriming = "chromiumPriming"
}

enum HelperStatus: Equatable {
    case converting
    case disabled
    case needsPermission
}

final class PinchController {
    private let poster: GesturePoster
    private let defaults: UserDefaults
    private var filter = MarkerFilter()
    private var smoother: ZoomSmoother
    private var tap: CFMachPort?
    private var tapSource: CFRunLoopSource?
    private var timer: DispatchSourceTimer?

    /// Called on the main thread whenever `status` may have changed.
    var onStatusChange: (() -> Void)?

    private(set) var stepsConverted = 0
    private(set) var smartZoomsConverted = 0
    /// The application the last gesture went to, for the menu.
    private(set) var lastTarget: PointerTargetInfo?

    /// Looks up the application under the pointer when a gesture begins.
    private let target: () -> PointerTargetInfo?

    init(poster: GesturePoster, defaults: UserDefaults = .standard,
         target: @escaping () -> PointerTargetInfo? = PointerTarget().current) {
        self.poster = poster
        self.defaults = defaults
        self.target = target
        defaults.register(defaults: [Setting.enabled: true,
                                     Setting.sensitivity: Sensitivity.medium.rawValue,
                                     Setting.chromiumPriming: true])
        isEnabled = defaults.bool(forKey: Setting.enabled)
        primesChromium = defaults.bool(forKey: Setting.chromiumPriming)
        smoother = ZoomSmoother(stepMagnification: Self.sensitivity(in: defaults).stepMagnification)
    }

    // ---- settings ----------------------------------------------------------

    /// Kept in memory: it is read for every key event.
    var isEnabled: Bool {
        didSet {
            defaults.set(isEnabled, forKey: Setting.enabled)
            onStatusChange?()
        }
    }

    /// Whether a gesture over a Chromium application starts with the frame
    /// that takes the browser to its zoom threshold. Off, a Chromium browser
    /// reacts only to a long pinch; on, a page that handles zoom itself
    /// (maps, drawing tools) sees that frame as one large zoom step.
    var primesChromium: Bool {
        didSet {
            defaults.set(primesChromium, forKey: Setting.chromiumPriming)
            onStatusChange?()
        }
    }

    var sensitivity: Sensitivity {
        get { Self.sensitivity(in: defaults) }
        set {
            defaults.set(newValue.rawValue, forKey: Setting.sensitivity)
            // Takes effect with the next gesture; a running one finishes as it was.
            if !smoother.needsTicks {
                smoother = ZoomSmoother(stepMagnification: newValue.stepMagnification)
            }
            onStatusChange?()
        }
    }

    private static func sensitivity(in defaults: UserDefaults) -> Sensitivity {
        defaults.string(forKey: Setting.sensitivity).flatMap(Sensitivity.init(rawValue:)) ?? .medium
    }

    var status: HelperStatus {
        if tap == nil {
            return .needsPermission
        }
        return isEnabled ? .converting : .disabled
    }

    // ---- event tap ---------------------------------------------------------

    /// Creates the keyboard event tap. Returns false without Accessibility
    /// permission; then no key is intercepted and the keyboard's own zoom
    /// chord keeps working.
    @discardableResult
    func startTap() -> Bool {
        if tap != nil {
            return true
        }

        let mask = (1 << CGEventType.keyDown.rawValue) | (1 << CGEventType.keyUp.rawValue)
            | (1 << CGEventType.flagsChanged.rawValue)
        guard let port = CGEvent.tapCreate(
            tap: .cgSessionEventTap, place: .headInsertEventTap, options: .defaultTap,
            eventsOfInterest: CGEventMask(mask), callback: pinchTapCallback,
            userInfo: Unmanaged.passUnretained(self).toOpaque())
        else {
            return false
        }

        let source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, port, 0)
        CFRunLoopAddSource(CFRunLoopGetMain(), source, .commonModes)
        CGEvent.tapEnable(tap: port, enable: true)
        tap = port
        tapSource = source
        onStatusChange?()
        return true
    }

    /// The tap callback. Returns nil to swallow the event.
    func handle(type: CGEventType, event: CGEvent) -> Unmanaged<CGEvent>? {
        if type == .tapDisabledByTimeout || type == .tapDisabledByUserInput {
            // The system switched the tap off; without it every chord passes.
            // Events were missed meanwhile, so nothing half-seen may be kept.
            filter.reset()
            if let tap {
                CGEvent.tapEnable(tap: tap, enable: true)
            }
            return Unmanaged.passUnretained(event)
        }

        guard let input = KeyInput(type: type, event: event, time: ProcessInfo.processInfo.systemUptime)
        else {
            return Unmanaged.passUnretained(event)
        }
        return handle(input).swallow ? nil : Unmanaged.passUnretained(event)
    }

    @discardableResult
    func handle(_ input: KeyInput) -> FilterDecision {
        let decision = filter.handle(input, canConvert: isEnabled)
        if decision.smartZoom {
            poster.postSmartZoom()
            smartZoomsConverted += 1
        }
        if let step = decision.step {
            if !smoother.needsTicks {
                smoother = ZoomSmoother(stepMagnification: sensitivity.stepMagnification)
            }
            smoother.add(step, at: input.time)
            stepsConverted += 1
            startTicking()
        }
        return decision
    }

    /// Stop intercepting and close a gesture that is still open, so no
    /// application is left in the middle of a pinch. Call before quitting.
    func shutdown() {
        for frame in smoother.finish() {
            poster.post(frame)
        }
        timer?.cancel()
        timer = nil
        filter.reset()

        if let tap {
            CGEvent.tapEnable(tap: tap, enable: false)
            CFMachPortInvalidate(tap)
        }
        if let tapSource {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), tapSource, .commonModes)
        }
        tap = nil
        tapSource = nil
    }

    // ---- gesture output ----------------------------------------------------

    private func startTicking() {
        guard timer == nil else {
            return
        }
        let source = DispatchSource.makeTimerSource(queue: .main)
        source.schedule(deadline: .now(), repeating: .milliseconds(8), leeway: .milliseconds(1))
        source.setEventHandler { [weak self] in
            self?.tick()
        }
        timer = source
        source.resume()
    }

    private func tick() {
        if smoother.isAboutToBegin {
            // A Chromium browser under the pointer needs its threshold primed;
            // anything else must not get the priming frame.
            lastTarget = target()
            smoother.primesChromiumThreshold = primesChromium && (lastTarget?.isChromium ?? false)
        }
        for frame in smoother.tick(at: ProcessInfo.processInfo.systemUptime) {
            poster.post(frame)
        }
        if !smoother.needsTicks {
            timer?.cancel()
            timer = nil
        }
    }
}

private func pinchTapCallback(proxy: CGEventTapProxy, type: CGEventType, event: CGEvent,
                              userInfo: UnsafeMutableRawPointer?) -> Unmanaged<CGEvent>? {
    guard let userInfo else {
        return Unmanaged.passUnretained(event)
    }
    let controller = Unmanaged<PinchController>.fromOpaque(userInfo).takeUnretainedValue()
    return controller.handle(type: type, event: event)
}

extension KeyInput {
    /// A keyboard CGEvent as the marker filter sees it; nil for other events.
    init?(type: CGEventType, event: CGEvent, time: Double) {
        let kind: KeyKind
        switch type {
        case .keyDown: kind = .keyDown
        case .keyUp: kind = .keyUp
        case .flagsChanged: kind = .flagsChanged
        default: return nil
        }

        var modifiers: Modifiers = []
        if event.flags.contains(.maskCommand) { modifiers.insert(.command) }
        if event.flags.contains(.maskControl) { modifiers.insert(.control) }
        if event.flags.contains(.maskShift) { modifiers.insert(.shift) }
        if event.flags.contains(.maskAlternate) { modifiers.insert(.option) }

        self.init(kind: kind,
                  keyCode: UInt16(truncatingIfNeeded: event.getIntegerValueField(.keyboardEventKeycode)),
                  modifiers: modifiers,
                  isRepeat: event.getIntegerValueField(.keyboardEventAutorepeat) != 0,
                  time: time)
    }
}

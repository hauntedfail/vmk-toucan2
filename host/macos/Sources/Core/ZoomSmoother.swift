// Turns discrete pinch steps into the frames of one continuous magnify gesture.
//
// The keyboard reports a pinch as steps. A real trackpad reports a gesture:
// began, a stream of small magnification changes, ended. The smoother spreads
// every step over several frames, keeps one gesture open while steps keep
// arriving, and closes it after a pause. The magnification it hands out always
// adds up to exactly what the steps asked for.
//
// Pure logic: no AppKit, no timer. The caller ticks it with the current time.
//
// SPDX-License-Identifier: MIT

public enum GesturePhase: Sendable {
    case began, changed, ended
}

public struct GestureFrame: Equatable, Sendable {
    public let phase: GesturePhase
    /// Relative magnification of this frame; positive zooms in.
    public let magnification: Double
    /// True for the frame that only moves a Chromium browser to the edge of
    /// its zoom threshold. It is not part of the zoom the pinch asked for.
    public let primesThreshold: Bool

    public init(phase: GesturePhase, magnification: Double, primesThreshold: Bool = false) {
        self.phase = phase
        self.magnification = magnification
        self.primesThreshold = primesThreshold
    }
}

/// How much one pinch step magnifies.
public enum Sensitivity: String, CaseIterable, Sendable {
    case low, medium, high

    public var stepMagnification: Double {
        switch self {
        case .low: return 0.05
        case .medium: return 0.08
        case .high: return 0.12
        }
    }
}

/// Chromium's pinch threshold (RenderWidgetHostViewMac::PinchEvent). Within one
/// gesture a Chromium browser ignores the magnification until the product of
/// (1 + magnification) has left 0.667...1.5, "to avoid accidental pinches". A
/// real trackpad pinch crosses that with one large movement of the fingers; a
/// few keyboard pinch steps never do.
enum ChromiumThreshold {
    static let zoomIn = 1.5
    static let zoomOut = 0.667
    /// Where a priming frame puts the product: just inside the dead zone, so
    /// the next real frame is the one that crosses.
    static let primedIn = 1.4995
    static let primedOut = 0.6675
    /// Pause after a priming frame. See `ZoomSmoother.tick`.
    static let settleTime = 0.02
}

public struct ZoomSmoother: Sendable {
    /// Magnification of one step.
    public let stepMagnification: Double
    /// Share of the outstanding magnification delivered per tick.
    public let easing: Double
    /// Outstanding magnification at or below this is delivered in one frame.
    public let smallestFrame: Double
    /// Seconds without a step after which the gesture ends.
    public let endDelay: Double

    /// Set before a gesture begins when its target is a Chromium browser. The
    /// gesture then starts with a frame that takes the browser to the edge of
    /// its zoom threshold, so the pinch has an effect from its first step.
    /// Any other application would zoom by that frame: it must stay off there.
    public var primesChromiumThreshold = false

    private var pending = 0.0
    private var active = false
    private var lastActivity = 0.0

    /// Priming state of the running gesture.
    private var priming = false
    private var thresholdReached = false
    private var primedDirection: ZoomDirection?
    private var unusedProduct = 1.0
    private var holdUntil = 0.0

    public init(stepMagnification: Double = Sensitivity.medium.stepMagnification,
                easing: Double = 0.35, smallestFrame: Double = 0.002, endDelay: Double = 0.25) {
        self.stepMagnification = stepMagnification
        self.easing = easing
        self.smallestFrame = smallestFrame
        self.endDelay = endDelay
    }

    /// True when the next `tick` begins a new gesture. This is the moment to
    /// set `primesChromiumThreshold` for the application under the pointer.
    public var isAboutToBegin: Bool {
        !active && pending != 0
    }

    /// True while `tick` still has something to do.
    public var needsTicks: Bool {
        active || pending != 0
    }

    public mutating func add(_ direction: ZoomDirection, at time: Double) {
        pending += direction == .zoomIn ? stepMagnification : -stepMagnification
        lastActivity = time
    }

    /// The frame that moves the browser's unused product from 1 to the edge
    /// of the threshold on the side the pinch is heading for.
    private mutating func primingFrame(toward direction: ZoomDirection) -> GestureFrame {
        unusedProduct = direction == .zoomIn ? ChromiumThreshold.primedIn : ChromiumThreshold.primedOut
        return GestureFrame(phase: .changed, magnification: unusedProduct - 1, primesThreshold: true)
    }

    /// Ends the gesture now, dropping what was not delivered yet.
    public mutating func finish() -> [GestureFrame] {
        pending = 0
        guard active else {
            return []
        }
        active = false
        return [GestureFrame(phase: .ended, magnification: 0)]
    }

    /// Frames to post now. Call at a steady rate while `needsTicks` is true.
    public mutating func tick(at time: Double) -> [GestureFrame] {
        if !active {
            guard pending != 0 else {
                return []
            }
            active = true
            lastActivity = time
            // Decided once per gesture: the target cannot change in the middle.
            priming = primesChromiumThreshold
            thresholdReached = false
            primedDirection = nil
            unusedProduct = 1.0
            holdUntil = 0
            return [GestureFrame(phase: .began, magnification: 0)]
        }

        if pending != 0 {
            guard time >= holdUntil else {
                return []
            }
            let delta = abs(pending) <= smallestFrame ? pending : pending * easing

            if priming, !thresholdReached {
                let direction: ZoomDirection = delta > 0 ? .zoomIn : .zoomOut
                guard let primed = primedDirection else {
                    // Sent on its own and followed by a pause. An application
                    // merges magnify events that queue up; merged with a real
                    // frame this one would cross the threshold in a single
                    // event and be applied in full, a jump of 1.5x.
                    primedDirection = direction
                    holdUntil = time + ChromiumThreshold.settleTime
                    lastActivity = time
                    return [primingFrame(toward: direction)]
                }
                guard primed == direction else {
                    // The pinch turned before it crossed the threshold. Close
                    // this gesture and let the rest begin a new one: the
                    // target is looked up again, and the new gesture is primed
                    // for its own direction with an ordinary priming frame.
                    active = false
                    return [GestureFrame(phase: .ended, magnification: 0)]
                }
                unusedProduct *= 1 + delta
                thresholdReached = unusedProduct < ChromiumThreshold.zoomOut
                    || unusedProduct > ChromiumThreshold.zoomIn
            }

            pending -= delta
            lastActivity = time
            return [GestureFrame(phase: .changed, magnification: delta)]
        }

        guard time - lastActivity >= endDelay else {
            return []
        }
        active = false
        return [GestureFrame(phase: .ended, magnification: 0)]
    }
}

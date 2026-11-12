// Unit tests for the pure logic of the pinch helper. No AppKit, no event taps:
// compiled together with Sources/Core by scripts/test-host-app.sh.
//
// SPDX-License-Identifier: MIT

import Foundation

var failures = 0
var checks = 0

func check(_ condition: @autoclosure () -> Bool, _ message: String = "", file: String = #file,
           line: Int = #line) {
    checks += 1
    if !condition() {
        failures += 1
        let name = (file as NSString).lastPathComponent
        FileHandle.standardError.write("FAIL \(name):\(line) \(message)\n".data(using: .utf8)!)
    }
}

// ---- helpers ---------------------------------------------------------------

let cmd: Modifiers = [.command]
let ctrl: Modifiers = [.control]
let none: Modifiers = []
let pass = FilterDecision(swallow: false, step: nil)
let swallow = FilterDecision(swallow: true, step: nil)

func down(_ key: UInt16, _ mods: Modifiers = [], at time: Double, isRepeat: Bool = false) -> KeyInput {
    KeyInput(kind: .keyDown, keyCode: key, modifiers: mods, isRepeat: isRepeat, time: time)
}

func up(_ key: UInt16, _ mods: Modifiers = [], at time: Double) -> KeyInput {
    KeyInput(kind: .keyUp, keyCode: key, modifiers: mods, isRepeat: false, time: time)
}

func flags(_ mods: Modifiers, at time: Double) -> KeyInput {
    KeyInput(kind: .flagsChanged, keyCode: 0, modifiers: mods, isRepeat: false, time: time)
}

let keyA: UInt16 = 0x00

/// What the keyboard sends for one pinch step with the swap on (macOS mode):
/// F20 tap, then Command+key tap. macOS turns the modifier into flagsChanged
/// events around the key.
func pinchStep(_ key: UInt16, _ mods: Modifiers, at t: Double) -> [KeyInput] {
    [down(KeyCode.f20, at: t), up(KeyCode.f20, at: t + 0.010),
     flags(mods, at: t + 0.020), down(key, mods, at: t + 0.020),
     up(key, mods, at: t + 0.030), flags(none, at: t + 0.030)]
}

func run(_ filter: inout MarkerFilter, _ inputs: [KeyInput], canConvert: Bool = true) -> [FilterDecision] {
    inputs.map { filter.handle($0, canConvert: canConvert) }
}

func frames(_ smoother: inout ZoomSmoother, from start: Double, ticks: Int, every dt: Double = 0.008)
    -> [GestureFrame] {
    var out: [GestureFrame] = []
    for i in 0..<ticks {
        out += smoother.tick(at: start + Double(i) * dt)
    }
    return out
}

/// The magnification the pinch steps asked for: priming frames are not part of it.
func total(_ frames: [GestureFrame]) -> Double {
    frames.filter { $0.phase == .changed && !$0.primesThreshold }.reduce(0) { $0 + $1.magnification }
}

/// What an application without any threshold zooms to: every real frame counts.
func plainZoom(_ frames: [GestureFrame]) -> Double {
    frames.filter { $0.phase == .changed && !$0.primesThreshold }
        .reduce(1.0) { $0 * (1 + $1.magnification) }
}

/// How a Chromium browser treats a pinch, after RenderWidgetHostViewMac::PinchEvent:
/// within one gesture the updates are ignored until their product leaves
/// 0.667...1.5; the update that crosses and the later ones are applied.
struct ChromiumPinch {
    var zoom = 1.0
    var appliedScales: [Double] = []
    private var reached = false
    private var unused: Float = 1

    mutating func receive(_ frame: GestureFrame) {
        switch frame.phase {
        case .began:
            reached = false
            unused = 1
        case .changed:
            let scale = Float(1 + frame.magnification)
            if !reached {
                unused *= scale
                // As in the C++: a float compared against double literals.
                if Double(unused) < 0.667 || Double(unused) > 1.5 {
                    reached = true
                }
            }
            if reached {
                zoom *= Double(scale)
                appliedScales.append(Double(scale))
            }
        case .ended:
            break
        }
    }

    mutating func receive(_ frames: [GestureFrame]) {
        for frame in frames {
            receive(frame)
        }
    }
}

// ---- marker filter ---------------------------------------------------------

func testZoomInStepIsFullySwallowed() {
    var filter = MarkerFilter()
    let decisions = run(&filter, pinchStep(KeyCode.equal, cmd, at: 1.0))
    check(decisions.allSatisfy { $0.swallow }, "every event of a marked step is swallowed")
    check(decisions.compactMap { $0.step } == [.zoomIn], "exactly one zoom-in step")
    check(decisions[3].step == .zoomIn, "the step is reported on the chord key down")
}

func testZoomOutStep() {
    var filter = MarkerFilter()
    let decisions = run(&filter, pinchStep(KeyCode.minus, cmd, at: 1.0))
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomOut])
}

func testControlChordIsAcceptedToo() {
    // Swap off on this endpoint: the keyboard sends Ctrl+= instead of Command+=.
    var filter = MarkerFilter()
    let decisions = run(&filter, pinchStep(KeyCode.equal, ctrl, at: 1.0))
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomIn])
}

func testModifierReleaseBeforeKeyUpIsSwallowed() {
    // The last report clears key and modifier together; either order may arrive.
    var filter = MarkerFilter()
    let inputs = [down(KeyCode.f20, at: 1.0), up(KeyCode.f20, at: 1.01),
                  flags(cmd, at: 1.02), down(KeyCode.equal, cmd, at: 1.02),
                  flags(none, at: 1.03), up(KeyCode.equal, none, at: 1.03)]
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomIn])
    // Nothing is left armed afterwards.
    check(filter.handle(flags(cmd, at: 1.04), canConvert: true) == pass)
}

func testRapidStepsEachCount() {
    var filter = MarkerFilter()
    var inputs: [KeyInput] = []
    for i in 0..<5 {
        inputs += pinchStep(i % 2 == 0 ? KeyCode.equal : KeyCode.minus, cmd, at: 1.0 + Double(i) * 0.04)
    }
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomIn, .zoomOut, .zoomIn, .zoomOut, .zoomIn])
}

func testTypedChordWithoutMarkerPasses() {
    // Typing Command+= by hand must keep working.
    var filter = MarkerFilter()
    let inputs = [flags(cmd, at: 1.0), down(KeyCode.equal, cmd, at: 1.1),
                  up(KeyCode.equal, cmd, at: 1.2), flags(none, at: 1.3)]
    check(run(&filter, inputs) == [pass, pass, pass, pass])
}

func testChordAfterTheWindowPasses() {
    var filter = MarkerFilter(window: 0.15)
    check(filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true) == swallow)
    check(filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true) == swallow)
    let late = [flags(cmd, at: 1.30), down(KeyCode.equal, cmd, at: 1.30),
                up(KeyCode.equal, cmd, at: 1.31), flags(none, at: 1.31)]
    check(run(&filter, late) == [pass, pass, pass, pass], "a chord after the window is a typed chord")
}

func testChordAtTheWindowEdge() {
    var filter = MarkerFilter(window: 0.15)
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.15), canConvert: true).step == .zoomIn,
          "exactly at the deadline still counts")
    var late = MarkerFilter(window: 0.15)
    _ = late.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    check(late.handle(down(KeyCode.equal, cmd, at: 1.1501), canConvert: true) == pass)
}

func testOtherKeyAfterMarkerDisarms() {
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    check(filter.handle(down(keyA, at: 1.02), canConvert: true) == pass)
    check(filter.handle(up(keyA, at: 1.03), canConvert: true) == pass)
    // The marker is spent: a chord that follows is passed through.
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.04), canConvert: true) == pass)
}

func testUnrelatedKeyUpKeepsTheMarkerArmed() {
    // A key the user released while pinching must not cancel the step.
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    check(filter.handle(up(keyA, at: 1.005), canConvert: true) == pass)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.02), canConvert: true).step == .zoomIn)
}

func testChordWithoutModifierPasses() {
    // A bare = after a marker is not the zoom chord (firmware before 1.7.1).
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    check(filter.handle(down(KeyCode.equal, none, at: 1.02), canConvert: true) == pass)
    check(filter.handle(up(KeyCode.equal, none, at: 1.03), canConvert: true) == pass)
}

func testHeldPhysicalCommandDoesNotBreakPairing() {
    // Command is already down: no flagsChanged surrounds the chord.
    var filter = MarkerFilter()
    check(filter.handle(flags(cmd, at: 0.5), canConvert: true) == pass)
    let inputs = [down(KeyCode.f20, cmd, at: 1.0), up(KeyCode.f20, cmd, at: 1.01),
                  down(KeyCode.equal, cmd, at: 1.02), up(KeyCode.equal, cmd, at: 1.03)]
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomIn])
    // The real release of Command afterwards reaches the applications.
    check(filter.handle(flags(none, at: 2.0), canConvert: true) == pass)
}

func testKeyRepeatOfChordIsSwallowedOnce() {
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.02), canConvert: true).step == .zoomIn)
    let again = filter.handle(down(KeyCode.equal, cmd, at: 1.5, isRepeat: true), canConvert: true)
    check(again == swallow, "auto-repeat of the swallowed chord is swallowed without a new step")
    check(filter.handle(up(KeyCode.equal, cmd, at: 1.6), canConvert: true) == swallow)
}

func testTrailingModifierReleaseOnlyWithinTheWindow() {
    var filter = MarkerFilter(window: 0.15)
    let step = pinchStep(KeyCode.equal, cmd, at: 1.0)
    _ = run(&filter, Array(step.dropLast()))
    // The modifier release never came; a much later one belongs to the user.
    check(filter.handle(flags(none, at: 2.0), canConvert: true) == pass)
}

func testFailOpenWhenConversionIsUnavailable() {
    // No permission / disabled: everything passes, so the chord zooms the page.
    var filter = MarkerFilter()
    let decisions = run(&filter, pinchStep(KeyCode.equal, cmd, at: 1.0), canConvert: false)
    check(decisions.allSatisfy { $0 == pass })

    // Conversion lost in the middle of a step: the rest passes, nothing sticks.
    var half = MarkerFilter()
    let step = pinchStep(KeyCode.minus, cmd, at: 1.0)
    check(half.handle(step[0], canConvert: true) == swallow)
    check(run(&half, Array(step.dropFirst()), canConvert: false).allSatisfy { $0 == pass })
    check(run(&half, pinchStep(KeyCode.minus, cmd, at: 2.0)).compactMap { $0.step } == [.zoomOut])
}

func testMarkerUpWithoutDownPasses() {
    var filter = MarkerFilter()
    check(filter.handle(up(KeyCode.f20, at: 1.0), canConvert: true) == pass)
}

func testKeyAfterALostKeyUpIsNotMistakenForARepeat() {
    // The chord's key-up never arrived (the system switched the tap off for a
    // moment). A key the user types next must not be eaten.
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.02), canConvert: true).step == .zoomIn)
    check(filter.handle(down(KeyCode.equal, none, at: 1.20), canConvert: true) == pass,
          "a fresh key-down of the same key is the user's")
    check(filter.handle(up(KeyCode.equal, none, at: 1.25), canConvert: true) == pass)
}

func testChordStateExpires() {
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, at: 1.01), canConvert: true)
    _ = filter.handle(down(KeyCode.minus, cmd, at: 1.02), canConvert: true)
    // Long after the lost key-up even an auto-repeat is not ours any more.
    check(filter.handle(down(KeyCode.minus, cmd, at: 5.0, isRepeat: true), canConvert: true) == pass)
    check(filter.handle(up(KeyCode.minus, cmd, at: 5.1), canConvert: true) == pass)
}

func testPhysicalControlHeldDuringACommandChord() {
    // The user holds Ctrl; the chord adds Command. Only Command's press and
    // release are swallowed, as a pair.
    var filter = MarkerFilter()
    let both: Modifiers = [.command, .control]
    check(filter.handle(flags(ctrl, at: 0.5), canConvert: true) == pass)
    let inputs = [down(KeyCode.f20, ctrl, at: 1.0), up(KeyCode.f20, ctrl, at: 1.01),
                  flags(both, at: 1.02), down(KeyCode.equal, both, at: 1.02),
                  up(KeyCode.equal, both, at: 1.03), flags(ctrl, at: 1.03)]
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow }, "press and release of the chord modifier are both swallowed")
    check(decisions.compactMap { $0.step } == [.zoomIn])
    check(filter.handle(flags(none, at: 2.0), canConvert: true) == pass, "the real Ctrl release passes")
}

func testModifierThatWasAlreadyHeldIsNeverSwallowed() {
    var filter = MarkerFilter()
    check(filter.handle(flags(cmd, at: 0.5), canConvert: true) == pass)
    _ = filter.handle(down(KeyCode.f20, cmd, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f20, cmd, at: 1.01), canConvert: true)
    // Shift is added while Command stays down: not a chord modifier change.
    check(filter.handle(flags([.command, .shift], at: 1.02), canConvert: true) == pass)
    check(filter.handle(flags(none, at: 1.03), canConvert: true) == pass,
          "releasing a modifier whose press was not swallowed passes")
}

func testNextMarkerBeforeTheModifierRelease() {
    // The release of step one's modifier is late; step two has already begun.
    var filter = MarkerFilter()
    var inputs = Array(pinchStep(KeyCode.equal, cmd, at: 1.0).dropLast())
    inputs += [down(KeyCode.f20, cmd, at: 1.04), up(KeyCode.f20, cmd, at: 1.05),
               down(KeyCode.equal, cmd, at: 1.06), up(KeyCode.equal, cmd, at: 1.07),
               flags(none, at: 1.07)]
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow }, "the one swallowed press gets its one swallowed release")
    check(decisions.compactMap { $0.step } == [.zoomIn, .zoomIn])
    check(filter.handle(flags(cmd, at: 3.0), canConvert: true) == pass)
}

func testDisablingInTheMiddleForgetsTheMarker() {
    var filter = MarkerFilter()
    check(filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true) == swallow)
    check(filter.handle(up(KeyCode.f20, at: 1.01), canConvert: false) == pass)
    // Enabled again inside the old window: the marker must not still be armed.
    check(filter.handle(flags(cmd, at: 1.02), canConvert: true) == pass)
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.02), canConvert: true) == pass)
}

func testTwoMarkersInARowAreOneStep() {
    var filter = MarkerFilter()
    let inputs = [down(KeyCode.f20, at: 1.0), up(KeyCode.f20, at: 1.01)]
        + pinchStep(KeyCode.minus, cmd, at: 1.02)
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomOut])
}

func testMarkerAutoRepeatIsSwallowed() {
    var filter = MarkerFilter()
    check(filter.handle(down(KeyCode.f20, at: 1.0), canConvert: true) == swallow)
    check(filter.handle(down(KeyCode.f20, at: 1.5, isRepeat: true), canConvert: true) == swallow)
    check(filter.handle(up(KeyCode.f20, at: 1.6), canConvert: true) == swallow)
    // A held marker does not keep the window open.
    check(filter.handle(down(KeyCode.equal, cmd, at: 1.61), canConvert: true) == pass)
}

func testShiftedChordStillCounts() {
    // Shift held while pinching: the chord arrives as Command+Shift+=.
    var filter = MarkerFilter()
    let shifted: Modifiers = [.command, .shift]
    let inputs = [down(KeyCode.f20, [.shift], at: 1.0), up(KeyCode.f20, [.shift], at: 1.01),
                  flags(shifted, at: 1.02), down(KeyCode.equal, shifted, at: 1.02),
                  up(KeyCode.equal, shifted, at: 1.03), flags([.shift], at: 1.03)]
    let decisions = run(&filter, inputs)
    check(decisions.allSatisfy { $0.swallow })
    check(decisions.compactMap { $0.step } == [.zoomIn])
}

// ---- smart zoom marker -----------------------------------------------------

let smartZoom = FilterDecision(swallow: true, step: nil, smartZoom: true)

func testSmartZoomMarkerIsSwallowedAndReportedOnce() {
    // The firmware sends F19 for a two-finger double tap on the trackpad.
    var filter = MarkerFilter()
    check(filter.handle(down(KeyCode.f19, at: 1.0), canConvert: true) == smartZoom)
    check(filter.handle(down(KeyCode.f19, at: 1.4, isRepeat: true), canConvert: true) == swallow,
          "auto-repeat is not a second smart zoom")
    check(filter.handle(up(KeyCode.f19, at: 1.5), canConvert: true) == swallow)
    check(filter.handle(down(KeyCode.f19, at: 2.0), canConvert: true) == smartZoom)
    check(filter.handle(up(KeyCode.f19, at: 2.01), canConvert: true) == swallow)
}

func testSmartZoomMarkerPassesWhenConversionIsUnavailable() {
    var filter = MarkerFilter()
    check(filter.handle(down(KeyCode.f19, at: 1.0), canConvert: false) == pass)
    check(filter.handle(up(KeyCode.f19, at: 1.01), canConvert: false) == pass)
    // A key-up whose key-down was passed is passed too.
    check(filter.handle(down(KeyCode.f19, at: 2.0), canConvert: false) == pass)
    check(filter.handle(up(KeyCode.f19, at: 2.01), canConvert: true) == pass)
}

func testSmartZoomMarkerLeavesAPinchStepAlone() {
    var filter = MarkerFilter()
    _ = filter.handle(down(KeyCode.f19, at: 1.0), canConvert: true)
    _ = filter.handle(up(KeyCode.f19, at: 1.01), canConvert: true)
    let decisions = run(&filter, pinchStep(KeyCode.equal, cmd, at: 1.02))
    check(decisions.allSatisfy { $0.swallow && !$0.smartZoom })
    check(decisions.compactMap { $0.step } == [.zoomIn])
    // And a pinch marker does not turn the next key into a smart zoom.
    check(filter.handle(down(keyA, at: 2.0), canConvert: true) == pass)
}

// ---- zoom smoother ---------------------------------------------------------

func testIdleSmootherEmitsNothing() {
    var smoother = ZoomSmoother()
    check(frames(&smoother, from: 0, ticks: 50).isEmpty)
    check(!smoother.needsTicks)
}

func testOneStepIsOneCompleteGesture() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.add(.zoomIn, at: 1.0)
    check(smoother.needsTicks)
    let out = frames(&smoother, from: 1.0, ticks: 200)

    check(out.first == GestureFrame(phase: .began, magnification: 0), "starts with began")
    check(out.last == GestureFrame(phase: .ended, magnification: 0), "finishes with ended")
    check(out.filter { $0.phase == .began }.count == 1)
    check(out.filter { $0.phase == .ended }.count == 1)
    check(abs(total(out) - 0.08) < 1e-9, "the whole step is delivered, got \(total(out))")
    check(out.filter { $0.phase == .changed }.allSatisfy { $0.magnification > 0 })
    check(out.filter { $0.phase == .changed }.count > 3, "a step is spread over several frames")
    check(!smoother.needsTicks)
    check(frames(&smoother, from: 5.0, ticks: 20).isEmpty)
}

func testZoomOutIsNegative() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.add(.zoomOut, at: 1.0)
    let out = frames(&smoother, from: 1.0, ticks: 200)
    check(abs(total(out) + 0.08) < 1e-9)
    check(out.filter { $0.phase == .changed }.allSatisfy { $0.magnification < 0 })
}

func testStepsDuringAGestureExtendIt() {
    var smoother = ZoomSmoother(stepMagnification: 0.05, endDelay: 0.25)
    var out: [GestureFrame] = []
    var t = 1.0
    for _ in 0..<6 {
        smoother.add(.zoomIn, at: t)
        out += frames(&smoother, from: t, ticks: 10) // 80 ms between steps
        t += 0.08
    }
    out += frames(&smoother, from: t, ticks: 200)
    check(out.filter { $0.phase == .began }.count == 1, "one gesture for a continuous pinch")
    check(out.filter { $0.phase == .ended }.count == 1)
    check(abs(total(out) - 0.30) < 1e-9, "got \(total(out))")
}

func testGestureEndsOnlyAfterTheIdleDelay() {
    var smoother = ZoomSmoother(stepMagnification: 0.05, endDelay: 0.25)
    smoother.add(.zoomIn, at: 1.0)
    let early = frames(&smoother, from: 1.0, ticks: 25) // 200 ms
    check(!early.contains { $0.phase == .ended })
    check(smoother.needsTicks)
    let late = frames(&smoother, from: 1.2, ticks: 20) // up to 1.36
    check(late.filter { $0.phase == .ended }.count == 1)
}

func testSeparatePinchesAreSeparateGestures() {
    var smoother = ZoomSmoother()
    smoother.add(.zoomIn, at: 1.0)
    let first = frames(&smoother, from: 1.0, ticks: 200)
    smoother.add(.zoomOut, at: 10.0)
    let second = frames(&smoother, from: 10.0, ticks: 200)
    for gesture in [first, second] {
        check(gesture.first?.phase == .began)
        check(gesture.last?.phase == .ended)
        check(gesture.filter { $0.phase == .began }.count == 1)
    }
    check(abs(total(first) + total(second)) < 1e-9)
}

func testOppositeStepsCancel() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.add(.zoomIn, at: 1.0)
    smoother.add(.zoomOut, at: 1.0)
    let out = frames(&smoother, from: 1.0, ticks: 200)
    check(abs(total(out)) < 1e-9)
    check(out.filter { $0.phase == .began }.count == out.filter { $0.phase == .ended }.count,
          "a gesture that was begun is ended")
}

func testReversingMidGestureConservesTheTotal() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.add(.zoomIn, at: 1.0)
    var out = frames(&smoother, from: 1.0, ticks: 3)
    smoother.add(.zoomOut, at: 1.024)
    smoother.add(.zoomOut, at: 1.024)
    out += frames(&smoother, from: 1.024, ticks: 200)
    check(abs(total(out) + 0.08) < 1e-9, "got \(total(out))")
    check(out.filter { $0.phase == .began }.count == 1)
    check(out.last?.phase == .ended)
}

func testNoFrameIsLargerThanWhatIsPending() {
    var smoother = ZoomSmoother(stepMagnification: 0.10)
    for _ in 0..<20 { smoother.add(.zoomIn, at: 1.0) }
    let out = frames(&smoother, from: 1.0, ticks: 400)
    check(abs(total(out) - 2.0) < 1e-9)
    var delivered = 0.0
    for frame in out where frame.phase == .changed {
        delivered += frame.magnification
        check(delivered <= 2.0 + 1e-9, "never overshoots")
    }
}

func testFinishEndsARunningGestureAtOnce() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    check(smoother.finish().isEmpty, "nothing to finish while idle")

    smoother.add(.zoomIn, at: 1.0)
    check(smoother.finish().isEmpty, "a gesture that was never begun needs no end")
    check(!smoother.needsTicks, "the step that was not delivered is dropped")

    smoother.add(.zoomIn, at: 2.0)
    let begun = frames(&smoother, from: 2.0, ticks: 3)
    check(begun.first?.phase == .began)
    check(smoother.finish() == [GestureFrame(phase: .ended, magnification: 0)])
    check(!smoother.needsTicks)
    check(frames(&smoother, from: 2.1, ticks: 50).isEmpty, "nothing follows the end")
    check(smoother.finish().isEmpty, "finishing twice ends once")
}

// ---- Chromium zoom threshold ----------------------------------------------

func testWithoutPrimingChromiumIgnoresAShortPinch() {
    // The reason priming exists: three steps stay inside Chromium's dead zone.
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    var chromium = ChromiumPinch()
    var t = 1.0
    for _ in 0..<3 {
        smoother.add(.zoomIn, at: t)
        chromium.receive(frames(&smoother, from: t, ticks: 10))
        t += 0.08
    }
    chromium.receive(frames(&smoother, from: t, ticks: 200))
    check(chromium.zoom == 1.0, "unprimed: Chromium does not zoom at all")
}

func checkPrimedPinch(_ direction: ZoomDirection, steps: Int, stepMagnification: Double,
                      line: Int = #line) {
    var smoother = ZoomSmoother(stepMagnification: stepMagnification)
    smoother.primesChromiumThreshold = true
    var chromium = ChromiumPinch()
    var all: [GestureFrame] = []
    var t = 1.0
    for _ in 0..<steps {
        smoother.add(direction, at: t)
        all += frames(&smoother, from: t, ticks: 10)
        t += 0.08
    }
    all += frames(&smoother, from: t, ticks: 300)
    chromium.receive(all)

    let wanted = plainZoom(all)
    check(abs(chromium.zoom / wanted - 1) < 0.005,
          "Chromium zooms as far as an app without a threshold: \(chromium.zoom) vs \(wanted)", line: line)
    check(all.filter { $0.primesThreshold }.count == 1, "one priming frame per gesture", line: line)
    let expected = Double(steps) * stepMagnification * (direction == .zoomIn ? 1 : -1)
    check(abs(total(all) - expected) < 1e-9, "priming is not counted as zoom", line: line)
    // No visible jump: nothing Chromium applies is larger than a real frame.
    let largestReal = all.filter { $0.phase == .changed && !$0.primesThreshold }
        .map { abs($0.magnification) }.max() ?? 0
    check(chromium.appliedScales.allSatisfy { abs($0 - 1) <= largestReal + 1e-6 },
          "the priming frame itself is never applied", line: line)
    check(all.first?.phase == .began && all.last?.phase == .ended, line: line)
}

func testPrimedZoomInWorksInChromium() {
    checkPrimedPinch(.zoomIn, steps: 1, stepMagnification: Sensitivity.low.stepMagnification)
    checkPrimedPinch(.zoomIn, steps: 1, stepMagnification: Sensitivity.medium.stepMagnification)
    checkPrimedPinch(.zoomIn, steps: 4, stepMagnification: Sensitivity.high.stepMagnification)
}

func testPrimedZoomOutWorksInChromium() {
    checkPrimedPinch(.zoomOut, steps: 1, stepMagnification: Sensitivity.low.stepMagnification)
    checkPrimedPinch(.zoomOut, steps: 1, stepMagnification: Sensitivity.medium.stepMagnification)
    checkPrimedPinch(.zoomOut, steps: 4, stepMagnification: Sensitivity.high.stepMagnification)
}

func testPrimingIsOffByDefault() {
    var smoother = ZoomSmoother()
    check(!smoother.primesChromiumThreshold)
    smoother.add(.zoomIn, at: 1.0)
    check(!frames(&smoother, from: 1.0, ticks: 200).contains { $0.primesThreshold })
}

func testPrimingFrameStandsAlone() {
    // Applications merge magnify events that queue up. If the priming frame
    // and a real frame were merged, the sum would cross the threshold in one
    // event and Chromium would apply all of it: a 1.5x jump. So the priming
    // frame goes out on its own, and the real frame only after a pause.
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.primesChromiumThreshold = true
    smoother.add(.zoomIn, at: 1.0)

    var primeTime: Double?
    var firstRealTime: Double?
    for i in 0..<200 {
        let time = 1.0 + Double(i) * 0.008
        let out = smoother.tick(at: time)
        check(out.count <= 1, "one frame per tick")
        if out.contains(where: { $0.primesThreshold }) {
            primeTime = time
        } else if out.contains(where: { $0.phase == .changed }), firstRealTime == nil {
            firstRealTime = time
        }
    }
    check(primeTime != nil && firstRealTime != nil)
    if let primeTime, let firstRealTime {
        check(firstRealTime - primeTime >= 0.02, "pause after priming: \(firstRealTime - primeTime)")
    }
}

func testEveryGestureIsPrimedAgain() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.primesChromiumThreshold = true
    var chromium = ChromiumPinch()
    smoother.add(.zoomIn, at: 1.0)
    let first = frames(&smoother, from: 1.0, ticks: 300)
    smoother.add(.zoomOut, at: 10.0)
    let second = frames(&smoother, from: 10.0, ticks: 300)
    chromium.receive(first + second)
    check(first.filter { $0.primesThreshold }.count == 1)
    check(second.filter { $0.primesThreshold }.count == 1)
    check(abs(chromium.zoom / (plainZoom(first) * plainZoom(second)) - 1) < 0.005,
          "in then out in two gestures: \(chromium.zoom)")
}

func testReversalRightAfterPrimingStillZooms() {
    // Primed for zooming in, but the pinch turns before the first real frame.
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.primesChromiumThreshold = true
    var chromium = ChromiumPinch()
    smoother.add(.zoomIn, at: 1.0)
    var all = frames(&smoother, from: 1.0, ticks: 2) // began, priming frame
    check(all.last?.primesThreshold == true)
    smoother.add(.zoomOut, at: 1.016)
    smoother.add(.zoomOut, at: 1.016)
    all += frames(&smoother, from: 1.016, ticks: 300)
    chromium.receive(all)
    check(abs(total(all) + 0.08) < 1e-9)
    check(abs(chromium.zoom / plainZoom(all) - 1) < 0.005,
          "a turned pinch still zooms out: \(chromium.zoom) vs \(plainZoom(all))")

    // It does so by closing the gesture and starting a new one, so the target
    // is looked up again and no priming frame is larger than the ordinary one.
    check(all.filter { $0.phase == .began }.count == 2, "the turned pinch is a new gesture")
    check(all.filter { $0.phase == .ended }.count == 2)
    check(all.last?.phase == .ended)
    let primes = all.filter { $0.primesThreshold }.map { $0.magnification }
    check(primes.count == 2)
    check(primes.allSatisfy { $0 > -0.34 && $0 < 0.51 },
          "priming frames stay at their ordinary size: \(primes)")
}

func testReversalAfterTheThresholdNeedsNoSecondPriming() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.primesChromiumThreshold = true
    var chromium = ChromiumPinch()
    smoother.add(.zoomIn, at: 1.0)
    var all = frames(&smoother, from: 1.0, ticks: 12) // primed, crossed, zooming
    smoother.add(.zoomOut, at: 1.096)
    smoother.add(.zoomOut, at: 1.096)
    smoother.add(.zoomOut, at: 1.096)
    all += frames(&smoother, from: 1.096, ticks: 300)
    chromium.receive(all)
    check(all.filter { $0.primesThreshold }.count == 1, "the threshold is crossed once per gesture")
    check(all.filter { $0.phase == .began }.count == 1)
    check(abs(total(all) + 0.16) < 1e-9, "got \(total(all))")
    check(abs(chromium.zoom / plainZoom(all) - 1) < 0.005)
}

func testDefaultOutputIsExactlyTheUnprimedOne() {
    // Applications without a threshold must see what they saw before priming
    // existed: began, the eased frames of the step, ended. Nothing else.
    var smoother = ZoomSmoother(stepMagnification: 0.08, easing: 0.5, smallestFrame: 0.02)
    smoother.add(.zoomIn, at: 1.0)
    let out = frames(&smoother, from: 1.0, ticks: 100)
    let expected = [GestureFrame(phase: .began, magnification: 0),
                    GestureFrame(phase: .changed, magnification: 0.04),
                    GestureFrame(phase: .changed, magnification: 0.02),
                    GestureFrame(phase: .changed, magnification: 0.02),
                    GestureFrame(phase: .ended, magnification: 0)]
    check(out.count == expected.count, "\(out)")
    for (got, want) in zip(out, expected) {
        check(got.phase == want.phase && abs(got.magnification - want.magnification) < 1e-12
            && !got.primesThreshold, "\(got) vs \(want)")
    }
}

// ---- window under the pointer ----------------------------------------------

func window(_ pid: Int32, layer: Int = 0, alpha: Double = 1,
            x: Double, y: Double, w: Double, h: Double) -> WindowEntry {
    WindowEntry(layer: layer, alpha: alpha, bounds: CGRect(x: x, y: y, width: w, height: h),
                ownerPID: pid)
}

func testTopmostWindowUnderThePointerWins() {
    // Front to back, as the system lists them.
    let windows = [window(10, x: 100, y: 100, w: 300, h: 200),
                   window(20, x: 0, y: 0, w: 1000, h: 800)]
    check(WindowPicker.owner(at: CGPoint(x: 150, y: 150), in: windows) == 10)
    check(WindowPicker.owner(at: CGPoint(x: 600, y: 600), in: windows) == 20)
    check(WindowPicker.owner(at: CGPoint(x: 2000, y: 600), in: windows) == nil)
    check(WindowPicker.owner(at: CGPoint(x: 150, y: 150), in: []) == nil)
}

func testFloatingPanelAboveABrowserIsTheTarget() {
    // A picture-in-picture or always-on-top panel (layer 3) over a browser:
    // the gesture goes to the panel, so the panel decides about priming.
    let windows = [window(30, layer: 3, x: 100, y: 100, w: 200, h: 150),
                   window(20, x: 0, y: 0, w: 1000, h: 800)]
    check(WindowPicker.owner(at: CGPoint(x: 150, y: 150), in: windows) == 30)
    check(WindowPicker.owner(at: CGPoint(x: 500, y: 500), in: windows) == 20)
}

func testWindowsThatCannotBeTheTargetAreSkipped() {
    let windows = [window(1, layer: 25, x: 0, y: 0, w: 3000, h: 2000),   // status / overlay level
                   window(2, layer: 24, x: 0, y: 0, w: 3000, h: 24),     // menu bar
                   window(3, alpha: 0, x: 0, y: 0, w: 3000, h: 2000),    // invisible
                   window(4, layer: -2147483603, x: 0, y: 0, w: 3000, h: 2000), // desktop
                   window(5, x: 0, y: 0, w: 1000, h: 800)]
    check(WindowPicker.owner(at: CGPoint(x: 10, y: 10), in: windows) == 5)
    check(WindowPicker.owner(at: CGPoint(x: 2000, y: 1000), in: windows) == nil,
          "over the bare desktop there is no target")
}

func testWindowOnADisplayWithNegativeCoordinates() {
    // A display placed left of or above the main one.
    let windows = [window(7, x: -1920, y: -200, w: 1920, h: 1080)]
    check(WindowPicker.owner(at: CGPoint(x: -500, y: 100), in: windows) == 7)
    check(WindowPicker.owner(at: CGPoint(x: 5, y: 100), in: windows) == nil)
}

func testPrimingSettingDoesNotChangeARunningGesture() {
    var smoother = ZoomSmoother(stepMagnification: 0.08)
    smoother.add(.zoomIn, at: 1.0)
    var all = frames(&smoother, from: 1.0, ticks: 3)
    smoother.primesChromiumThreshold = true // the pointer moved over another app
    all += frames(&smoother, from: 1.024, ticks: 300)
    check(!all.contains { $0.primesThreshold }, "decided when the gesture begins")
}

func testSensitivityPresets() {
    check(Sensitivity.allCases.count == 3)
    check(Sensitivity.low.stepMagnification < Sensitivity.medium.stepMagnification)
    check(Sensitivity.medium.stepMagnification < Sensitivity.high.stepMagnification)
    check(Sensitivity(rawValue: "bogus") == nil)
    check(Sensitivity(rawValue: Sensitivity.medium.rawValue) == .medium)
}

// ---- runner ----------------------------------------------------------------

let tests: [(String, () -> Void)] = [
    ("zoom-in step is fully swallowed", testZoomInStepIsFullySwallowed),
    ("zoom-out step", testZoomOutStep),
    ("control chord is accepted too", testControlChordIsAcceptedToo),
    ("modifier release before key up", testModifierReleaseBeforeKeyUpIsSwallowed),
    ("rapid steps each count", testRapidStepsEachCount),
    ("typed chord without marker passes", testTypedChordWithoutMarkerPasses),
    ("chord after the window passes", testChordAfterTheWindowPasses),
    ("chord at the window edge", testChordAtTheWindowEdge),
    ("other key after marker disarms", testOtherKeyAfterMarkerDisarms),
    ("unrelated key up keeps the marker armed", testUnrelatedKeyUpKeepsTheMarkerArmed),
    ("chord without modifier passes", testChordWithoutModifierPasses),
    ("held physical Command", testHeldPhysicalCommandDoesNotBreakPairing),
    ("key repeat of chord", testKeyRepeatOfChordIsSwallowedOnce),
    ("trailing modifier release only within the window", testTrailingModifierReleaseOnlyWithinTheWindow),
    ("fail open when conversion is unavailable", testFailOpenWhenConversionIsUnavailable),
    ("marker up without down passes", testMarkerUpWithoutDownPasses),
    ("key after a lost key-up is not a repeat", testKeyAfterALostKeyUpIsNotMistakenForARepeat),
    ("chord state expires", testChordStateExpires),
    ("physical Ctrl held during a Command chord", testPhysicalControlHeldDuringACommandChord),
    ("modifier already held is never swallowed", testModifierThatWasAlreadyHeldIsNeverSwallowed),
    ("next marker before the modifier release", testNextMarkerBeforeTheModifierRelease),
    ("disabling in the middle forgets the marker", testDisablingInTheMiddleForgetsTheMarker),
    ("two markers in a row are one step", testTwoMarkersInARowAreOneStep),
    ("marker auto-repeat is swallowed", testMarkerAutoRepeatIsSwallowed),
    ("shifted chord still counts", testShiftedChordStillCounts),
    ("smart zoom marker is swallowed and reported once", testSmartZoomMarkerIsSwallowedAndReportedOnce),
    ("smart zoom marker passes when conversion is unavailable", testSmartZoomMarkerPassesWhenConversionIsUnavailable),
    ("smart zoom marker leaves a pinch step alone", testSmartZoomMarkerLeavesAPinchStepAlone),
    ("idle smoother emits nothing", testIdleSmootherEmitsNothing),
    ("one step is one complete gesture", testOneStepIsOneCompleteGesture),
    ("zoom out is negative", testZoomOutIsNegative),
    ("steps during a gesture extend it", testStepsDuringAGestureExtendIt),
    ("gesture ends only after the idle delay", testGestureEndsOnlyAfterTheIdleDelay),
    ("separate pinches are separate gestures", testSeparatePinchesAreSeparateGestures),
    ("opposite steps cancel", testOppositeStepsCancel),
    ("reversing mid-gesture conserves the total", testReversingMidGestureConservesTheTotal),
    ("no frame is larger than what is pending", testNoFrameIsLargerThanWhatIsPending),
    ("finish ends a running gesture at once", testFinishEndsARunningGestureAtOnce),
    ("without priming Chromium ignores a short pinch", testWithoutPrimingChromiumIgnoresAShortPinch),
    ("primed zoom-in works in Chromium", testPrimedZoomInWorksInChromium),
    ("primed zoom-out works in Chromium", testPrimedZoomOutWorksInChromium),
    ("priming is off by default", testPrimingIsOffByDefault),
    ("priming frame stands alone", testPrimingFrameStandsAlone),
    ("every gesture is primed again", testEveryGestureIsPrimedAgain),
    ("reversal right after priming still zooms", testReversalRightAfterPrimingStillZooms),
    ("priming setting does not change a running gesture", testPrimingSettingDoesNotChangeARunningGesture),
    ("reversal after the threshold needs no second priming", testReversalAfterTheThresholdNeedsNoSecondPriming),
    ("default output is exactly the unprimed one", testDefaultOutputIsExactlyTheUnprimedOne),
    ("topmost window under the pointer wins", testTopmostWindowUnderThePointerWins),
    ("floating panel above a browser is the target", testFloatingPanelAboveABrowserIsTheTarget),
    ("windows that cannot be the target are skipped", testWindowsThatCannotBeTheTargetAreSkipped),
    ("window on a display with negative coordinates", testWindowOnADisplayWithNegativeCoordinates),
    ("sensitivity presets", testSensitivityPresets),
]

for (name, test) in tests {
    let before = failures
    test()
    print("\(failures == before ? "PASS" : "FAIL") \(name)")
}
print("pinch helper core: \(tests.count) tests, \(checks) checks, \(failures) failed")
exit(failures == 0 ? 0 : 1)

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

func total(_ frames: [GestureFrame]) -> Double {
    frames.filter { $0.phase == .changed }.reduce(0) { $0 + $1.magnification }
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
    ("sensitivity presets", testSensitivityPresets),
]

for (name, test) in tests {
    let before = failures
    test()
    print("\(failures == before ? "PASS" : "FAIL") \(name)")
}
print("pinch helper core: \(tests.count) tests, \(checks) checks, \(failures) failed")
exit(failures == 0 ? 0 : 1)

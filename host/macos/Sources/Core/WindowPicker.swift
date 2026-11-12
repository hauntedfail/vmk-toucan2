// Picks the window a gesture at the pointer goes to.
//
// SPDX-License-Identifier: MIT

import CoreGraphics

/// One on-screen window, as far as the picker needs to know it.
public struct WindowEntry: Sendable {
    public let layer: Int
    public let alpha: Double
    /// Global display coordinates, origin top left, like the pointer position.
    public let bounds: CGRect
    public let ownerPID: Int32

    public init(layer: Int, alpha: Double, bounds: CGRect, ownerPID: Int32) {
        self.layer = layer
        self.alpha = alpha
        self.bounds = bounds
        self.ownerPID = ownerPID
    }
}

public enum WindowPicker {
    /// The menu bar's window level. Windows from here up are menus, status
    /// items and screen overlays, which do not take gestures.
    static let menuBarLayer = 24

    /// Owner of the frontmost window under `point` that can take a gesture.
    /// `windows` are ordered front to back, as the system lists them. Floating
    /// panels above the ordinary windows count: the gesture goes to them.
    public static func owner(at point: CGPoint, in windows: [WindowEntry]) -> Int32? {
        windows.first { window in
            window.layer >= 0 && window.layer < menuBarLayer && window.alpha > 0
                && window.bounds.contains(point)
        }?.ownerPID
    }
}

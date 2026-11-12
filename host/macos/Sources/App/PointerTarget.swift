// Which application is under the pointer, and is it a Chromium browser?
//
// A magnify gesture goes to the window under the pointer. Chromium browsers
// (Chrome, Helium, Edge, Brave, Arc, Electron apps, ...) ignore a pinch until
// it has passed a threshold, so their gestures need a priming frame
// (ZoomSmoother.primesChromiumThreshold). Every other application would zoom
// by that frame, so the target has to be known before a gesture begins.
//
// SPDX-License-Identifier: MIT

import AppKit
import CoreGraphics

enum ChromiumDetector {
    /// True when the bundle is built on Chromium: it ships Chromium's crash
    /// handler inside a framework, or it is one of Chrome's web app shims.
    /// Recognised by what the bundle contains, not by a list of names, so
    /// browsers nobody listed are covered too.
    static func isChromium(bundleURL: URL, fileManager: FileManager = .default) -> Bool {
        let contents = bundleURL.appendingPathComponent("Contents")
        if fileManager.fileExists(atPath: contents.appendingPathComponent("MacOS/app_mode_loader").path) {
            return true
        }

        let frameworks = contents.appendingPathComponent("Frameworks")
        guard let names = try? fileManager.contentsOfDirectory(atPath: frameworks.path) else {
            return false
        }
        for name in names where name.hasSuffix(".framework") {
            let framework = frameworks.appendingPathComponent(name)
            if hasCrashHandler(in: framework, fileManager: fileManager) {
                return true
            }
            // Chromium keeps one directory per installed version.
            let versions = framework.appendingPathComponent("Versions")
            for version in (try? fileManager.contentsOfDirectory(atPath: versions.path)) ?? [] {
                if hasCrashHandler(in: versions.appendingPathComponent(version), fileManager: fileManager) {
                    return true
                }
            }
        }
        return false
    }

    private static func hasCrashHandler(in directory: URL, fileManager: FileManager) -> Bool {
        fileManager.fileExists(atPath: directory.appendingPathComponent("Helpers/chrome_crashpad_handler").path)
    }
}

struct PointerTargetInfo: Equatable {
    let name: String
    let isChromium: Bool
}

final class PointerTarget {
    private var chromiumBundles: Set<URL> = []

    /// The application that owns the topmost ordinary window under the pointer.
    func current() -> PointerTargetInfo? {
        guard let pointer = CGEvent(source: nil)?.location,
              let pid = Self.ownerOfWindow(at: pointer),
              let app = NSRunningApplication(processIdentifier: pid)
        else {
            return nil
        }
        let name = app.localizedName ?? app.bundleIdentifier ?? "pid \(pid)"
        guard let bundleURL = app.bundleURL else {
            return PointerTargetInfo(name: name, isChromium: false)
        }
        return PointerTargetInfo(name: name, isChromium: isChromium(bundleURL))
    }

    /// Only a positive answer is remembered. A bundle that looked different
    /// for a moment (an update replacing it) is simply looked at again.
    private func isChromium(_ bundleURL: URL) -> Bool {
        if chromiumBundles.contains(bundleURL) {
            return true
        }
        let result = ChromiumDetector.isChromium(bundleURL: bundleURL)
        if result {
            chromiumBundles.insert(bundleURL)
        }
        return result
    }

    /// Asks the system for the on-screen windows, front to back. Only layer,
    /// opacity, position and owner are read; no title and no content, so no
    /// Screen Recording permission is involved.
    private static func ownerOfWindow(at point: CGPoint) -> pid_t? {
        let options: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
        guard let list = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else {
            return nil
        }
        let windows = list.compactMap { window -> WindowEntry? in
            guard let layer = window[kCGWindowLayer as String] as? Int,
                  let boundsValue = window[kCGWindowBounds as String] as? NSDictionary,
                  let bounds = CGRect(dictionaryRepresentation: boundsValue as CFDictionary),
                  let pid = window[kCGWindowOwnerPID as String] as? pid_t
            else {
                return nil
            }
            let alpha = window[kCGWindowAlpha as String] as? Double ?? 1
            return WindowEntry(layer: layer, alpha: alpha, bounds: bounds, ownerPID: pid)
        }
        return WindowPicker.owner(at: point, in: windows)
    }
}

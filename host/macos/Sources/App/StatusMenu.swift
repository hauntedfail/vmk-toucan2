// Menu bar item: status, on/off, sensitivity, test window, login item.
//
// SPDX-License-Identifier: MIT

import AppKit
import ServiceManagement

final class StatusMenuController: NSObject, NSMenuDelegate {
    private let controller: PinchController
    private let testWindow = TestWindowController()
    private let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
    private var permissionTimer: Timer?

    init(controller: PinchController) {
        self.controller = controller
        super.init()

        let menu = NSMenu()
        menu.delegate = self
        item.menu = menu
        controller.onStatusChange = { [weak self] in self?.refreshIcon() }
        refreshIcon()
    }

    /// Ask for Accessibility permission once, then wait for it.
    func start() {
        if controller.startTap() {
            return
        }
        let prompt = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        _ = AXIsProcessTrustedWithOptions(prompt)
        permissionTimer = Timer.scheduledTimer(withTimeInterval: 2.0, repeats: true) { [weak self] timer in
            guard let self else {
                timer.invalidate()
                return
            }
            if AXIsProcessTrusted(), self.controller.startTap() {
                timer.invalidate()
                self.permissionTimer = nil
            }
        }
    }

    private func refreshIcon() {
        let symbol: String
        switch controller.status {
        case .converting: symbol = "plus.magnifyingglass"
        case .disabled: symbol = "magnifyingglass"
        case .needsPermission: symbol = "exclamationmark.magnifyingglass"
        }
        let image = NSImage(systemSymbolName: symbol, accessibilityDescription: "Toucan 2 Helper")
        image?.isTemplate = true
        item.button?.image = image
        if image == nil {
            item.button?.title = "Pinch"
        }
    }

    // Rebuilt every time it opens, so it always shows the current state.
    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()

        let statusText: String
        switch controller.status {
        case .converting: statusText = "動作中"
        case .disabled: statusText = "停止中: 変換していない"
        case .needsPermission: statusText = "アクセシビリティ権限が必要"
        }
        menu.addItem(disabled(statusText))
        menu.addItem(disabled("スマートズーム: \(controller.smartZoomsConverted) 回"))
        menu.addItem(disabled("変換した pinch: \(controller.stepsConverted) 回"))
        if let target = controller.lastTarget {
            let kind: String
            if !target.isChromium {
                kind = "補正なし"
            } else {
                kind = controller.primesChromium ? "Chromium 系: 補正あり" : "Chromium 系: 補正は off"
            }
            menu.addItem(disabled("直前の対象: \(target.name) (\(kind))"))
        }
        menu.addItem(.separator())

        if controller.status == .needsPermission {
            menu.addItem(action("アクセシビリティ設定を開く…", #selector(openAccessibilitySettings)))
        } else {
            let toggle = action("変換する (スマートズームと pinch)", #selector(toggleEnabled))
            toggle.state = controller.isEnabled ? .on : .off
            menu.addItem(toggle)
        }

        let sensitivity = NSMenuItem(title: "感度", action: nil, keyEquivalent: "")
        let submenu = NSMenu()
        for (level, title) in [(Sensitivity.low, "弱"), (.medium, "中"), (.high, "強")] {
            let entry = action(title, #selector(chooseSensitivity(_:)))
            entry.representedObject = level.rawValue
            entry.state = controller.sensitivity == level ? .on : .off
            submenu.addItem(entry)
        }
        sensitivity.submenu = submenu
        menu.addItem(sensitivity)

        let priming = action("Chromium 系 browser の補正", #selector(togglePriming))
        priming.state = controller.primesChromium ? .on : .off
        menu.addItem(priming)

        menu.addItem(action("テスト画面を開く", #selector(openTestWindow)))
        menu.addItem(.separator())

        let login = action("ログイン時に起動", #selector(toggleLoginItem))
        login.state = SMAppService.mainApp.status == .enabled ? .on : .off
        menu.addItem(login)
        menu.addItem(action("終了", #selector(quit)))
    }

    private func disabled(_ title: String) -> NSMenuItem {
        let entry = NSMenuItem(title: title, action: nil, keyEquivalent: "")
        entry.isEnabled = false
        return entry
    }

    private func action(_ title: String, _ selector: Selector) -> NSMenuItem {
        let entry = NSMenuItem(title: title, action: selector, keyEquivalent: "")
        entry.target = self
        return entry
    }

    @objc private func toggleEnabled() {
        controller.isEnabled.toggle()
    }

    @objc private func togglePriming() {
        controller.primesChromium.toggle()
    }

    @objc private func chooseSensitivity(_ sender: NSMenuItem) {
        if let raw = sender.representedObject as? String, let level = Sensitivity(rawValue: raw) {
            controller.sensitivity = level
        }
    }

    @objc private func openTestWindow() {
        testWindow.show(activate: true)
    }

    @objc private func openAccessibilitySettings() {
        let pane = "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"
        if let url = URL(string: pane) {
            NSWorkspace.shared.open(url)
        }
    }

    @objc private func toggleLoginItem() {
        do {
            if SMAppService.mainApp.status == .enabled {
                try SMAppService.mainApp.unregister()
            } else {
                try SMAppService.mainApp.register()
            }
        } catch {
            let alert = NSAlert()
            alert.messageText = "ログイン項目を変更できなかった"
            alert.informativeText = error.localizedDescription
            alert.runModal()
        }
    }

    @objc private func quit() {
        NSApp.terminate(nil)
    }
}

// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick

Text {
    id: icon
    property string name: "laptop"

    readonly property var glyphMap: ({
        "cast":      "\ue307", // cast
        "transfer":  "\ue8d4", // swap_horiz
        "bolt":      "\uea0b", // bolt
        "leaf":      "\uea35", // eco
        "gauge":     "\ue9e4", // speed
        "flame":     "\uef55", // local_fire_department
        "battery":   "\ue1a5", // battery_std
        "shield":    "\ue8e8", // verified_user
        "refresh":   "\ue627", // sync
        "mic":       "\ue029", // mic
        "mic_off":   "\ue02b", // mic_off
        "sparkle":   "\ue65f", // auto_awesome
        "calc":      "\uea5f", // calculate
        "note":      "\ue745", // edit_note
        "scissors":  "\uf08b", // content_cut
        "monitor":   "\ueaa2", // monitor_heart
        "gear":      "\ue8b8", // settings
        "laptop":    "\ue320", // laptop_mac
        "panel":     "\ue75e", // widgets
        "sun":       "\ue518", // light_mode
        "moon":      "\ue51c", // dark_mode
        "copy":      "\uf08a", // content_copy
        "close":     "\ue5cd", // close
        "tune":      "\ue429", // tune
        "min":       "\ue15b", // remove
        "max":       "\ue3c6", // crop_square
        "restore":   "\ue3e0", // filter_none
        "keyboard":  "\ue312"  // keyboard
    })

    width: 22
    height: 22

    text: glyphMap[name] !== undefined ? glyphMap[name] : "\ue320"
    font.family: materialIconFont
    font.pixelSize: Math.round(Math.min(width, height))
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    renderType: Text.NativeRendering
    color: "#1E293B"
}

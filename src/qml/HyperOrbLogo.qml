// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick

Item {
    id: orb
    property real size: 48
    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    // Purple orb (top-left, largest)
    Rectangle {
        width: orb.size * 0.56
        height: width
        radius: width / 2
        x: orb.size * 0.04
        y: orb.size * 0.06
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#7C6BFF" }
            GradientStop { position: 1.0; color: "#A78BFA" }
        }
    }

    // Mint green orb (top-right)
    Rectangle {
        width: orb.size * 0.38
        height: width
        radius: width / 2
        x: orb.size * 0.60
        y: orb.size * 0.22
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#34D399" }
            GradientStop { position: 1.0; color: "#6EE7B7" }
        }
    }

    // Coral orange orb (bottom-center)
    Rectangle {
        width: orb.size * 0.34
        height: width
        radius: width / 2
        x: orb.size * 0.34
        y: orb.size * 0.60
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#FF785A" }
            GradientStop { position: 1.0; color: "#FFB088" }
        }
    }
}

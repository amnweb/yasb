import QtQuick
import Yasb.AppWindow

// Calculates the average color of a cover
Canvas {
    property url cover
    property url loaded
    property color tone: "transparent"
    readonly property color tint: Qt.hsla(Math.max(0, tone.hslHue), Math.min(0.6, tone.hslSaturation),
        Colors.dark ? 0.32 : 0.82, 1)

    width: 16
    height: 16
    opacity: 0
    onCoverChanged: {
        if (loaded.toString() !== "")
            unloadImage(loaded)
        loaded = cover
        // Keep the last color until the new cover has been loaded
        if (cover.toString() === "") {
            tone = "transparent"
            return
        }
        loadImage(cover)
        // onImageLoaded isn't called for a cover that is already in memory
        if (isImageLoaded(cover))
            requestPaint()
    }
    onImageLoaded: requestPaint()

    Behavior on tone {
        ColorAnimation {
            duration: 400
        }
    }

    onPaint: {
        if (!isImageLoaded(cover))
            return
        const context = getContext("2d")
        context.clearRect(0, 0, 16, 16)
        context.drawImage(cover, 0, 0, 16, 16)
        const pixels = context.getImageData(0, 0, 16, 16).data
        const sum = [0, 0, 0]
        for (let index = 0; index < pixels.length; index += 4) {
            sum[0] += pixels[index]
            sum[1] += pixels[index + 1]
            sum[2] += pixels[index + 2]
        }
        tone = Qt.rgba(sum[0] / 65280, sum[1] / 65280, sum[2] / 65280, 1)
    }
}

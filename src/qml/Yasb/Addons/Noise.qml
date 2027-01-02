import QtQuick

// A gradient with only a few shades has visible stripes. Draw it together with its background in a layer with 16 bits
// per color (RGBA16F) and put this on top. The noise is too weak to see, but it blends the shades into each other.
Image {
    source: "noise.png"
    fillMode: Image.Tile
    smooth: false
    opacity: 1 / 255
}

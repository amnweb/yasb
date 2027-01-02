import Yasb.Bar

// A thin line along the screen edge with a separate island for each group of widgets. The widgets are set in
// config.yaml. This file controls the appearance of the bar, for example railHeight, edgeRadius, color and border.
IslandBar {
    color: theme.bar.background
    border.width: 1
    border.color: theme.bar.border
    railHeight: 1
    radius: 16
    edgeRadius: 16
    padding: 12
    spacing: 10
}

import Yasb.Bar

// A bar with rounded corners and a border. The distance to the screen edges is set with margin in config.yaml, and so
// are the widgets. This file controls the appearance of the bar, for example its color, radius, border, padding and
// spacing.
Bar {
    color: theme.bar.background
    border.width: 1
    border.color: theme.bar.border
    radius: 8
    padding: 12
    spacing: 12
}

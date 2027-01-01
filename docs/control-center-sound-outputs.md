# Control Center sound output buttons

The optional `sound_outputs` section displays currently active playback devices and selects the Windows default output when clicked. It updates when devices are added, removed or change state. The active device has the `active` CSS class. Disabled and disconnected endpoints are not shown.

Add `sound_outputs` to `sections_order` if you have configured that list, and enable the section:

```yaml
widgets:
  control_center:
    type: yasb.control_center.ControlCenterWidget
    options:
      sections_order: [system_controls, quick_actions, sound_outputs, sliders, power, media]
      sections:
        sound_outputs:
          show: true
          columns: 4     # 1-4 buttons per row
          button_size: 80 # square size in pixels, 48-200
          max_rows: 2    # 1-10 visible rows; extra devices scroll
          title: "Sound output" # empty string hides the title
          label_mode: icon # text, icon, or both
          default_icon: "🔈"
          icons: # first case-insensitive substring match wins
            headset: "🎧"
            headphones: "🎧"
            speaker: "🔊"
            monitor: "🖥"
```

The section is disabled by default. The default mode is `text`; `icon` and `both` use the first case-insensitive device-name match from `icons`, falling back to `default_icon`. The mapping is configurable, so it can include model names and any glyph supported by the chosen font. Names can wrap inside each button; hover to see the full device name. `button_size` is fixed in pixels, so choose a size and number of columns that fit your popup. Device selection uses the same Windows audio service and default-device role as the existing volume source selector.

Example styling in `styles.css`:

```css
.control-center-menu .section.sound-outputs { padding: 8px 16px; }
.control-center-menu .sound-outputs .title { color: #fff; font-weight: 600; }
.control-center-menu .sound-outputs .output-scroll,
.control-center-menu .sound-outputs .output-grid { background: transparent; border: none; }
.control-center-menu .sound-outputs .output-button { background: #383a3d; border: none; border-radius: 12px; }
.control-center-menu .sound-outputs .output-button:hover { background: #505459; }
.control-center-menu .sound-outputs .output-button.active { background: #587d9a; }
.control-center-menu .sound-outputs .output-icon { font-family: "Segoe UI Emoji"; font-size: 26px; }
.control-center-menu .sound-outputs .output-name { color: #fff; font-size: 11px; }
.control-center-menu .sound-outputs .output-empty { color: #aaa; }
```

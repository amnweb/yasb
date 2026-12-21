# Addons

An addon is a widget, theme, layout or whole config that someone shared for YASB. You can find and install them in the
YASB Addons window or with `yasbc addons`. Both do the same thing. The same tools also copy the built-in widgets so you
can change their options, and keep those copies up to date.

## Find and install

### In the Addons window

Open **YASB Addons** from YASB's tray menu. **Home** lists the addons in
[amnweb/yasb-addons](https://github.com/amnweb/yasb-addons), sorted into Widgets, Themes, Layouts and Configs. Open
one to see its pictures and description, then install it. **Installed** lists your addons and copies of YASB's widgets,
with **Update all**, and **Install from a GitHub link...** for an addon that isn't in yasb-addons.
**How to** explains what the window does and how to install, turn on, turn off and remove an addon.

### With yasbc

Search YASB's widgets and yasb-addons by name, id, description, author or type:

```powershell
yasbc addons search clock
```

See everything about one: its newest version, author, whole description, its folder in yasb-addons, the version you
have, what changed in the newest version, and its homepage and release notes link if it has them. Add `--versions` to
see only the versions you can install:

```powershell
yasbc addons show amnweb.clock
```

Install an addon by its id, the one the search shows:

```powershell
yasbc addons install amnweb.clock
```

`--version 2` installs that version instead of the newest. `--force` replaces an addon you already have.

## Use what you installed

An addon's id is its author's GitHub name and its own name, with a dot, such as `amnweb.clock`. Each type goes into its
own folder in your config folder, and config.yaml refers to it by id:

- A widget goes to `widgets\amnweb.clock`. Add `amnweb.clock` to a bar's widgets.
- A theme goes to `themes\amnweb.nord`. Set a bar's `theme: amnweb.nord`.
- A layout goes to `layouts\amnweb.rounded`. Set a bar's `layout: amnweb.rounded`.

```yaml
bars:
  yasb-bar:
    theme: amnweb.nord
    layout: amnweb.rounded
    widgets:
      right:
        - amnweb.clock
```

See [Configuration](./Configuration) for the rest of config.yaml.

### A config

A config addon replaces your whole config folder. YASB asks first, then saves yours as a ZIP file in
`%USERPROFILE%\.config\yasb-backups`, named after the config it was, such as `backup_mine_2026-11-26_101500.zip`. Your
`.env` file, `.git` folder and YASB's log are left untouched. If YASB is running, it stops while the files are replaced
and restarts afterwards.

## Change one of YASB's own widgets

YASB's own widgets keep their options in their QML file. To change them, install the widget by its name:

```powershell
yasbc addons install Clock
```

This writes `widgets\Clock\Clock.qml` in your config folder, with every option that has a value, and its comments:

```qml
import Yasb.Widgets

// YASB's Clock with its settings; change any value here
Clock {
    settings {
        // ... every option of the Clock
    }
}
```

Change what you like and save. YASB uses your copy from then on. Delete the `widgets\Clock` folder to go back to YASB's
own options. `--full` copies the whole widget instead, so you can change more than its options. A widget without options
can only be copied this way.

### When YASB updates its widget

Your copy records which version of the widget it came from. When a YASB update ships a new version of that widget, YASB
uses the built-in widget instead of your copy and shows an alert that your copy is out of date. Update the copy:

```powershell
yasbc addons update Clock
```

The new copy keeps every value you changed, and lists any option the widget no longer has. A copy made with
`--full` can't be updated this way: install it again with `--full --force`.

## Updates

`yasbc addons update` lists what has a newer version: your addons, and your copies of YASB's widgets.

```powershell
yasbc addons update amnweb.clock
yasbc addons update --all
```

`--all` updates everything except a config, because that replaces your whole config folder. Update a config by its id.
`yasbc addons list` shows the addons you installed from yasb-addons or a GitHub link, and copies of YASB's widgets,
with their version and where they came from. Your own widgets, themes and layouts aren't listed, as nothing can update
them.

An update replaces the addon's folder. If you changed files in it, YASB asks first, as the update replaces your changes.

### Disabled addons

When an addon, or one version of it, breaks something, the maintainers of yasb-addons can disable it. YASB then doesn't
offer or install it. What you have installed stays: `yasbc addons update` and the Addons window say why it is disabled.
An update never goes back to an older version: to leave a disabled version, install an older one yourself, or wait for
a newer one.

### Addons with known problems

Every addon is checked against the newest YASB. When a version has problems, its author is told, and the Addons window
and `yasbc addons install` warn you. You can still install it, but some parts may not work. `yasbc addons show` gives a
link to the problems.

## From a GitHub link

An addon that isn't in yasb-addons can be installed from its GitHub repository:

```powershell
yasbc addons install https://github.com/amnweb/clock
```

YASB's developers haven't reviewed it, so YASB shows a warning and asks first. An addon runs with your user rights:
it can read, change and delete your files. Install one only if you trust its author.

An id that is already in yasb-addons can't be installed from a link. The id names the addon's folder and is what
config.yaml refers to, so two addons can't share one. Install the one from yasb-addons, or change the id in the
`manifest.json` of the one on GitHub.

## Share your own

Put your widget, theme, layout or config in a public GitHub repository, with a `manifest.json` at its root:

```json
{
  "id": "yourname.clock",
  "type": "widget",
  "title": "Clock",
  "description": "A clock with the date under it",
  "version": 1,
  "released": "2026-11-30"
}
```

- `id`: your GitHub name and the addon's name, with a dot, in lower case. The name starts with a letter and has only
  letters and digits.
- `type`: `widget`, `theme`, `layout` or `config`.
- `title` and `description`: text on one line each.
- `version`: a whole number. Raise it for each update, so `yasbc addons update` offers it.
- `released`: the date of this version, as `YYYY-MM-DD`.
- `homepage`, optional: the addon's own page, such as its GitHub repository.
- `releaseNotesUrl`, optional: the full notes of this version, such as its release on GitHub.

`yasbc addons show` prints both links for an addon in yasb-addons. Each starts with `https://`.

The repository holds the addon's QML file, named after the part of the id after the dot, such as `clock.qml`, or
`config.yaml` for a config, and any other files it needs, such as icons, more QML files or a `qmldir`. Files and
folders whose names start with a dot are left out, and an addon can't hold `.exe` or `.dll` files. Others then install it with your repository's link.

A config can bring addons along, such as `widgets/yourname.clock`. One may keep its own `manifest.json`, but its `id`
must be the name of its folder, exactly. Otherwise YASB takes it for a copy and doesn't update it, and yasb-addons
rejects the config.

**Where your addon saves files.** An addon called `yourname.clock` has two folders on the PC it's installed on:

- `C:\Users\you\.config\yasb\widgets\yourname.clock`: the files from your ZIP. An update deletes this folder and
  puts the new version in, so don't save anything here.
- `C:\Users\you\AppData\Local\YASB\data\yourname.clock`: its [DataFolder](./(Type)-DataFolder). Save every file here,
  such as settings or a cache. It stays when the addon updates.

Don't save anywhere else in `C:\Users\you\AppData\Local\YASB` either. That folder is YASB's and other addons'.
yasb-addons tests every addon and doesn't accept one that saves a file anywhere other than its data folder. If your
addon runs a script that saves a file, give the script the path from `dataFolder.file()`.

To list it in the Addons window, it has to be in [amnweb/yasb-addons](https://github.com/amnweb/yasb-addons).

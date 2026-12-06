# Tests

## Running them

```bash
pip install -e .[test]
python -m pytest
```

You can also run one folder or one file:

```bash
python -m pytest tests/cloud
python -m pytest tests/win32/test_structs.py
```

The tests never touch your real YASB setup. `tests/conftest.py` points `YASB_CONFIG_HOME` and
`LOCALAPPDATA` at a temporary folder, and Qt runs offscreen, so no windows pop up.

## What's in here

The folders follow `src/core`, so a test sits where its code does: the test for `core/services/taskbar`
is `services/test_taskbar.py`, and the one for `core/utils/worker.py` is `utils/test_worker.py`. The
top folder keeps only `conftest.py` and this file.

| Folder | What it checks |
|---|---|
| `services/` | The services behind the QML widgets in `core/services`, such as the taskbar, updates and `Process`, and the built-in widget that uses each one: that it loads, shows its data and runs its actions. Windows, the network and other programs are faked unless a test says otherwise. |
| `bar/` | The bar window: building it with each config option, its place on the screen, auto-hide, animations and the context menu, plus the island bar's islands, rail, border and edge curves in every combination. Registering it as a Windows app bar is faked. |
| `app/` | The application in `core/app`: the tray icon, the updater and the alert dialog. |
| `utils/` | Helpers in `core/utils`, such as the `Environment` singleton and `run_in_worker`. |
| `qml/` | Finding the widget files a bar uses (`core/widget_files.py`), the qmltypes generated for the Python types (`core/qml_typegen.py`), and writing `.qmlls.ini` and `.qmllint.ini` (`core/qml_ini.py`). |
| `win32/` | Our ctypes code against the real Windows SDK, plus window helpers tested on real windows. |
| `cloud/` | YASB Cloud: API errors, encryption, backups, restores, settings. None of them contact the real server. |
| `smoke/` | Every module imports, every config schema builds, and no dependency is in `BLOCKED_PACKAGES` in `test_dependencies.py` (pywin32, for one). |
| `support/` | Helpers the tests share. |

## Writing a test

Add a file named `test_<something>.py` to the folder that matches where your code lives in `src/core`, or
make that folder, with an empty `__init__.py`, if it's not here yet. Each test is a function whose name
starts with `test_` and checks things with `assert`. This one is from `cloud/test_footer_reason.py`:

```python
from core.cloud.models import Access
from core.cloud.ui.window import _reason


def test_never_having_subscribed_is_not_an_expiry():
    assert _reason(Access(reason="no_subscription")) == "No active subscription"
```

A few things that help:

- `src` is on the import path, so import YASB code as `core.something`.
- Ask for the `qapp` fixture if your test creates Qt objects, such as QML components, windows or timers.
- Use pytest's `tmp_path` for files and `monkeypatch` to swap a function or an environment variable
  for one test.
- Don't call real servers or depend on hardware. CI runs on GitHub's Windows machines (x64 and ARM64),
  which have no GPU, Bluetooth or Wi-Fi.
- When you fix a bug, the best test is one that fails before your fix and passes after it.

## The Windows checks

A mistake in ctypes code doesn't raise a Python error. If a struct is missing a field, or a function
is declared to return 4 bytes when Windows returns 8, YASB reads garbage or crashes without a
traceback. The tests in `win32/` catch that before it ships.

They collect every ctypes struct, function declaration and constant in `src/core`, then ask the
Windows SDK about each one: its size, its field offsets, its return and argument types, its value.
To get those answers they write a small C++ program, compile it with Visual Studio's compiler and run
it. Then they compare the answers with our Python code. If `MIB_IF_ROW2` were missing its last field,
you'd see:

```text
sizeof is 1344, the SDK's MIB_IF_ROW2 is 1352
```

For this you need Visual Studio or the Build Tools with the "Desktop development with C++" workload.
Without it these checks are skipped on your PC; set `YASB_REQUIRE_SDK=1` to make them fail instead,
which is what CI does. The answers are cached in `.pytest_cache`, and the last lines of the output say
which compiler and SDK were used.

Some checks in `win32/` don't need the compiler:

- Every function we use must exist in its DLL (`user32.dll` has `GetWindowLongW` but no `GetWindowLong`).
- Every function we call has `argtypes` and `restype`.
- Only the modules in `src/core/utils/win32/bindings` load DLLs, each with its own `WinDLL`. Nothing uses
  `ctypes.windll`, `oledll` or `cdll`.
- Structs live in `structs.py` and COM interfaces in the bindings. `OWN_CTYPES_MODULES` in `specs.py` lists
  the modules that keep their own ctypes code.
- Errors are read with `GetLastError()` from `core.utils.win32.bindings.kernel32`.
- `test_bindings.py` runs the bindings and the window helpers on real Windows.

With the compiler, one more check fails on an integer constant outside `constants.py`, `undocumented.py`
and the bindings when the Windows SDK declares its name.

### The files

| File | What it does | Do you edit it? |
|---|---|---|
| `test_*.py` | The checks themselves | Only to add a new kind of check |
| `specs.py` | Python names that differ from the SDK (`WNDCLASS` for `WNDCLASSW`), and things that aren't in the SDK at all (undocumented functions, vendor SDK constants, AMD, NVIDIA) | Yes, when a check asks for it |
| `known_issues.py` | Problems we know about but haven't fixed yet | Only to delete entries |
| `probe.py` | Writes, compiles and runs the C++ program | Only its `HEADERS` list, when a check asks for it |
| `msvc.py` | Finds Visual Studio's compiler | No |
| `foreign.py`, `discovery.py` | Find the ctypes code in `src/core` | No |
| `abi.py` | Compares Python types with C types | No |
| `conftest.py` | Runs the C++ program once and caches its answers | No |

### When a check fails

| Message | What to do |
|---|---|
| `sizeof is 1344, the SDK's MIB_IF_ROW2 is 1352` | The struct doesn't match Windows. Fix its fields. |
| `BatteryLifePercent: c_byte is signed int(1), BatteryLifePercent is unsigned int(1): signedness differs` | Use a type with the SDK's sign (`BYTE` here), or 255 reads back as -1. Enum fields may use either sign. |
| `argtypes has 4 entries, the SDK takes 5 parameters` | Fix the function's `argtypes`. |
| `restype c_int is signed int(4), the SDK returns signed int(8)` | Fix the function's `restype`. |
| `X returns pointer(8) but has no restype` | Declare `restype` and `argtypes`, like the files in `src/core/utils/win32/bindings` do. |
| `user32.dll does not export GetWindowLong` | Call the name the DLL really has, here `GetWindowLongW`. |
| `X is not declared by the SDK headers` | Check the spelling. If it's right, add its header to `HEADERS` in `win32/probe.py` (Microsoft Learn lists the header under Requirements). An undocumented Windows value goes in `src/core/utils/win32/undocumented.py`. Only undocumented functions (`NOT_IN_SDK`) and vendor SDK constants (`CONSTANTS_NOT_IN_SDK`) go in `specs.py`. |

### Known issues

`win32/known_issues.py` lists problems we know about but haven't fixed yet, so CI can stay green
in the meantime. Don't add to it to get rid of a new failure; fix the code instead. When you fix a
listed problem, its test tells you to delete the entry.

## CI

Every pull request and every push to `main` runs the tests on Windows x64 and Windows ARM64. When
something fails on a pull request, the bot comments with the failures, and the installers aren't
built until the tests pass. If pytest crashes outright, which is what a bad ctypes call usually
looks like, the comment says so and shows the end of the log.

The workflows are `.github/workflows/tests.yaml` (runs the tests), `pr-check.yaml` (Ruff, Pyright, tests
and builds) and `pr-comment.yaml` (the bot's comments on Ruff, Pyright and test failures). GitHub always runs
`pr-comment.yaml` from `main`, so a change to it only takes effect after it's merged.

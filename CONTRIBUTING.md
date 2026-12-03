# Contributing

Repo: <https://github.com/Nexus007008/rivals-ext>

Thanks for wanting to help. A few ground rules keep this small and reviewable.

```
git clone https://github.com/Nexus007008/rivals-ext.git
cd rivals-ext
```

## What is useful

* **Offset sets** for other Roblox client builds — open `offsets.ini`, keep the
  format, add a comment with the client version (`FileVersion` of
  `RobloxPlayerBeta.exe`). One offset file per build, please, not a rewrite.
* **Weapon detection** in other RIVALS modes — if the loadout is not `Tool`
  children of character/backpack, show the class path you found
  (`rivals-ext.exe --inv` prints the real tree).
* **Icon fixes** — wrong rotation, bad crop, missing weapon.
* **Bug reports** with the status lines (`MOV`, `FG`, `TG/LOS`, `CLK`) and the
  client version.

## Before you open a PR

```
build.bat
rivals-ext.exe --icons     # 34/39 probe names should resolve
rivals-ext.exe --panel     # writes panel_test.bmp
python tools\check_panel.py
```

`--panel` + `check_panel.py` must report every icon cell and label as filled.
If you touched `tools/fetch_wiki.py` or the normaliser, also run
`python tools\verify_icons.py`.

## Style

* C++17, no exceptions in the game loop, no new third-party libraries.
* German comments are fine, identifiers in English.
* Read-only: never add a write to the Roblox process.
* One feature per PR; keep diffs readable.

## Legal

By contributing you agree your code is published under the MIT license in
[LICENSE](LICENSE).

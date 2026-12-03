# Slugout's CPU levels 5 and 6

The code in this folder is from Slugout, by Rakki and the Slugout team, and is used here with
permission. It is only Slugout's level 5 / 6 CPU system: the "Superstar" and "Legend" level buttons
(`level5_menu.py`), the level hook (`level5.py`) and the CPU changes those levels switch on (`cpu_*.py`,
`defense_dbg.py`, `replay_state.py`), plus the small helpers they use (`ppc.py`, `dol.py`, `dtna_toc.py`,
`dir121_messages.py`, `layout.py`, `np_image.py`, `sluggers_data.py`). `char_names.py` and
`icon_bank.py` hold only the functions the menu code needs from Slugout's files of those names.

The files are as Slugout has them, except one check in `level5_menu.py` that now also accepts the recomp's
extra memory at 0x81800000, where `tools/slugout_levels.py` puts the sections so the game's heap doesn't move. `tools/slugout_levels.py` runs them on a copy of the game's
`main.dol` at build time, the way Slugout's own builder does.

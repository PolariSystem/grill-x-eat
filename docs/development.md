# Building and testing grill-x-eat

## Windows build

Run these commands from a clean checkout using PowerShell and Python with pip.

```powershell
python -m pip install --target .tools -r requirements-dev.txt
./build.ps1 -Test
```

The script compiles the ARM32 plugin with Zig 0.13.0, converts the linked image to an NRO and runs it under Unicorn with simulated Forge imports. The tests require no game files. The installer in `dist/` contains only the plugin, manifest and license. The `out/` directory holds local build artifacts and is excluded from Git.

## How the selector works

- `src/plugin.c` checks the target executable and exposes the Forge lifecycle functions.
- `src/grill.inc` handles the spit. Only the icon and item-use checks can treat a meal as a reason to use the spit without meat. Inventory queries still see the real count. The selector opens after setup, before the cooking timer starts.
- `src/canteen.inc` loads the game's own language-specific village archive and five message tables. It checks the local player, area, selected spit, equipment, departure state and free resource slots before opening the kitchen. It restores borrowed resources when the window closes.
- English uses game language ID 1. Spanish uses ID 3 and the translations in `src/locales/es.inc`. A missing locale disables the new interaction. Other language packs need their own resource paths, label checks and in-game validation.
- The order stores the selected dish, sauce and payment method. Payment runs only after the successful lift and a final check of the hunter and meal record. Manual cooking returns control to the original game.

## Verification for 1.2.0

The automated tests cover both spit IDs in English and Spanish, masked and unmasked meat counts, cancellation, interrupted orders, a successful retry, one payment, manual cooking after eating, resource load failures and context changes. They also check that holding L and R or pressing confirm at the former table location does not open a menu.

Two isolated, offline runs of quest 101 used the Portable Spit. Both started at 100 health and reached 110 after a meal. English activated two food skills and Spanish activated one. The English run also covered manual cooking after eating and the red X after using the last Raw Meat. Language selection was made through the title screen on a copy of the save. The tests used muted audio.

When checking a release, try a quest without eating beforehand. Verify the balance before and after ordering. Check the status page and use the spit again. Repeat with no Raw Meat and test an interruption before payment. Return to the village and check that the menu and subsequent quests work normally.

## References

- [MHGURecomp modding guide](https://github.com/morerokk/MHGURecomp/blob/master/modmaker-guidance.md) and [Forge loader](https://github.com/morerokk/MHGURecomp/blob/master/runtime/forge.c) for the plugin interface.
- [Field QoL](https://github.com/mhvuze/mhgu-field-qol) for local hunter and area references. ARM startup, linker script and ELF conversion tools by lick-mee, distributed under MIT. The original notices are in [LICENSE](../LICENSE).
- [Camp Box](https://github.com/Blsilvery/MHGU-Recomp-QoL/blob/main/src/camp_box.inc) and [Camp Rebuild](https://github.com/Blsilvery/MHGU-Recomp-QoL/blob/main/src/camp_rebuild.inc) by Blsilvery for mission state, stat locations and the Zig build approach.

![grill-x-eat — a hunter turns a steak over a campfire](docs/images/cover.png)

# grill-x-eat

Forgot to eat before leaving the village? Take out your **BBQ Spit** or **Portable Spit** during a quest. Choose **Eat** to order a canteen meal, or **Cook Meat** to play the usual timing minigame.

**[Download grill-x-eat 1.2.1](https://github.com/PolariSystem/grill-x-eat/releases/download/v1.2.1/grill-x-eat-1.2.1.zip)** · [GameBanana](https://gamebanana.com/mods/759048) · [Installation](#installation) · [Controls](#controls) · [Testing and source](docs/development.md)

**What's new in 1.2.1** — The kitchen music no longer loops after you put the spit away. You hear the cooking tune and the perfect roast sound, then the usual quest audio returns without changing areas.

![The hunter waits at the grill while the BBQ Spit menu offers Cook Meat and Eat](docs/images/selector.png)

## Installation

Tested in single-player on Windows with **MHGURecomp 0.22.4**, **Forge 2.0.0** and **Monster Hunter Generations Ultimate 1.4.0**.

1. Close the game. If you used the earlier Camp Canteen build, move its folder out of `mods`. Running both plugins together can cause conflicts.
2. Extract **grill-x-eat-1.2.1.zip** into the `mods` folder next to `mhgurecomp.exe`. Use the mod ZIP from Releases. GitHub's source archives do not include a compiled plugin.
3. Check that `mods/grill-x-eat/manifest.json` and `mods/grill-x-eat/romfs/nativeNX/plugins/grill_x_eat.nro` exist. Start the game.

**Upgrading from 1.2.0?** Close the game and replace the contents of your existing mod folder with the files inside the ZIP's `grill-x-eat` folder. If you use `0-grill-x-eat` to load before `0-mhgu-sdk`, keep that folder name. Make sure only one copy of `grill_x_eat.nro` is installed.

To uninstall, close the game and move the mod folder out of `mods`.

**Language** follows the game. Select English or Spanish in the title screen's Options menu and let the game restart. The launcher interface can use a different language. In other game languages, the plugin leaves the original BBQ behavior in place.

## Controls

Sheathe your weapon and select a spit on the item bar. The hunter sets it up and waits for your choice. You can use it at camp or out in the field. The spit is the only way to open this menu.

| Action | Switch layout | Xbox by position |
| --- | --- | --- |
| Use the selected spit | Y | X |
| Choose an option | D-pad up or down | D-pad up or down |
| Confirm | A | B |
| Cancel | B | A |

With custom bindings, use your usual item, navigation, confirm and cancel controls. There is no separate hotkey to bind.

## Ordering a meal

Choose **Eat**, pick a dish and sauce, then select a payment method. Let the animation finish on its own. The hunter raises the steak before the game charges you and applies the meal. Eating does not use your Raw Meat or award a steak. Food skill activation still depends on the meal.

| Pick a dish | Wait for the hunter to finish |
| --- | --- |
| ![English dish list with health and stamina effects](docs/images/menu.png) | ![The hunter raises the steak automatically](docs/images/lift.png) |

**Monsters can interrupt you.** A hit that interrupts the order before the lift finishes cancels the meal without charging you. Move somewhere safe before trying again.

## Why is an option greyed out?

**Cook Meat** needs Raw Meat. **Eat** stays available without it until the game records a meal. If you ate before leaving the village, you can still cook your own meat. When neither option is available, the red X returns.

| Already ate, still carrying meat | Already ate, out of meat |
| --- | --- |
| ![Only Cook Meat is available](docs/images/eaten.png) | ![Red X over the Portable Spit on the item bar](docs/images/blocked.png) |

Multiplayer, vouchers and meals after fainting have not been verified in this release. If something goes wrong, [report an issue](https://github.com/PolariSystem/grill-x-eat/issues) with your game version, language, quest and spit type. Include only relevant lines from `log.txt` marked `[grill-x-eat]` or `[BBQ]`. Remove personal paths and account details.

## Credits

Created by **PolariSystem** with AI-assisted programming. The cover is an AI-generated illustration with custom lettering. Gameplay screenshots show the running plugin. This is an unofficial fan project. Monster Hunter and the game artwork belong to Capcom.

The [MIT license](LICENSE) covers the plugin source and preserves the original credits for the build tools. See [development notes](docs/development.md#references) for technical references and acknowledgements.

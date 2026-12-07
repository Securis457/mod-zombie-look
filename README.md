# mod-zombie-look

An [AzerothCore](https://www.azerothcore.org/) (WotLK 3.3.5a) module that lets players turn into
zombies, cosmetically. The character keeps its own model and gear. Only visual auras are added,
such as a disease cloud and smoking corpse effects, with no gameplay effect and no client patch
needed.

## Commands

| Command | Who | What it does |
|---|---|---|
| `.zombie` | everyone | Toggle the zombie look |
| `.zombie on` / `.zombie off` | everyone | Turn it on or off |
| `.zombie auras [ids]` | GM | Show the aura list, or replace it live (space-separated spell IDs) so you can try visuals without editing the config. A restart or config reload goes back to the config value |

The choice is saved per character in `character_settings` (source `mod-zombie-look`) and comes back
after logging in and after resurrecting.

## Installation

1. Clone this module into `modules/` and rebuild the worldserver.
2. Copy `conf/mod_zombie_look.conf.dist` to `mod_zombie_look.conf` in your config directory.

No SQL is needed.

## Configuration

| Option | Default | Description |
|---|---|---|
| `ZombieLook.Enable` | `1` | Allow the `.zombie` command. Turning it off strips the effects from players when they log in |
| `ZombieLook.Auras` | `"41290 51201"` | Space-separated spell IDs applied while the look is on. Use cosmetic auras only |

Some cosmetic auras that work well:
- **41290** Disease Cloud
- **51201** Cosmetic - Smoking Corpse
- **18951**, used together with 41290 on the server this was written for

Spell IDs are checked when the server starts. Invalid ones are skipped with a warning in the log.

## License

[GNU AGPL v3](LICENSE).

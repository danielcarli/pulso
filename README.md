# pulso

![pulso](docs/screenshot.png)

A temperature, CPU, memory and network monitor for [Omarchy](https://omarchy.org), with a
widget in the bar (a thermometer and a gauge, right next to the battery) and a
**CPU temperature limit** you can turn on from the window.

[Português](README.pt-BR.md)

- **Temperature**: package and per-core sensors, fans, the last minute as a chart
- **Processor**: total and per-core load, load average
- **Memory**: used, cache, swap
- **Network**: download and upload rates and totals (VPN tunnels and container bridges aren't counted twice)
- **Processes**: the 8 programs using the most CPU and the 8 using the most memory, grouped by name; stop one with a right-click
- Follows the Omarchy theme, window rounding and language (English, Português, Español, Français, Deutsch, Italiano, 日本語)

Written in C++20 and Qt Quick. It reads `/proc` and `/sys` directly and runs no other
programs; the bar's feed (`pulso stream`) uses next to no CPU.

## Install

From the AUR:

```sh
yay -S pulso
```

From source:

```sh
git clone https://github.com/danielcarli/pulso
cd pulso
bin/install
```

That's all: the widget appears in the bar of everyone logged in, and at each login after
that. Left-click it to open pulso, right-click to show or hide the temperature. If you take
it off the bar it stays off; `pulso install-bar --force` puts it back.

## The temperature limit

Turn it on in the window, pick a limit between 50 and 100 °C, and the `pulso-guard`
service keeps the CPU under it:

- Every second it reads the CPU temperature. Above the limit it lowers the highest
  frequency the CPU may use (`cpufreq` `scaling_max_freq`), harder the further over it is;
  4 °C under the limit it gives the speed back a little at a time.
- The ceiling is a percentage of each core's own top speed, so hybrid CPUs (Intel P- and
  E-cores) are slowed evenly.
- Older Intel CPUs without HWP (before 6th generation) round any ceiling between the base
  and the turbo frequency up to full turbo. The guard reads every ceiling back and steps
  below that range, so on those machines the limit works from the base frequency down.
- thermald also uses this ceiling and puts the maximum back when it is done; while
  limiting, the guard checks four times a second and lowers it again.
- It never raises a ceiling set by someone else: if TLP, auto-cpufreq or you capped the
  CPU, "full speed" means that cap.
- Turning the limit off, stopping the service or uninstalling puts every ceiling back. If
  the service dies while holding the CPU back, it restores the ceilings when it starts again.
- The service only runs while the limit is on. Machines without `cpufreq` (most virtual
  machines) can't be limited; the window says so.

It works with any cpufreq driver (`intel_pstate`, `intel_cpufreq`, `acpi-cpufreq`,
`amd-pstate`) and alongside `thermald`, which may also slow the CPU when hot.

**Permissions.** The window changes the limit with `pkexec pulso guard-set on|off <°C>`.
The polkit rule lets whoever is sitting at the machine (an active local session) do that
without a password, because all it can do is switch the limit on or off and set it
between 50 and 100 °C. Remote and inactive sessions need an administrator. To always ask
for a password, override `org.omarchy.pulso.guard-set` in `/etc/polkit-1/rules.d/`.

Files: `/etc/pulso/guard.conf` (settings), `/run/pulso/guard.json` (live state),
`/var/lib/pulso/baseline` (ceilings to restore, only while limiting).

## Shortcuts

| Key | Action |
|---|---|
| `G` | Turn the temperature limit on or off |
| `+` / `-` | Raise or lower the limit |
| `Enter` | Apply the new limit |
| Right-click / `Del` | Stop a process |
| `?` | Show the shortcuts |
| `Q` | Quit |

## Command line

```sh
pulso status                   # one reading as JSON
pulso stream --interval 2000   # a JSON line every interval (the bar widget's feed)
pulso install-bar [--force]    # put the widget in the Omarchy bar
pulso uninstall-bar            # take it off
pulso --demo                   # the window with made-up readings
```

## Development

```sh
bin/build                                   # build/pulso
bin/test                                    # unit tests, offscreen
build/pulso --demo --screenshot shot.png    # render without a display
```

Translations live in `src/i18n/<code>.json` (the window) and `bar-plugin/i18n/<code>.json`
(the bar), keyed by the English text, using Omarchy's language codes. A new language is
one file in each.

## License

GPL-3.0-or-later. Bundled fonts are under the SIL Open Font License; see `NOTICE.md`.

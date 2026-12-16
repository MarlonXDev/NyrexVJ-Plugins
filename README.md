# NyrexVJ Plugins

Official plugins for [NyrexVJ](https://github.com/MarlonXDev/NyrexVJ).

Deutsch: [README.de.md](README.de.md)

## Plugins

| Plugin | Kind | What it does |
| --- | --- | --- |
| [Beat Patterns](plugins/nyrexvj-beat-patterns/README.md) | Modulation | Beat Pulse, Offbeat, Step Gate, Build-up and Random Step, all in time with the beat |
| [Countdown](plugins/nyrexvj-countdown/README.md) | Image source | A glowing digital clock: count down to a time, run a timer or show the time |
| [VHS](plugins/nyrexvj-vhs/README.md) | Video effect | A worn video tape look with colour bleed, scanlines and a tracking band |
| [Heat Map](plugins/nyrexvj-heat-map/README.md) | Video effect | Colours the picture by its brightness, like a thermal camera |
| [Light Leaks](plugins/nyrexvj-light-leaks/README.md) | Video effect | Soft light that drifts in from the edges and flares up on the beat |
| [Light Sweep](plugins/nyrexvj-light-sweep/README.md) | Video effect | A band of light that sweeps over the picture in time with the beat |
| [Euclid Rhythms](plugins/nyrexvj-euclid/README.md) | Modulation | Euclid Rhythm, Chance Gate and Ratchet |
| [Bar Counter](plugins/nyrexvj-bar-counter/README.md) | Image source | Bar, beat, phrase and tempo in big digits |

## Layout

```
plugins/
  <plugin-id>/
    plugin.json
    README.md
    src/
index.json
LICENSE
```

- Every plugin has its own folder under `plugins/`, named after its id.
- `plugin.json` is the manifest that NyrexVJ reads.
- `index.json` lists the official plugins with their descriptions. The build adds the version, the downloads and the checksums and publishes it with every release; NyrexVJ reads that file.

## Installing

In NyrexVJ 0.125.0 or newer: Settings, Plugins, Official plugins. Press Show the official plugins, then Install next to a plugin, and switch it on in the list of installed plugins.

By hand: download the zip file for your system from the latest release of this repository, unpack it into the plugins folder of NyrexVJ (Settings, Plugins, Open plugins folder) and press Rescan.

## License

The plugins may be used with NyrexVJ. Changing them, passing them on or publishing them is only allowed with written permission. See [LICENSE](LICENSE).

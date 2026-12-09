# NyrexVJ Plugins

Offizielle Plugins für [NyrexVJ](https://github.com/MarlonXDev/NyrexVJ).

English: [README.md](README.md)

## Plugins

| Plugin | Art | Was es tut |
| --- | --- | --- |
| [Beat Patterns](plugins/nyrexvj-beat-patterns/README.md) | Modulation | Beat Pulse, Offbeat, Step Gate, Build-up und Random Step, alles im Takt |
| [Countdown](plugins/nyrexvj-countdown/README.md) | Bildquelle | Eine leuchtende Digitaluhr: Countdown bis zu einer Uhrzeit, Timer oder Uhrzeit |
| [VHS](plugins/nyrexvj-vhs/README.md) | Videoeffekt | Der Look eines abgenutzten Videobands mit verlaufenden Farben, Scanlines und Rauschband |

## Aufbau

```
plugins/
  <plugin-id>/
    plugin.json
    README.md
    src/
index.json
LICENSE
```

- Jedes Plugin hat einen eigenen Ordner unter `plugins/`, benannt nach seiner Id.
- `plugin.json` ist das Manifest, das NyrexVJ liest.
- `index.json` listet die offiziellen Plugins mit ihren Beschreibungen. Der Build ergänzt Version, Downloads und Prüfsummen und veröffentlicht die Datei mit jedem Release; NyrexVJ liest diese Datei.

## Installieren

Ab NyrexVJ 0.125.0: Einstellungen, Plugins, Offizielle Plugins. Drück Offizielle Plugins anzeigen, dann Installieren neben einem Plugin, und schalte es in der Liste der installierten Plugins ein.

Von Hand: Lade die Zip-Datei für dein System aus dem neuesten Release dieses Repositorys, entpacke sie in den Plugin-Ordner von NyrexVJ (Einstellungen, Plugins, Plugin-Ordner öffnen) und drück Neu einlesen.

## Lizenz

Die Plugins dürfen mit NyrexVJ genutzt werden. Ändern, Weitergeben oder Veröffentlichen ist nur mit schriftlicher Erlaubnis erlaubt. Siehe [LICENSE](LICENSE).

import json
import pathlib
import sys
import zipfile


def main():
    built = pathlib.Path(sys.argv[1])
    platform = sys.argv[2]
    dist = pathlib.Path(sys.argv[3])
    dist.mkdir(parents=True, exist_ok=True)
    count = 0
    for folder in sorted(p for p in built.iterdir() if p.is_dir()):
        manifest = json.loads((folder / "plugin.json").read_text(encoding="utf-8"))
        plugin_id = manifest["id"]
        if plugin_id != folder.name:
            raise SystemExit(f"{folder}: the folder is not named after the id {plugin_id}")
        library = manifest["library"][platform]
        if not (folder / library).is_file():
            raise SystemExit(f"{folder}: {library} was not built")
        target = dist / f"{plugin_id}-{manifest['pluginVersion']}-{platform}.zip"
        with zipfile.ZipFile(target, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            names = ["plugin.json", library]
            if (folder / "preview.png").is_file():
                names.append("preview.png")
            for name in names:
                info = zipfile.ZipInfo(f"{plugin_id}/{name}", date_time=(2026, 1, 1, 0, 0, 0))
                info.external_attr = 0o644 << 16
                info.compress_type = zipfile.ZIP_DEFLATED
                archive.writestr(info, (folder / name).read_bytes())
        preview = folder / "preview.png"
        if preview.is_file():
            (dist / f"{plugin_id}-{manifest['pluginVersion']}-preview.png").write_bytes(preview.read_bytes())
        print(target.name)
        count += 1
    if count == 0:
        raise SystemExit("no plugins were built")


if __name__ == "__main__":
    main()

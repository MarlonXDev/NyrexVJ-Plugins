import hashlib
import json
import pathlib
import sys

PLATFORMS = ("linux-x64", "windows-x64")
REPOSITORY = "MarlonXDev/NyrexVJ-Plugins"


def main():
    dist = pathlib.Path(sys.argv[1])
    source = json.loads(pathlib.Path(sys.argv[2]).read_text(encoding="utf-8"))
    tag = sys.argv[3]
    root = pathlib.Path(sys.argv[2]).resolve().parent
    if source.get("schema") != 1:
        raise SystemExit("index.json: schema must be 1")
    plugins = []
    for entry in source["plugins"]:
        manifest = json.loads((root / "plugins" / entry["id"] / "plugin.json").read_text(encoding="utf-8"))
        if manifest["id"] != entry["id"]:
            raise SystemExit(f"{entry['id']}: the manifest has another id")
        version = manifest["pluginVersion"]
        downloads = {}
        for platform in PLATFORMS:
            name = f"{entry['id']}-{version}-{platform}.zip"
            path = dist / name
            if not path.is_file():
                raise SystemExit(f"{name} is missing")
            data = path.read_bytes()
            downloads[platform] = {
                "url": f"https://github.com/{REPOSITORY}/releases/download/{tag}/{name}",
                "size": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        preview = None
        preview_name = f"{entry['id']}-{version}-preview.png"
        if (dist / preview_name).is_file():
            data = (dist / preview_name).read_bytes()
            preview = {
                "url": f"https://github.com/{REPOSITORY}/releases/download/{tag}/{preview_name}",
                "size": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        item = {
            "id": entry["id"],
            "name": manifest["name"],
            "version": version,
            "category": manifest.get("category", ""),
            "api": manifest["api"],
            "description": entry["description"],
            "downloads": downloads,
        }
        if preview is not None:
            item["preview"] = preview
        plugins.append(item)
    json.dump({"schema": 1, "release": tag, "plugins": plugins}, sys.stdout, ensure_ascii=False, indent=2)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()

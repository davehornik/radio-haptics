# Builds dist/<name>-<version>.zip from this repository. Build the plugin first.
import json, os, zipfile

os.chdir(os.path.dirname(os.path.abspath(__file__)))
with open("mods.json", encoding="utf-8") as f:
    mod = json.load(f)
WHERE = json.load(open("pack.json", encoding="utf-8"))  # path in the zip -> path here
os.makedirs("dist", exist_ok=True)
out = f"dist/{mod['name'].replace(' ', '-')}-{mod['version']}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name in ("mods.json", "README.md", "LICENSE", "licenses/VISE.txt"):
        z.write(name, name)
    for name in mod["files"]:
        z.write(WHERE[name], name)
print(out, os.path.getsize(out))

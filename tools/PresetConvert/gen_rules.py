#!/usr/bin/env python3
"""Writes rules.tsv (the converter's rule table) and, with --keymap, the key map as markdown.

    py -3 gen_rules.py --stock <NVR 4.4.1 defaults toml> --p84 <p84 defaults toml> [--keymap out.md]

The current key set, types and ranges are not copied here: the converter reads them from the NVGX defaults toml built
into it. rules.tsv holds what that file cannot say: renames, why a key is gone, what stock and p84 had, and the clamps
found in the source. Standard library only.
"""
import argparse, collections, pathlib, re, tomllib

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent  # "Source Code"
DEFAULTS = ROOT / "resource" / "NewVegasReloaded.dll.defaults.toml"

# p84 fog names -> NVGX Modern* names, same list as the alias table in src/effects/VolumetricFog.cpp (read from there).
FOG_SRC = ROOT / "src" / "effects" / "VolumetricFog.cpp"

# (old, new, note). Section paths are the toml ones.
RENAMES = [
    ("_Shaders.LUT.Main.DayLUT", "_Shaders.Lut.Main.File", "p84 name of the day LUT"),
    ("_Shaders.LUT.Main.NightLUT", "_Shaders.Lut.Main.NightFile", "p84 name of the night LUT"),
    ("_Shaders.LUT.Main.InteriorLUT", "_Shaders.Lut.Main.InteriorFile", "p84 name of the interior LUT"),
    ("_Shaders.LUT.Main.Strength", "_Shaders.Lut.Main.Strength", "p84 section [LUT] is [Lut] here"),
    ("_Shaders.LUT.Main.HDRCompat", "_Shaders.Lut.Main.HDRCompat", "p84 section [LUT] is [Lut] here"),
    ("_Shaders.LUT.Status.Enabled", "_Shaders.Lut.Status.Enabled", "p84 section [LUT] is [Lut] here"),
]

# Sandstorm keys the reworked storm no longer reads (they are in older NVGX, stock or p84 presets).
STORM_REMOVED = ["Billowing", "NoiseScale", "SheetStrength", "SheetScale", "RibbonStrength", "LowColorR", "LowColorG",
                 "LowColorB", "ShadowColorR", "ShadowColorG", "ShadowColorB", "Octaves", "FineShelter", "UpperHaze"]

# Keys that are gone, with the reason. A trailing * matches a prefix. First match wins.
DROPS = [
    *[("_Shaders.Sandstorm.Main." + k, "the reworked NVGX sandstorm no longer uses it") for k in STORM_REMOVED],
    ("_Shaders.SandAccumulation.Main.ColorFromDust", "piled sand now takes the sand photo's colour and ColorR/G/B only tint it: an old sand colour there darkens it, 1.0 is the default"),
    ("_Shaders.Sandstorm.Main.StreakStrength", "not used by the NVGX sandstorm; the old number is not copied"),
    ("_Shaders.Sandstorm.Main.FastPath", "p84's dust fast path is not in NVGX"),
    ("_Shaders.Sandstorm.Main.GrassWind", "p84's storm wind on grass is not in NVGX"),
    ("_Shaders.Sandstorm.Main.TreeWind", "p84's storm wind on trees is not in NVGX"),
    ("_Shaders.Sandstorm.Main.ThroughBlended", "p84's see-through blended depth is not in NVGX"),
    ("_Shaders.Sandstorm.Main.CharactersKeepDepth", "p84's see-through blended depth is not in NVGX"),
    ("_Shaders.BloodLens.Main.Time", "replaced by Duration in NVGX 3.5, in seconds (NVR counted frames); the old number is not copied"),
    ("_Main.Main.Performance.BatchBoneUploads", "removed in NVGX 3.4: it broke first-person arm animations and gained nothing"),
    ("_Main.Main.Occlusion.Governor", "removed in NVGX 4.0: occlusion and hidden object culling now run wherever they are switched on"),
    ("_Shaders.HorizonClouds.Main.Resolution", "replaced by RenderScale in NVGX 4.0, a share of the screen (old 0 = 0.25, 1 = 0.5, 2 = 1.0); the old number is not copied"),
    ("_Main.Menu.Keys.*", "key of NVR's old text menu; NVGX has a new menu"),
    ("_Main.Menu.Style.*", "style of NVR's old text menu; NVGX has a new menu"),
    ("_Main.Main.Locations.Enabled", "Locations is always on (it steps aside only for Cartographer.esp)"),
    ("_Shaders.ShadowsExteriors.Near.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.ShadowsExteriors.Middle.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.ShadowsExteriors.Far.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.ShadowsExteriors.Lod.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.ShadowsExteriors.Ortho.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.ShadowsExteriors.Main.*", "shadow layout from before NVR 4.4.1; stock 4.4.1 already ignored it"),
    ("_Shaders.Skin.Main.Attenuation", "never used by the skin shader NVGX has"),
    ("_Shaders.Skin.Main.SpecularPower", "never used by the skin shader NVGX has"),
    ("_Shaders.WetWorld.Main.PuddleCoeff_*", "was never used (stock marks it \"Not used\")"),
    ("_Shaders.WetWorld.Main.PuddleSpecularMultiplier", "was never used (stock marks it \"Not used\")"),
    ("_Shaders.Tonemapping.Night.TonemappingMode", "only the Main and Interiors tonemapping mode is read"),
    ("_Weathers.*", "NVGX does not read per-weather tables from the settings file; use weather presets"),
]

# Same name, but worth telling the user about when the file sets it.
CHANGED = [
    ("_Shaders.ShadowsExteriors.Ortho.LimitFrequency", "was true/false, is now a number: 0 every frame, 1 one frame in four (the old true), 2 only when the camera moved"),
    ("_Main.Menu.Keys.KeyEnable", "Menu key: yours is kept (NVGX's default is 207 = End, NVR's was 24 = O)"),
]

# Old sandstorm values: a preset that uses a removed key, or sets the look keys but none of the reworked storm's own keys,
# was tuned for an earlier storm.
STORM_OLD_LOOK = ["Visibility", "DustColorR", "DustColorG", "DustColorB", "GroundSand"]
STORM_NEW_MARKERS = ["Plumes", "PlumeScale", "Warmth", "FogTint", "MaxSaturation"]
STORM_DEAD = ["StreakStrength", "FastPath", "GrassWind", "TreeWind", "ThroughBlended", "CharactersKeepDepth", *STORM_REMOVED]


def flat(d, prefix=""):
    out = {}
    for k, v in d.items():
        name = f"{prefix}.{k}" if prefix else k
        if isinstance(v, dict):
            out.update(flat(v, name))
        else:
            out[name] = v
    return out


def load(path):
    with open(path, "rb") as f:
        return flat(tomllib.load(f))


def fog_aliases():
    """(NVGX key, p84 section suffix, p84 key) from the alias table in VolumetricFog.cpp."""
    src = FOG_SRC.read_text(encoding="utf-8", errors="ignore")
    block = src[src.index("alias[] = {"):]
    block = block[:block.index("};")]
    return re.findall(r'\{\s*"(\w+)",\s*"([^"]*)",\s*"(\w+)"\s*\}', block)


def clamps():
    pat = re.compile(r'std::clamp\(\s*(?:TheSettingManager->)?GetSetting[FI]\(\s*"([^"]+)",\s*"(\w+)"\s*\),\s*'
                     r'(-?[\d.]+)f?,\s*(-?[\d.]+)f?\s*\)')
    out = {}
    for f in sorted((ROOT / "src").rglob("*")):
        if f.suffix in (".cpp", ".h"):
            for sec, key, lo, hi in pat.findall(f.read_text(encoding="utf-8", errors="ignore")):
                out[f"_{sec}.{key}"] = (lo, hi)
    return out


def tval(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    return str(v)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stock", required=True)
    ap.add_argument("--p84", required=True)
    ap.add_argument("--keymap")
    a = ap.parse_args()
    cur, stock, p84 = load(DEFAULTS), load(a.stock), load(a.p84)

    rows = []
    renames = list(RENAMES)
    copies = []  # (old, new, note): the old key stays (NVGX has it too) and a p84 file also feeds the new one
    for ours, suffix, theirs in fog_aliases():
        night = suffix == ".Night"
        for part in (["Night"] if night else ["Main", "Interiors"]):
            old = f"_Shaders.VolumetricFog.{part}.{theirs}"
            new = f"_Shaders.VolumetricFog.{'Main' if night else part}.{ours}"
            if new not in cur:
                continue
            note = "p84 name of this fog setting"
            (copies if old in cur else renames).append((old, new, note))

    for old, new, note in renames:
        assert new in cur, new
        assert old not in cur, old
        rows.append(("rename", old, new, note))
    for old, new, note in copies:
        rows.append(("p84copy", old, new, note))
    for old, why in DROPS:
        rows.append(("drop", old, "", why))
    for k in STORM_OLD_LOOK + STORM_NEW_MARKERS:
        assert "_Shaders.Sandstorm.Main." + k in cur, k
    for k in STORM_REMOVED:
        assert "_Shaders.Sandstorm.Main." + k not in cur, k
    for key, note in CHANGED:
        assert key in cur, key
        rows.append(("changed", key, "", note))
    for key, (lo, hi) in sorted(clamps().items()):
        if key in cur:
            rows.append(("clamp", key, lo, hi))
    for key in sorted(stock):
        rows.append(("stockkey", key, "", ""))
    for key in sorted(set(p84) - set(cur) - set(stock)):
        rows.append(("p84key", key, "", ""))
    for key in sorted(set(stock) & set(cur)):
        if stock[key] != cur[key] and type(stock[key]) == type(cur[key]):
            rows.append(("stockdefault", key, tval(stock[key]), tval(cur[key])))
    for key in STORM_OLD_LOOK:
        rows.append(("stormlook", key, "", ""))
    for key in STORM_NEW_MARKERS:
        rows.append(("stormnew", key, "", ""))
    for key in STORM_DEAD:
        rows.append(("stormdead", key, "", ""))

    with open(HERE / "rules.tsv", "w", encoding="utf-8", newline="\r\n") as f:
        f.write("# Generated by gen_rules.py - do not edit by hand.\n")
        for r in rows:
            f.write("\t".join(r) + "\n")
    print(f"rules.tsv: {len(rows)} rows")
    if a.keymap:
        write_keymap(a.keymap, cur, stock, p84, renames, copies)


def drop_reason(key, p84only):
    for pat, why in DROPS:
        if key == pat or (pat.endswith("*") and key.startswith(pat[:-1])):
            return why
    return "p84 setting NVGX does not have" if p84only else "NVGX does not read it (not in its defaults file)"


def write_keymap(path, cur, stock, p84, renames, copies):
    renamed = {old for old, _, _ in renames}
    out = ["<!-- generated by Source Code/tools/PresetConvert/gen_rules.py --keymap -->",
           f"NVGX has {len(cur)} keys, stock NVR 4.4.1 {len(stock)}, p84 v4 {len(p84)}. "
           f"Same name in NVGX: {len(set(stock) & set(cur))} stock keys, {len(set(p84) & set(cur))} p84 keys.", ""]
    out += ["### Renamed (old -> new)", "", "| Old | New | Note |", "|---|---|---|"]
    out += [f"| `{o}` | `{n}` | {why} |" for o, n, why in renames]
    out += ["", "### Same name in NVGX, but a p84 file also feeds the Modern fog key", "",
            "Only when that section has `LegacyFog` (the mark of a p84 file).", "", "| Kept | Also written |", "|---|---|"]
    out += [f"| `{o}` | `{n}` |" for o, n, _ in copies]
    out += ["", "`LegacyFog = true/false` itself becomes `Modern = false/true`.", ""]
    out += ["### Type, unit and meaning changes", ""] + [f"- `{k}`: {note}" for k, note in CHANGED]
    out += ["", "### Default differs from stock (only matters when a file leaves the key out)", "",
            "| Key | Stock | NVGX |", "|---|---|---|"]
    out += [f"| `{k}` | {tval(stock[k])} | {tval(cur[k])} |" for k in sorted(set(stock) & set(cur))
            if stock[k] != cur[k] and type(stock[k]) == type(cur[k])]
    out += ["", "### Clamped by the DLL", "", "| Key | Range |", "|---|---|"]
    out += [f"| `{k}` | {lo} to {hi} |" for k, (lo, hi) in sorted(clamps().items())]
    out += ["", "Other ranges are the `[a-b]` at the start of a key's comment in the defaults file. The converter reports a "
            "value outside it and keeps it.", ""]
    for title, source, p84only in (("Stock 4.4.1 keys NVGX does not have", sorted(set(stock) - set(cur)), False),
                                   ("p84 keys NVGX does not have", sorted(set(p84) - set(cur) - set(stock) - renamed), True)):
        groups = collections.OrderedDict()
        for k in source:
            sec, key = k.rsplit(".", 1)
            groups.setdefault((sec, drop_reason(k, p84only)), []).append(key)
        out += [f"### {title} ({len(source)})", ""]
        out += [f"- `[{sec}]` {', '.join(keys)}: {why}" for (sec, why), keys in groups.items()]
        out.append("")
    pathlib.Path(path).write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"key map: {path}")


if __name__ == "__main__":
    main()

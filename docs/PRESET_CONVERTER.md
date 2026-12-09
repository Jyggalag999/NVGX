# Preset converter

The preset converter (`NVGXPresetConverter.exe`) brings an old preset up to date for NVGX. It reads New Vegas Reloaded
settings files (`NewVegasReloaded.dll.toml`) and preset `.ini` files, including ones made for older NVGX versions, and
rewrites them with NVGX's current setting names. Your values stay as they were, and every file it changes keeps a copy
of the original next to it.

## Do you need it?

Usually not. NVGX reads old presets itself. That covers the old LUT and fog setting names (`DayLUT`, `BaseDensity`
and the like) and a `1` written where a decimal number is expected, so an old preset looks the same with or without
converting. Converting is still worth it when:

- you want the files to use NVGX's current names, so they match the menu and the defaults file when you edit them.
- you want to know which settings in a preset NVGX doesn't use. They are marked in the files and listed in the report.
- the preset has old sandstorm values that make NVGX's storm look flat (see the sandstorm tick box below).
- a file won't load at all. The converter finds the line that stops the game from reading it.
- you want to see which NVGX features the preset leaves off. The "New in NVGX" list shows them.

## Getting it

The converter's source is in `tools\PresetConvert`. If you don't have `NVGXPresetConverter.exe` yet, run `build.ps1` in
that folder. It uses the C# compiler that comes with Windows, so there's nothing to install, and it writes the exe to
`ReleasePlain\PresetConvert`.

## How to use it

1. Start `NVGXPresetConverter.exe` and drag your preset onto the window. You can drag:
   - the preset mod's folder. This works best: install the mod first, then drag its folder.
   - the downloaded `.zip`, `.7z` or `.rar`.
   - a single `NewVegasReloaded.dll.toml` or preset `.ini`.

   "Browse file" and "Browse folder" do the same thing through the normal Windows window. Conversion starts right away.
2. "Successful" means you're done. A red message means a file couldn't be converted and says why.

A folder or a single file is converted in place. The new file takes the old one's name, and the old file is kept
beside it with `.original` added:

```
MyPreset.ini             the new NVGX file (the game uses this one)
MyPreset.ini.original    your file as it was (the game ignores it)
```

A file that needs no change is left alone and gets no `.original`. If you converted an installed mod's folder,
there's nothing else to do.

An archive is never changed. Click "Open folder": the converted files are in a folder named `<archive name> - NVGX`
next to the archive. It holds only the converted settings and presets. Textures, meshes, LUTs and plugins are still
in the archive, so keep the original mod installed. In Mod Organizer 2, make a new empty mod, copy the `nvse` and
`Config` folders from that output folder into it (they must sit at the top of the new mod), and load it after the
original mod. If the mod comes in several versions, such as Low, Medium and High, copy only the one you use.

## What it changes

- Renamed settings get their new NVGX name, and the value comes along unchanged.
- Lines written in a way older versions couldn't read are fixed, for example `1` becomes `1.0` where a decimal number
  is expected. If you play those presets on New Vegas Reloaded or an NVGX older than 3.5.0, a fixed line starts
  working there and can change the picture a little.
- Settings NVGX doesn't have aren't deleted. They become comments starting with `removed:`, followed by the reason.
  Many of these are normal. They're mostly settings the original New Vegas Reloaded had and NVGX dropped, or old
  sandstorm settings the reworked storm no longer reads.
- Settings your file leaves out are listed as comments at the end of each file. NVGX uses its own defaults for them,
  and nothing new is switched on.
- A value outside the range NVGX allows is kept, with a warning that NVGX will limit it.
- Other mods' `.ini` files, lighting presets and location lists are skipped: there's nothing in them to convert.

### The sandstorm tick box

Old presets often hold sandstorm values made for an older storm, and they can make NVGX's storm look flat. Tick
"Replace old sandstorm settings" to turn those lines into comments, so NVGX uses its own storm look. Leave it off to
keep the preset author's values.

## Reading the results

Press "Show details" to see what was done:

- **Renamed and fixed**: each line it renamed or repaired, and what it became.
- **Not used**: settings NVGX doesn't have, with the reason.
- **Check these**: things worth a look, like a LUT file you need to have installed or a file that couldn't be read.
  Most are only information.
- **Files**: every `.toml` and `.ini` it looked at.

Click a row to read all of it, and press Ctrl+C to copy it. The full report is saved next to the converted files
(`conversion-report.txt` for a folder, `<file>.report.txt` for a single file). "Open full report" opens it.

After a conversion, "New in NVGX" lists the NVGX features your preset doesn't switch on, what each does and where it
is in the menu. It's advice only and adds nothing to your files. "Still being tested" means a feature hasn't been
checked much in game.

## Undoing a conversion

Delete the new file and remove `.original` from the old one's name. Converting again is safe: an `.original` is never
written over. If a different one is already there, the next copy is called `.original2`. In an archive's output
folder, a converted file that is already there and different is kept with `.previous` added.

## When something goes wrong

- "NVGX cannot read this file": the file has a typing mistake that makes the game ignore all of it. The message gives
  the line. Fix that line in Notepad and convert again.
- "Nothing was converted": what you dragged in has no settings file or preset in it.
- A file saved as UTF-16 can't be read by NVGX either. Save it as UTF-8 or ANSI in Notepad and convert again.
- An archive won't open: unpack it yourself and drag the folder in.

## Command line

```
NVGXPresetConverter.exe --cli <file, folder or archive> [--out <folder>] [--reset-sandstorm]
```

With `--out`, the new files go to that folder and the originals aren't touched. `--reset-sandstorm` is the sandstorm
tick box.

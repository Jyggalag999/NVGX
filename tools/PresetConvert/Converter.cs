// The whole conversion: no UI in here. The window and the command line (and so the tests) both call Converter.Run.
// Rules in short: keep every value, rename what NVGX renamed, turn unused lines into "removed:" comments, add missing
// keys only as comments, never write over an input. Files are read and written as Latin-1, so every byte survives.
// C# 5 on purpose: it builds with the compiler that ships with Windows' .NET Framework.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace PresetConvert
{
	public enum What { Kept, Renamed, Changed, Removed, Warning }

	public class Item
	{
		public What What;
		public string Key;
		public string Text;
	}

	public class FileResult
	{
		public string Input, Output, Format, Error, Skipped;
		public int KeysIn, Missing;
		public bool Ini;			// a preset INI, not a settings toml
		public string Original;		// converted in place: where the file as it was is kept
		public List<Item> Items = new List<Item>();
		public int Count(What w) { return Items.Count(i => i.What == w); }
		public void Add(What w, string key, string text) { Items.Add(new Item { What = w, Key = key, Text = text }); }
	}

	public class RunResult
	{
		public string Input, OutputRoot, ReportPath, Error;
		public bool InPlace;		// converted where they are; each original is kept beside its new file
		public List<FileResult> Files = new List<FileResult>();
		public IEnumerable<FileResult> Converted { get { return Files.Where(f => f.Output != null); } }
		public IEnumerable<FileResult> Failed { get { return Files.Where(f => f.Error != null); } }
	}

	public class Options
	{
		public string Out;				// null: files and folders are converted in place, archives into a new folder
		public bool ResetSandstorm;		// set aside every [Shaders.Sandstorm.Main] value except Keyword
	}

	// ---------------------------------------------------------------- lines

	enum Kind { Blank, Comment, Section, Key, Other }

	class Line
	{
		public Kind Kind;
		public string Raw;				// without the line end; a multi-line TOML value holds them all
		public string Section;			// section this line is in (or declares)
		public string Key, Value, Trail;	// Trail: TOML comment after the value
		public int Number;
	}

	class TomlError : Exception
	{
		public TomlError(string message) : base(message) { }
	}

	static class Text
	{
		public static readonly Encoding Bytes = Encoding.GetEncoding(28591);
		const string Bom = "ï»¿";

		public static List<string> Split(string text, out bool bom, out string eol)
		{
			bom = text.StartsWith(Bom, StringComparison.Ordinal);
			if (bom) text = text.Substring(3);
			int crlf = Regex.Matches(text, "\r\n").Count, lf = Regex.Matches(text, "\n").Count - crlf;
			eol = lf > crlf ? "\n" : "\r\n";
			var lines = text.Split('\n').Select(l => l.EndsWith("\r") ? l.Substring(0, l.Length - 1) : l).ToList();
			if (lines.Count > 0 && lines[lines.Count - 1].Length == 0) lines.RemoveAt(lines.Count - 1);
			return lines;
		}

		public static string Join(IEnumerable<string> lines, bool bom, string eol)
		{
			var sb = new StringBuilder(bom ? Bom : "");
			foreach (var l in lines) sb.Append(l.Replace("\n", eol)).Append(eol);
			return sb.ToString();
		}

		static readonly Regex TomlHeader = new Regex(@"^\s*\[\s*([A-Za-z0-9_\-]+(\s*\.\s*[A-Za-z0-9_\-]+)*)\s*\]\s*(#.*)?$");
		static readonly Regex TomlKey = new Regex(@"^\s*([A-Za-z0-9_\-]+)\s*=\s*(.*)$");
		static readonly Regex TomlScalar = new Regex(
			@"^(true|false|[+-]?(inf|nan)|[+-]?\d(_?\d)*(\.\d(_?\d)*)?([eE][+-]?\d+)?|0x[0-9A-Fa-f_]+|0o[0-7_]+|0b[01_]+)$");

		// Strict on purpose: NVGX throws the whole settings file away when it cannot parse it, so say so instead of guessing.
		public static List<Line> ParseToml(List<string> raw)
		{
			var result = new List<Line>();
			var sections = new HashSet<string>();
			var keys = new HashSet<string>();
			string section = "";
			for (int i = 0; i < raw.Count; i++)
			{
				var l = new Line { Raw = raw[i], Number = i + 1, Section = section };
				string t = raw[i].Trim();
				result.Add(l);
				if (t.Length == 0) { l.Kind = Kind.Blank; continue; }
				if (t[0] == '#') { l.Kind = Kind.Comment; continue; }
				var header = TomlHeader.Match(raw[i]);
				if (header.Success)
				{
					section = Regex.Replace(header.Groups[1].Value, @"\s", "");
					if (!sections.Add(section)) throw new TomlError("line " + l.Number + ": section [" + section + "] is declared twice");
					l.Kind = Kind.Section;
					l.Section = section;
					continue;
				}
				var key = TomlKey.Match(raw[i]);
				if (!key.Success) throw new TomlError("line " + l.Number + ": not a 'Key = value' line: " + Show(t));
				l.Kind = Kind.Key;
				l.Key = key.Groups[1].Value;
				string rest = key.Groups[2].Value;
				string value, trail;
				while (!SplitValue(rest, out value, out trail))	// an array or """string""" that goes on
				{
					if (++i >= raw.Count) throw new TomlError("line " + l.Number + ": the value of " + l.Key + " never ends");
					l.Raw += "\n" + raw[i];
					rest += "\n" + raw[i];
				}
				l.Value = value;
				l.Trail = trail;
				if (TypeOf(value) == null) throw new TomlError("line " + l.Number + ": '" + Show(value) + "' is not a TOML value (" + l.Key + ")");
				if (!keys.Add(section + "." + l.Key)) throw new TomlError("line " + l.Number + ": " + l.Key + " is set twice in [" + section + "]");
			}
			return result;
		}

		static string Show(string s) { return s.Length > 60 ? s.Substring(0, 60) + "..." : s; }

		// False while the value is not complete (open bracket or triple quote).
		static bool SplitValue(string rest, out string value, out string trail)
		{
			int depth = 0, i = 0;
			value = trail = "";
			while (i < rest.Length)
			{
				char c = rest[i];
				if (c == '"' || c == '\'')
				{
					string q = new string(c, 3);
					bool triple = i + 3 <= rest.Length && rest.Substring(i, 3) == q;
					int j = i + (triple ? 3 : 1);
					for (; ; j++)
					{
						if (j >= rest.Length || (!triple && rest[j] == '\n'))
						{
							if (triple) return false;
							value = rest;	// unterminated string: TypeOf rejects it
							return true;
						}
						if (c == '"' && rest[j] == '\\') { j++; continue; }
						if (triple ? (j + 3 <= rest.Length && rest.Substring(j, 3) == q) : rest[j] == c) break;
					}
					i = j + (triple ? 3 : 1);
					continue;
				}
				if (c == '[' || c == '{') depth++;
				else if (c == ']' || c == '}') depth--;
				else if (c == '#')
				{
					if (depth == 0) break;
					int nl = rest.IndexOf('\n', i);
					if (nl < 0) return false;
					i = nl;
					continue;
				}
				i++;
			}
			if (depth > 0) return false;
			value = rest.Substring(0, Math.Min(i, rest.Length)).Trim();
			trail = i < rest.Length ? rest.Substring(i).Trim() : "";
			return true;
		}

		public static string TypeOf(string v)
		{
			if (v.Length == 0) return null;
			if (v == "true" || v == "false") return "bool";
			if (v[0] == '"' || v[0] == '\'') return v.Length >= 2 && v[v.Length - 1] == v[0] ? "string" : null;
			if (v[0] == '[') return v[v.Length - 1] == ']' ? "array" : null;
			if (!TomlScalar.IsMatch(v)) return null;
			if (v.StartsWith("0x") || v.StartsWith("0o") || v.StartsWith("0b")) return "int";
			return v.IndexOfAny(new[] { '.', 'e', 'E', 'n' }) >= 0 ? "float" : "int";
		}

		// The same rules as Locations::IniFile: ';' comments only, no comments after a value.
		public static List<Line> ParseIni(List<string> raw)
		{
			var result = new List<Line>();
			string section = null;
			for (int i = 0; i < raw.Count; i++)
			{
				var l = new Line { Raw = raw[i], Number = i + 1, Section = section };
				string t = raw[i].Trim(' ', '\t', '\r');
				result.Add(l);
				if (t.Length == 0) { l.Kind = Kind.Blank; continue; }
				if (t[0] == ';') { l.Kind = Kind.Comment; continue; }
				if (t[0] == '[')
				{
					int close = t.IndexOf(']');
					if (close < 0) { l.Kind = Kind.Other; continue; }
					section = t.Substring(1, close - 1).Trim();
					l.Kind = Kind.Section;
					l.Section = section;
					continue;
				}
				int eq = t.IndexOf('=');
				if (eq < 0 || section == null || t.Substring(0, eq).Trim().Length == 0) { l.Kind = Kind.Other; continue; }
				l.Kind = Kind.Key;
				l.Key = t.Substring(0, eq).Trim();
				l.Value = t.Substring(eq + 1).Trim();
				l.Trail = "";
			}
			return result;
		}

		public static bool Number(string text, out double value)
		{
			string s = text.Trim().ToLowerInvariant().Replace("_", "");
			if (s == "true") { value = 1; return true; }
			if (s == "false") { value = 0; return true; }
			if (s.StartsWith("0x"))
			{
				long hex;
				bool ok = long.TryParse(s.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out hex);
				value = hex;
				return ok;
			}
			return double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out value);
		}
	}

	// ---------------------------------------------------------------- what NVGX knows

	class DefaultKey
	{
		public string Full, Section, Key, Type;
		public double Min = double.NaN, Max = double.NaN;
	}

	public class Knowledge
	{
		internal List<DefaultKey> Keys = new List<DefaultKey>();
		internal Dictionary<string, DefaultKey> Exact = new Dictionary<string, DefaultKey>(StringComparer.Ordinal);
		internal Dictionary<string, DefaultKey> AnyCase = new Dictionary<string, DefaultKey>(StringComparer.OrdinalIgnoreCase);
		internal Dictionary<string, string[]> Rename = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);
		internal Dictionary<string, string[]> P84Copy = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);
		internal Dictionary<string, string> Changed = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
		internal Dictionary<string, string[]> Clamp = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);
		internal Dictionary<string, string[]> StockDefault = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);
		internal List<string[]> Drops = new List<string[]>();
		internal HashSet<string> StockKeys = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
		internal HashSet<string> P84Keys = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
		internal HashSet<string> StormLook = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
		internal HashSet<string> StormNew = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
		internal HashSet<string> StormDead = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

		public Knowledge(string defaultsToml, string rulesTsv)
		{
			bool bom; string eol;
			foreach (var l in Text.ParseToml(Text.Split(defaultsToml, out bom, out eol)))
			{
				if (l.Kind != Kind.Key) continue;
				var k = new DefaultKey { Section = l.Section, Key = l.Key, Full = l.Section + "." + l.Key, Type = Text.TypeOf(l.Value) };
				var range = Regex.Match(l.Trail, @"^#\s*\[\s*(-?\d+(?:\.\d+)?)\s*-\s*(-?\d+(?:\.\d+)?)\s*\]");
				if (range.Success)
				{
					Text.Number(range.Groups[1].Value, out k.Min);
					Text.Number(range.Groups[2].Value, out k.Max);
				}
				Keys.Add(k);
				Exact[k.Full] = k;
				AnyCase[k.Full] = k;
			}
			foreach (var row in rulesTsv.Split('\n').Select(r => r.TrimEnd('\r')).Where(r => r.Length > 0 && r[0] != '#'))
			{
				var f = row.Split('\t');
				var a = f.Length > 2 ? f[2] : "";
				var b = f.Length > 3 ? f[3] : "";
				switch (f[0])
				{
					case "rename": Rename[f[1]] = new[] { a, b }; break;
					case "p84copy": P84Copy[f[1]] = new[] { a, b }; break;
					case "drop": Drops.Add(new[] { f[1], b }); break;
					case "changed": Changed[f[1]] = b; break;
					case "clamp": Clamp[f[1]] = new[] { a, b }; break;
					case "stockkey": StockKeys.Add(f[1]); break;
					case "p84key": P84Keys.Add(f[1]); break;
					case "stockdefault": StockDefault[f[1]] = new[] { a, b }; break;
					case "stormlook": StormLook.Add(f[1]); break;
					case "stormnew": StormNew.Add(f[1]); break;
					case "stormdead": StormDead.Add(f[1]); break;
				}
			}
		}

		internal string WhyGone(string full)
		{
			foreach (var d in Drops)
			{
				bool prefix = d[0].EndsWith("*");
				if (prefix ? full.StartsWith(d[0].Substring(0, d[0].Length - 1), StringComparison.OrdinalIgnoreCase)
						   : full.Equals(d[0], StringComparison.OrdinalIgnoreCase))
					return d[1];
			}
			return P84Keys.Contains(full) ? "a p84 setting that NVGX does not have" : "NVGX has no setting with this name";
		}
	}

	// ---------------------------------------------------------------- one file

	class FileConverter
	{
		public const string Marker = "NVGX preset converter";
		const string BlockStart = ">>> NVGX preset converter";
		const string BlockEnd = "<<< NVGX preset converter";
		const string Storm = "_Shaders.Sandstorm.Main";

		readonly Knowledge K;
		readonly Options O;
		readonly bool Ini;
		readonly FileResult R;
		readonly string C;				// comment prefix
		readonly StringComparer Cmp;	// TOML names are case-sensitive in NVGX, preset INI names are not

		HashSet<string> Present;		// full names the file sets
		HashSet<string> Added;
		List<Line> Lines;
		Dictionary<string, List<string>> Inserts;	// section -> lines to add there
		List<string> InsertOrder;

		public FileConverter(Knowledge k, Options o, bool ini, FileResult r)
		{
			K = k; O = o; Ini = ini; R = r;
			C = ini ? ";" : "#";
			Cmp = ini ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal;
		}

		static string Full(string section, string key, bool ini) { return (ini ? "_" : "") + section + "." + key; }
		static string SectionOf(string full) { return full.Substring(0, full.LastIndexOf('.')); }
		static string KeyOf(string full) { return full.Substring(full.LastIndexOf('.') + 1); }
		string Shown(string full) { return Ini && full.StartsWith("_") ? full.Substring(1) : full; }
		string FileSection(string tomlSection) { return Ini && tomlSection.StartsWith("_") ? tomlSection.Substring(1) : tomlSection; }
		bool Has(string full) { return Present.Contains(full) || Added.Contains(full); }

		// Drops what an earlier run added, so converting a converted file gives the same file again.
		static List<string> StripOwn(List<string> lines, string c)
		{
			var result = new List<string>(lines);
			if (result.Count > 0 && result[0].StartsWith(c + " " + Marker + ":", StringComparison.Ordinal)) result.RemoveAt(0);
			int start = result.FindIndex(l => l.StartsWith(c + " " + BlockStart, StringComparison.Ordinal));
			if (start >= 0)
			{
				int end = result.FindIndex(start, l => l.StartsWith(c + " " + BlockEnd, StringComparison.Ordinal));
				if (end >= 0)
				{
					result.RemoveRange(start, end - start + 1);
					if (start > 0 && result[start - 1].Length == 0) result.RemoveAt(start - 1);
				}
			}
			return result;
		}

		public string Convert(string input)
		{
			bool bom; string eol;
			var raw = StripOwn(Text.Split(input, out bom, out eol), C);
			Lines = Ini ? Text.ParseIni(raw) : Text.ParseToml(raw);
			Present = new HashSet<string>(Cmp);
			Added = new HashSet<string>(Cmp);
			Inserts = new Dictionary<string, List<string>>(Cmp);
			InsertOrder = new List<string>();
			foreach (var l in Lines.Where(l => l.Kind == Kind.Key))
			{
				R.KeysIn++;
				if (!Present.Add(Full(l.Section, l.Key, Ini)))
					R.Add(What.Warning, Shown(Full(l.Section, l.Key, Ini)), "set twice (line " + l.Number + "); NVGX reads the first one. Both lines are left as they were");
			}
			R.Format = Format();
			var originally = new HashSet<string>(Present, StringComparer.OrdinalIgnoreCase);
			bool oldStorm = OldStorm();

			var output = new List<string[]>();	// { section or null, text }
			var seenSections = new HashSet<string>(Cmp);
			foreach (var l in Lines)
			{
				if (l.Kind == Kind.Section)
				{
					string name = l.Section;
					if (Ini && !seenSections.Add(name)) R.Add(What.Warning, name, "section appears twice; NVGX looks keys up in the first one only");
					output.Add(new[] { l.Section, Header(l) });
				}
				else if (l.Kind == Kind.Key) foreach (var text in Key(l)) output.Add(new[] { l.Section, text });
				else
				{
					if (l.Kind == Kind.Other) R.Add(What.Warning, "line " + l.Number, "not a setting NVGX can read; left as it was: " + l.Raw.Trim());
					output.Add(new[] { l.Kind == Kind.Comment || l.Kind == Kind.Blank ? null : l.Section, l.Raw });
				}
			}

			// lines for another section than the one they came from (renames)
			foreach (var section in InsertOrder)
			{
				int at = -1;
				for (int i = 0; i < output.Count; i++)
					if (output[i][0] != null && Cmp.Equals(output[i][0], section)) at = i;
					else if (at >= 0 && output[i][0] != null) break;
				var add = Inserts[section].Select(t => new[] { section, t }).ToList();
				if (at >= 0) output.InsertRange(at + 1, add);
				else
				{
					if (output.Count > 0 && output[output.Count - 1][1].Length > 0) output.Add(new[] { (string)null, "" });
					output.Add(new[] { section, "[" + section + "]" });
					output.AddRange(add);
				}
			}

			var result = new List<string> { C + " " + Marker + ": your settings are kept. Lines marked 'removed' are ones NVGX does not use." };
			result.AddRange(output.Select(p => p[1]));
			result.AddRange(MissingBlock(output));
			FileWarnings(originally, oldStorm);
			return Text.Join(result, bom, eol);
		}

		string Format()
		{
			var all = Present.Select(p => p).ToList();
			Func<Func<string, bool>, int> count = f => all.Count(f);
			int p84 = count(k => K.P84Keys.Contains(k) || k.StartsWith("_Shaders.LUT.", StringComparison.Ordinal) || k.EndsWith(".LegacyFog", StringComparison.OrdinalIgnoreCase));
			int older = count(k => Regex.IsMatch(k, @"^_Shaders\.ShadowsExteriors\.(Near|Middle|Far|Lod)\.", RegexOptions.IgnoreCase));
			int ours = count(k => (K.AnyCase.ContainsKey(k) && !K.StockKeys.Contains(k)) || k.StartsWith("_OurFeatures.", StringComparison.OrdinalIgnoreCase));
			if (Ini)
				return "Cartographer preset" + (p84 > 0 ? " with p84 keys" : older > 0 ? " with keys from an older NVR" : ours > 0 ? " (NVGX or an earlier fork)" : " (NVR keys)");
			if (p84 >= 5) return "p84 / Optimized fork settings file";
			if (ours > 0) return "NVGX or earlier fork settings file";
			if (older > 0) return "NVR settings file with keys from before 4.4.1";
			return "New Vegas Reloaded 4.4.1 settings file";
		}

		bool OldStorm()
		{
			var keys = Present.Where(p => p.StartsWith(Storm + ".", StringComparison.OrdinalIgnoreCase)).Select(KeyOf).ToList();
			return keys.Any(K.StormDead.Contains) || (keys.Any(K.StormLook.Contains) && !keys.Any(K.StormNew.Contains));
		}

		void FileWarnings(HashSet<string> originally, bool oldStorm)
		{
			if (oldStorm && !O.ResetSandstorm)
				R.Add(What.Warning, Shown(Storm), "Old sandstorm values, kept. They can flatten NVGX's storm: tick 'Replace old sandstorm settings' to use NVGX's instead");
			if (R.Format.Contains("p84"))
				R.Add(What.Warning, "(whole file)", "Made for p84: values kept, but some effects look different in NVGX. Check it in game");
			if (!Ini && !originally.Any(k => k.StartsWith("_OurFeatures.", StringComparison.OrdinalIgnoreCase)))
				foreach (var d in K.StockDefault.Where(d => !originally.Contains(d.Key)))
					R.Add(What.Warning, d.Key, "Not in your file: NVR used " + d.Value[0] + ", NVGX uses " + d.Value[1]);
		}

		// Preset INI names are matched without case by NVGX only in part, so spell known sections the way the defaults do.
		string Header(Line l)
		{
			if (!Ini) return l.Raw;
			var known = K.Keys.FirstOrDefault(k => k.Section.Equals("_" + l.Section, StringComparison.OrdinalIgnoreCase));
			if (known == null || known.Section == "_" + l.Section) return l.Raw;
			R.Add(What.Changed, l.Section, "section name spelled " + known.Section.Substring(1) + ", as NVGX spells it");
			return "[" + known.Section.Substring(1) + "]";
		}

		List<string> Gone(Line l, string full, string why)
		{
			R.Add(What.Removed, Shown(full), "was " + l.Value.Replace('\n', ' ') + ": " + why);
			var parts = l.Raw.Split('\n').Select(p => C + " removed: " + p).ToList();
			parts[parts.Count - 1] += "    " + (Ini ? "(" + why + ")" : "# " + why);
			return parts;
		}

		string Setting(string key, string value, string trail)
		{
			return Ini ? key + "=" + value : key + " = " + value + (string.IsNullOrEmpty(trail) ? "" : "    " + trail);
		}

		// Puts "key = value" (with a note line above) in its section: here, or later in another one.
		void Place(Line from, string full, string value, string trail, string note, List<string> here)
		{
			string section = FileSection(SectionOf(full));
			var lines = new[] { C + " " + note, Setting(KeyOf(full), value, trail) };
			Added.Add(full);
			if (Cmp.Equals(section, from.Section)) { here.AddRange(lines); return; }
			if (!Inserts.ContainsKey(section)) { Inserts[section] = new List<string>(); InsertOrder.Add(section); }
			Inserts[section].AddRange(lines);
		}

		// Turns a value into the type NVGX expects. NVGX ignores a TOML value of the wrong type (except true/false for a
		// number), so a fix here makes the line work for the first time; it is always reported.
		bool Fit(DefaultKey d, string value, out string fitted, out string note)
		{
			fitted = value;
			note = null;
			if (d.Type == "string")
			{
				if (Ini) { if (value.Length >= 80) note = "longer than 79 characters: NVGX ignores it"; return true; }
				return Text.TypeOf(value) == "string";
			}
			double number;
			if (Ini)
			{
				if (value.Length == 0) return true;		// NVGX skips empty values
				if (Text.Number(value, out number)) return true;
				var stripped = Regex.Replace(value, @"\s*(;|#|//).*$", "");
				if (stripped.Length > 0 && Text.Number(stripped, out number))
				{
					fitted = stripped;
					note = "NVGX ignored this line because of the comment after the value; the comment is gone, so " + stripped + " now takes effect";
					return true;
				}
				return false;
			}
			string type = Text.TypeOf(value);
			if (type == "string" || type == "array" || !Text.Number(value, out number)) return false;
			if (type == d.Type) return true;
			string ignored = "NVR and NVGX ignored this line (wrong type); written as ";
			bool whole = !double.IsInfinity(number) && !double.IsNaN(number) && number == Math.Floor(number) && Math.Abs(number) < int.MaxValue;
			if (d.Type == "float" && type == "int")
			{
				fitted = number.ToString("0", CultureInfo.InvariantCulture) + ".0";
				note = ignored + fitted + ", so it now takes effect";
				return true;
			}
			if (d.Type == "int" && type == "bool")
			{
				fitted = number == 1 ? "1" : "0";
				note = value + " written as " + fitted + " (NVGX reads it the same way)";
				return true;
			}
			if (d.Type == "int" && type == "float" && whole)
			{
				fitted = number.ToString("0", CultureInfo.InvariantCulture);
				note = ignored + fitted + ", so it now takes effect";
				return true;
			}
			if (d.Type == "bool" && type == "int" && (number == 0 || number == 1))
			{
				fitted = number == 1 ? "true" : "false";
				note = ignored + fitted + ", so it now takes effect";
				return true;
			}
			return false;
		}

		void Checks(DefaultKey d, string value)
		{
			string note;
			// a number in LimitFrequency already means what it says; true/false is reported by Fit
			if (K.Changed.TryGetValue(d.Full, out note) && !d.Full.EndsWith(".Ortho.LimitFrequency")) R.Add(What.Warning, Shown(d.Full), note);
			double number;
			if (d.Type == "string" || !Text.Number(value, out number)) return;
			string[] clamp;
			double lo, hi;
			if (K.Clamp.TryGetValue(d.Full, out clamp) && Text.Number(clamp[0], out lo) && Text.Number(clamp[1], out hi))
			{
				if (number < lo || number > hi) R.Add(What.Warning, Shown(d.Full), "value " + value + " is kept, but NVGX limits it to " + clamp[0] + " - " + clamp[1]);
			}
			else if (!double.IsNaN(d.Min) && (number < d.Min || number > d.Max))
				R.Add(What.Warning, Shown(d.Full), "value " + value + " is kept, but it is outside the documented range " +
					d.Min.ToString(CultureInfo.InvariantCulture) + " - " + d.Max.ToString(CultureInfo.InvariantCulture));
		}

		string Bool(bool b) { return b ? "true" : "false"; }

		List<string> Key(Line l)
		{
			string full = Full(l.Section, l.Key, Ini);
			var same = new List<string>();

			if (l.Section.Length == 0) return Gone(l, l.Key, "it is outside any section, so nothing reads it");
			if (Ini && l.Section.StartsWith("_")) return Gone(l, full, "never worked: preset section names have no underscore");

			if (!Ini && full.StartsWith("_Preset.Performance.", StringComparison.Ordinal))
			{
				if (K.Exact.ContainsKey("_" + full.Substring("_Preset.Performance.".Length))) { R.Add(What.Kept, full, l.Value); same.Add(l.Raw); return same; }
				return Gone(l, full, "performance preset value for a setting NVGX does not have");
			}

			if (O.ResetSandstorm && SectionOf(full).Equals(Storm, StringComparison.OrdinalIgnoreCase) && !l.Key.Equals("Keyword", StringComparison.OrdinalIgnoreCase)
				&& K.AnyCase.ContainsKey(full))
				return Gone(l, full, "old sandstorm value, set aside on request; NVGX's own applies");

			var fog = Regex.Match(full, @"^(_Shaders\.VolumetricFog\.(Main|Interiors))\.LegacyFog$", RegexOptions.IgnoreCase);
			if (fog.Success)
			{
				string modern = fog.Groups[1].Value + ".Modern";
				double legacy;
				if (!Text.Number(l.Value, out legacy)) return Gone(l, full, "not true or false");
				if (Has(modern)) return Gone(l, full, "Modern is set in this file and wins");
				var result = Gone(l, full, "NVGX uses Modern instead (the opposite)");
				Place(l, modern, Bool(legacy == 0), "", "from LegacyFog = " + l.Value, result);
				R.Add(What.Renamed, Shown(full), "-> Modern = " + Bool(legacy == 0) + " (p84's switch, turned around)");
				return result;
			}

			string[] rename;
			if (K.Rename.TryGetValue(full, out rename) && !Cmp.Equals(full, rename[0]))
			{
				var target = K.Exact[rename[0]];
				if (Has(target.Full)) return Gone(l, full, "old name of " + KeyOf(target.Full) + ", which this file also sets; that one wins");
				string value = l.Value, fitted, note;
				if (target.Key.EndsWith("File", StringComparison.Ordinal) && value.Trim('"', '\'').Length == 0)
					return Gone(l, full, "empty: no LUT file was set here");
				if (value.Trim('"', '\'').Equals("neutral_lut.png", StringComparison.OrdinalIgnoreCase)) value = Ini ? "neutral_32.dds" : "\"neutral_32.dds\"";
				if (!Fit(target, value, out fitted, out note)) return Gone(l, full, "renamed to " + KeyOf(target.Full) + ", but the value is not a " + target.Type);
				var result = new List<string>();
				Place(l, target.Full, fitted, l.Trail, "renamed from " + Shown(full), result);
				R.Add(What.Renamed, Shown(full), "-> " + Shown(target.Full) + " = " + fitted + " (" + rename[1] + ")" +
					(fitted != l.Value ? "; value was " + l.Value : "") + (Ini ? "; NVGX ignored the old name in presets" : ""));
				if (target.Key.EndsWith("File", StringComparison.Ordinal)) R.Add(What.Warning, Shown(target.Full), "check that the LUT file " + fitted + " is installed");
				if (target.Key != "File" && target.Key.EndsWith("File", StringComparison.Ordinal))
					R.Add(What.Warning, Shown(target.Full), "NVGX only uses this one when 'LUT night/interior slots' is on (NVGX menu: Shaders > Lut)");
				Checks(target, fitted);
				return result;
			}

			DefaultKey d;
			if (!K.Exact.TryGetValue(full, out d) && !K.AnyCase.TryGetValue(full, out d)) return Gone(l, full, K.WhyGone(full));
			bool respelled = d.Full != full;
			if (!Ini && respelled && Present.Contains(d.Full)) return Gone(l, full, "wrong capitals, and this file also sets " + d.Full + "; that one wins");

			string fit, why;
			if (!Fit(d, l.Value, out fit, out why))
				return Gone(l, full, "NVGX expects a " + (d.Type == "float" ? "number with a decimal point" : d.Type == "int" ? "whole number" : d.Type == "bool" ? "true or false" : "text in quotes") +
					", so it ignored this value");

			var lines = new List<string>();
			if (respelled && !Ini)
			{
				Place(l, d.Full, fit, l.Trail, "spelled as NVGX spells it (was " + full + ")", lines);
				R.Add(What.Changed, full, "NVGX is case-sensitive and ignored this; written as " + d.Full + " = " + fit + ", so it now takes effect");
			}
			else
			{
				bool rewrite = fit != l.Value || (Ini && l.Key != d.Key);
				if (rewrite && why != null) lines.Add(C + " changed from " + l.Value);
				lines.Add(rewrite ? Setting(d.Key, fit, l.Trail) : l.Raw);
				if (why != null) R.Add(why.StartsWith("longer") ? What.Warning : What.Changed, Shown(d.Full), why);
				else if (rewrite) R.Add(What.Changed, Shown(d.Full), "spelled as NVGX spells it (was " + l.Key + "), value kept");
				else R.Add(What.Kept, Shown(d.Full), l.Value.Replace('\n', ' '));
			}

			// A p84 file used one fog number for both fog models; NVGX has a second key for the modern one.
			string[] copy;
			if (K.P84Copy.TryGetValue(d.Full, out copy) && Present.Contains(SectionOf(d.Full) + ".LegacyFog") && !Has(copy[0]))
			{
				Place(l, copy[0], fit, "", "p84 used " + d.Key + " for its modern fog too", lines);
				R.Add(What.Renamed, Shown(d.Full), "kept, and also written as " + KeyOf(copy[0]) + " = " + fit + " (p84 used it for its modern fog)");
			}
			Checks(d, fit);
			return lines;
		}

		// Names only, no values: an uncommented stale value would stop the key following the defaults.
		List<string> MissingBlock(List<string[]> output)
		{
			var have = new HashSet<string>(Present, Cmp);
			have.UnionWith(Added);
			var sections = new HashSet<string>(output.Where(p => p[0] != null).Select(p => (Ini ? "_" : "") + p[0]), StringComparer.OrdinalIgnoreCase);
			var missing = K.Keys.Where(k => !k.Section.StartsWith("_Preset.") && !have.Contains(k.Full) && (!Ini || sections.Contains(k.Section))).ToList();
			R.Missing = missing.Count;
			var block = new List<string>();
			if (missing.Count == 0) return block;
			block.Add("");
			block.Add(C + " " + BlockStart + ": settings this file leaves out (comments only)");
			block.Add(C + (Ini ? " A preset does not need them: NVGX takes them from the default preset, your settings file, then NewVegasReloaded.dll.defaults.toml."
							   : " NVGX takes them from NewVegasReloaded.dll.defaults.toml, which also says what each one does."));
			foreach (var group in missing.GroupBy(k => k.Section))
			{
				block.Add(C + " [" + FileSection(group.Key) + "]");
				var line = new StringBuilder();
				foreach (var k in group)
				{
					if (line.Length + k.Key.Length > 110) { block.Add(C + "   " + line.ToString().TrimEnd()); line.Clear(); }
					line.Append(k.Key).Append(", ");
				}
				block.Add(C + "   " + line.ToString().TrimEnd(' ', ','));
			}
			block.Add(C + " " + BlockEnd);
			return block;
		}
	}

	// ---------------------------------------------------------------- a run over a file or folder

	public static class Converter
	{
		public const string ConvertedFolder = "converted";		// output of earlier versions; still not searched
		public const string OriginalMark = ".original";			// NVGX only loads names ending in .toml or .ini

		// The name the file as it is now is kept under. An older original is never written over.
		static string Keep(string path)
		{
			for (int n = 1; ; n++)
			{
				string kept = path + OriginalMark + (n == 1 ? "" : n.ToString());
				if (!File.Exists(kept)) { File.Copy(path, kept); return kept; }
				if (Decode(kept) == Decode(path)) return kept;
			}
		}

		static string Decode(string path) { return Text.Bytes.GetString(File.ReadAllBytes(path)); }

		// Why this file is not an NVGX settings file or preset; null when it is one.
		static string NotOurs(string path, string text, bool ini)
		{
			if (text.StartsWith("ÿþ") || text.StartsWith("þÿ")) return "saved as UTF-16; NVGX cannot read that either. Save it as UTF-8 or ANSI";
			var sections = Regex.Matches(text, @"^(?:ï»¿)?[ \t]*\[\s*([^\]\r\n]+?)\s*\]", RegexOptions.Multiline).Cast<Match>().Select(m => m.Groups[1].Value);
			string pattern = ini ? @"^_?(Shaders|Main)\." : @"^_(Shaders|Main|Preset|OurFeatures|Weathers)(\.|$)";
			if (sections.Any(s => Regex.IsMatch(s, pattern, RegexOptions.IgnoreCase))) return null;
			return ini ? "not an NVR preset (location list, lighting preset or another mod's file)"
					   : "not an NVR settings file: nothing to convert";
		}

		static FileResult One(Knowledge k, Options o, string input, string output, bool named, bool inPlace)
		{
			var r = new FileResult { Input = input };
			try
			{
				string ext = Path.GetExtension(input).ToLowerInvariant();
				string text = Decode(input);
				if (text.TrimStart('ï', '»', '¿', ' ', '\r', '\n').StartsWith("<"))
				{
					r.Skipped = "this is the XML settings file of a very old NVR (before 4.x). Not supported; NVR's convertConfig.py turns it into a toml first";
					return r;
				}
				// by extension; a renamed copy (x.toml.bak) is told apart by its section names
				bool ini = ext == ".ini" || (ext != ".toml" && !Regex.IsMatch(text, @"^[ \t]*\[_", RegexOptions.Multiline));
				r.Ini = ini;
				string why = NotOurs(input, text, ini);
				if (why != null)
				{
					r.Skipped = why;
					if (named) r.Error = why;
					return r;
				}
				string result = new FileConverter(k, o, ini, r).Convert(text);
				if (!ini && !Path.GetFileName(input).Equals("NewVegasReloaded.dll.toml", StringComparison.OrdinalIgnoreCase))
					r.Add(What.Warning, "(file name)", "Spare or backup copy? NVGX only loads a file named NewVegasReloaded.dll.toml");
				if (inPlace)
				{
					// a file that needs no change is left alone, with nothing beside it
					if (result != text)
					{
						r.Original = Keep(input);
						File.WriteAllText(output, result, Text.Bytes);
					}
				}
				else
				{
					if (string.Equals(Path.GetFullPath(input), Path.GetFullPath(output), StringComparison.OrdinalIgnoreCase))
						throw new IOException("the output would overwrite the input; choose another output folder");
					Directory.CreateDirectory(Path.GetDirectoryName(output));
					if (File.Exists(output) && Decode(output) != result)
					{
						File.Copy(output, output + ".previous", true);
						r.Add(What.Warning, "output", "a different converted file was already there; it is saved as " + Path.GetFileName(output) + ".previous");
					}
					File.WriteAllText(output, result, Text.Bytes);
				}
				r.Output = output;
			}
			catch (TomlError e)
			{
				r.Items.Clear();
				r.Error = "NVGX cannot read this file, so it would ignore all of it. Fix this and convert again: " + e.Message;
			}
			catch (Exception e)
			{
				r.Error = e.Message;
			}
			return r;
		}

		static IEnumerable<string> Walk(string folder, string skip)
		{
			foreach (var f in Directory.GetFiles(folder).OrderBy(f => f, StringComparer.OrdinalIgnoreCase)) yield return f;
			foreach (var d in Directory.GetDirectories(folder).OrderBy(d => d, StringComparer.OrdinalIgnoreCase))
			{
				string name = Path.GetFileName(d);
				if (name.Equals(ConvertedFolder, StringComparison.OrdinalIgnoreCase) || name.StartsWith("_backup", StringComparison.OrdinalIgnoreCase)) continue;
				if (skip != null && Path.GetFullPath(d).Equals(skip, StringComparison.OrdinalIgnoreCase)) continue;
				if ((File.GetAttributes(d) & FileAttributes.ReparsePoint) != 0) continue;
				foreach (var f in Walk(d, skip)) yield return f;
			}
		}

		static bool Candidate(string file)
		{
			string name = Path.GetFileName(file).ToLowerInvariant();
			if (name == "meta.ini" || name.EndsWith(".defaults.toml") || name.EndsWith(".maxquality.toml")) return false;
			return name.EndsWith(".toml") || name.EndsWith(".ini");
		}

		static bool IsArchive(string path)
		{
			string ext = Path.GetExtension(path).ToLowerInvariant();
			return ext == ".zip" || ext == ".7z" || ext == ".rar";
		}

		// Windows' own tar.exe (libarchive) opens zip, 7z and most rar files, and refuses paths that leave the target folder.
		static void Unpack(string archive, string into)
		{
			string tar = Path.Combine(Environment.SystemDirectory, "tar.exe");
			string cannot = "Could not open this archive. Unpack it yourself, then drop the folder on this window.";
			if (!File.Exists(tar)) throw new IOException(cannot);
			Directory.CreateDirectory(into);
			var start = new ProcessStartInfo(tar, "-xf \"" + archive + "\" -C \"" + into + "\"") { UseShellExecute = false, CreateNoWindow = true };
			using (var p = Process.Start(start))
			{
				p.WaitForExit();
				if (p.ExitCode != 0) throw new IOException(cannot);
			}
		}

		public static RunResult Run(Knowledge k, string input, Options o)
		{
			var run = new RunResult();
			string temp = null;
			try
			{
				input = Path.GetFullPath(input).TrimEnd('\\', '/');
				run.Input = input;
				bool folder = Directory.Exists(input);
				if (!folder && !File.Exists(input)) { run.Error = "not found: " + input; return run; }
				bool archive = !folder && IsArchive(input);
				string home = folder ? input : Path.GetDirectoryName(input);
				run.InPlace = !archive && o.Out == null;
				string usual = archive ? Path.Combine(home, Path.GetFileNameWithoutExtension(input) + " - NVGX") : home;
				run.OutputRoot = Path.GetFullPath(o.Out ?? usual).TrimEnd('\\', '/');
				if (!run.InPlace && run.OutputRoot.Equals(home, StringComparison.OrdinalIgnoreCase)) { run.Error = "the output folder is the input folder; the input would be overwritten"; return run; }
				if (!folder && Regex.IsMatch(input, Regex.Escape(OriginalMark) + @"\d*$", RegexOptions.IgnoreCase))
				{
					run.Error = "this is a kept original. To convert it again, copy it and remove " + OriginalMark + " from the copy's name";
					return run;
				}

				string tree = input;
				if (archive)
				{
					temp = Path.Combine(Path.GetTempPath(), "nvgx-" + Guid.NewGuid().ToString("N").Substring(0, 8));
					Unpack(input, temp);
					tree = temp;
					folder = true;
				}
				if (folder)
				{
					foreach (var f in Walk(tree, run.OutputRoot).Where(Candidate).ToList())
						run.Files.Add(One(k, o, f, Path.Combine(run.OutputRoot, f.Substring(tree.Length + 1)), false, run.InPlace));
					// show files of an archive as "<archive>\path", not where they were unpacked
					if (temp != null) foreach (var f in run.Files) f.Input = input + f.Input.Substring(temp.Length);
				}
				else
					run.Files.Add(One(k, o, input, Path.Combine(run.OutputRoot, Path.GetFileName(input)), true, run.InPlace));

				if (!run.Converted.Any() && !run.Failed.Any())
					run.Error = run.Files.Count == 1 ? run.Files[0].Skipped : "no NVR settings file or preset found in " + input;
				if (run.Files.Count > 0)
				{
					Directory.CreateDirectory(run.OutputRoot);
					run.ReportPath = Path.Combine(run.OutputRoot, folder ? "conversion-report.txt" : Path.GetFileName(input) + ".report.txt");
					File.WriteAllText(run.ReportPath, Report(run), Text.Bytes);
				}
			}
			catch (Exception e)
			{
				run.Error = e.Message;
			}
			finally
			{
				if (temp != null && Directory.Exists(temp))
					try { Directory.Delete(temp, true); }
					catch (Exception) { }	// a read-only file in the archive: Windows clears the temp folder later
			}
			return run;
		}

		// The rows of features.tsv that none of the converted files switches on. Nothing is changed: it is only advice.
		public static List<string[]> Suggest(string featuresTsv, IEnumerable<RunResult> runs)
		{
			var set = new List<KeyValuePair<string, string>>();
			foreach (var f in runs.SelectMany(r => r.Converted))
			{
				bool bom; string eol;
				var raw = Text.Split(Decode(f.Output), out bom, out eol);
				foreach (var l in (f.Ini ? Text.ParseIni(raw) : Text.ParseToml(raw)).Where(l => l.Kind == Kind.Key))
					set.Add(new KeyValuePair<string, string>((f.Ini ? "_" : "") + l.Section + "." + l.Key, l.Value));
			}
			var on = set.ToLookup(p => p.Key, p => p.Value, StringComparer.OrdinalIgnoreCase);
			return featuresTsv.Split('\n').Select(r => r.TrimEnd('\r')).Where(r => r.Length > 0 && r[0] != '#').Select(r => r.Split('\t'))
				.Where(f => !on[f[1]].Any(v =>
				{
					double number;
					if (!Text.Number(v, out number)) return false;
					return f[2] == "false" ? number == 0 : number > 0;
				})).ToList();
		}

		public static string Report(RunResult run)
		{
			var sb = new StringBuilder();
			Action<string> line = s => sb.Append(s).Append("\r\n");
			line("NVGX preset converter report");
			line("Input:  " + run.Input);
			line("Output: " + run.OutputRoot);
			line("Converted " + run.Converted.Count() + " file(s), " + run.Failed.Count() + " failed, " + run.Files.Count(f => f.Skipped != null && f.Error == null) + " skipped.");
			Func<What, int> total = w => run.Converted.Sum(f => f.Count(w));
			line("Settings: " + run.Converted.Sum(f => f.KeysIn) + " read, " + total(What.Kept) + " kept as they were, " + total(What.Renamed) + " renamed, " +
				total(What.Changed) + " fixed, " + total(What.Removed) + " not used by NVGX, " + total(What.Warning) + " to check.");
			line(run.InPlace ? "Converted in place. Each file that changed has its original beside it, with " + OriginalMark + " on the end." : "Your original files were not touched.");
			foreach (var f in run.Failed) { line(""); line("FAILED " + f.Input); line("  " + f.Error); }
			foreach (var f in run.Converted)
			{
				line("");
				line("==== " + f.Input);
				line("Format: " + f.Format + ". " + f.KeysIn + " settings; " + f.Missing + " not set (left to the defaults).");
				line("Written to: " + f.Output);
				if (run.InPlace) line(f.Original != null ? "Original kept as: " + f.Original : "Already in NVGX format: left as it was.");
				foreach (var group in new[] { What.Warning, What.Renamed, What.Changed, What.Removed, What.Kept })
				{
					var items = f.Items.Where(i => i.What == group).ToList();
					if (items.Count == 0) continue;
					line("-- " + (group == What.Warning ? "check these" : group == What.Kept ? "kept, unchanged" : group == What.Removed ? "not used by NVGX (turned into comments)" :
						group == What.Changed ? "fixed" : "renamed") + " (" + items.Count + ")");
					foreach (var i in items) line("  " + i.Key + (group == What.Kept ? " = " : ": ") + i.Text);
				}
			}
			var skipped = run.Files.Where(f => f.Skipped != null && f.Error == null).ToList();
			if (skipped.Count > 0)
			{
				line("");
				line("==== skipped, not converted");
				foreach (var f in skipped) line("  " + f.Input + ": " + f.Skipped);
			}
			return sb.ToString();
		}
	}
}

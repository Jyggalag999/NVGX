// The window and the command line. All conversion is in Converter.cs.
//   NVGXPresetConverter.exe [file or folder]                      opens the window (and converts what was given)
//   NVGXPresetConverter.exe --cli <file or folder> [--out <dir>] [--reset-sandstorm]
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

[assembly: AssemblyTitle("NVGX Preset Converter")]
[assembly: AssemblyProduct("NVGX Preset Converter")]
[assembly: AssemblyDescription("Converts New Vegas Reloaded presets to NVGX")]
[assembly: AssemblyVersion("4.0.0.0")]
[assembly: AssemblyFileVersion("4.0.0.0")]

namespace PresetConvert
{
	static class Program
	{
		static string Resource(string name)
		{
			using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
			using (var reader = new StreamReader(stream, System.Text.Encoding.GetEncoding(28591)))
				return reader.ReadToEnd();
		}

		[STAThread]
		static int Main(string[] args)
		{
			var knowledge = new Knowledge(Resource("defaults.toml"), Resource("rules.tsv"));
			var options = new Options();
			var inputs = new List<string>();
			bool cli = false;
			for (int i = 0; i < args.Length; i++)
			{
				if (args[i] == "--cli") cli = true;
				else if (args[i] == "--reset-sandstorm") options.ResetSandstorm = true;
				else if (args[i] == "--out" && i + 1 < args.Length) options.Out = args[++i];
				else inputs.Add(args[i]);
			}
			if (cli)
			{
				if (inputs.Count != 1) return 2;
				var run = Converter.Run(knowledge, inputs[0], options);
				// the same step the window does next, so the tests cover it
				try { Converter.Suggest(Encoding.UTF8.GetString(Theme.Bytes("features.tsv")), new[] { run }); }
				catch (Exception) { return 3; }
				return run.Error != null || run.Failed.Any() ? 1 : 0;
			}
			Application.EnableVisualStyles();
			Application.SetCompatibleTextRenderingDefault(false);
			// anything unforeseen is said in plain words and the window stays open
			Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
			Application.ThreadException += (s, e) => MessageBox.Show("Something went wrong:\n\n" + e.Exception.Message +
				"\n\nAny file that was changed has its original beside it, marked .original.", "NVGX Preset Converter", MessageBoxButtons.OK, MessageBoxIcon.Warning);
			Application.Run(new Window(knowledge, options, inputs));
			return 0;
		}
	}

	class Window : Form
	{
		const int NewTab = 4, HelpTab = 5;

		readonly Knowledge Knows;
		readonly Options Settings;
		readonly WesternPlank Drop = new WesternPlank();
		readonly CheckBox ResetStorm = new WesternCheck();
		readonly WesternNotice Notice = new WesternNotice();
		readonly WesternList Errors = new WesternList(), Help = new WesternList(), News = new WesternList();
		readonly WesternList Changed = new WesternList(), Removed = new WesternList(), Warnings = new WesternList(), Files = new WesternList();
		readonly WesternTabs Tabs = new WesternTabs();
		readonly Panel Result = new Panel();
		readonly Label Where = new Label();
		readonly Button Open = new WesternButton(), Details = new WesternButton(), Guide = new WesternButton(), OpenReport = new WesternButton(), Suggestions = new WesternButton();
		RunResult Last;
		string Totals = "";

		public Window(Knowledge knows, Options settings, List<string> inputs)
		{
			Knows = knows;
			Settings = settings;
			Text = "NVGX Preset Converter";
			Font = Theme.Rye(9.5f);
			AutoScaleDimensions = new SizeF(96f, 96f);
			AutoScaleMode = AutoScaleMode.Dpi;
			ClientSize = new Size(940, 620);
			MinimumSize = new Size(760, 560);
			StartPosition = FormStartPosition.CenterScreen;
			Theme.Window(this);
			KeyPreview = true;

			var layout = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 5, Padding = new Padding(10) };
			layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
			foreach (var height in new[] { 130, 44 }) layout.RowStyles.Add(new RowStyle(SizeType.Absolute, height));
			layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
			layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
			layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 46));

			Drop.Title = "Drop a preset here";
			Drop.Text = "A preset file, folder, .zip or .7z. Your originals are always kept.";
			Drop.Dock = DockStyle.Fill;
			Drop.Font = Theme.Rye(9.5f);
			layout.Controls.Add(Drop, 0, 0);

			var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false, Margin = new Padding(0) };
			buttons.Controls.Add(Button(new WesternButton(), "Browse file...", (s, e) => BrowseFile()));
			buttons.Controls.Add(Button(new WesternButton(), "Browse folder...", (s, e) => BrowseFolder()));
			ResetStorm.Text = "Replace old sandstorm settings";
			ResetStorm.AutoSize = true;
			ResetStorm.Checked = settings.ResetSandstorm;
			ResetStorm.Margin = new Padding(16, 8, 3, 3);
			ResetStorm.CheckedChanged += (s, e) => { Settings.ResetSandstorm = ResetStorm.Checked; if (Last != null) Convert(Last.Input); };
			buttons.Controls.Add(ResetStorm);
			layout.Controls.Add(buttons, 0, 1);

			// the middle holds either the plain result, or (on request) the details and help
			var body = new Panel { Dock = DockStyle.Fill };
			Result.Dock = DockStyle.Fill;
			Notice.Dock = DockStyle.Fill;
			Notice.Height = 150;
			Errors.Dock = DockStyle.Fill;	// under the notice, only when something failed
			Errors.Visible = false;
			Result.Controls.Add(Errors);
			Result.Controls.Add(Notice);
			Tabs.Dock = DockStyle.Fill;
			Tabs.Visible = false;
			Tabs.Add("Renamed and fixed", Changed);
			Tabs.Add("Not used", Removed);
			Tabs.Add("Check these", Warnings);
			Tabs.Add("Files", Files);
			Tabs.Add("New in NVGX", News);
			Tabs.Add("Help", Help);
			News.Show("Convert a preset first. This page then lists NVGX features your preset does not use yet.");
			Help.Show(Encoding.UTF8.GetString(Theme.Bytes("help.txt")).TrimStart('\uFEFF'));
			foreach (var list in new[] { Changed, Removed, Warnings, Files })
				list.RowPicked += row => Where.Text = string.Join("  |  ", row);
			body.Controls.Add(Result);
			body.Controls.Add(Tabs);
			layout.Controls.Add(body, 0, 2);

			Where.AutoSize = true;
			Where.UseMnemonic = false;
			Where.Margin = new Padding(3, 6, 3, 3);
			layout.Controls.Add(Where, 0, 3);

			var bottom = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false, Margin = new Padding(0) };
			bottom.Controls.Add(Button(Open, "Open folder", (s, e) => Process.Start("explorer.exe", "\"" + Last.OutputRoot + "\"")));
			bottom.Controls.Add(Button(Details, "Show details", (s, e) => ShowDetails(!Tabs.Visible, BestTab())));
			bottom.Controls.Add(Button(Suggestions, "New in NVGX", (s, e) => ShowDetails(true, NewTab)));
			bottom.Controls.Add(Button(Guide, "Help", (s, e) => ShowDetails(true, HelpTab)));
			bottom.Controls.Add(Button(OpenReport, "Open full report", (s, e) => Process.Start("notepad.exe", "\"" + Last.ReportPath + "\"")));
			Open.Enabled = Details.Enabled = Suggestions.Enabled = false;
			OpenReport.Visible = false;
			layout.Controls.Add(bottom, 0, 4);
			Controls.Add(layout);

			Notice.Say("Ready when you are", "Drop a preset on this window, or use Browse.\nNew here? Press Help.", false);
			KeyDown += (s, e) => { if (e.KeyCode == Keys.F1) ShowDetails(true, HelpTab); };
			AcceptDrops(this);
			Resize += (s, e) => Wrap();
			Shown += (s, e) => { Wrap(); if (inputs.Count > 0) Convert(inputs[0]); };
		}

		void Wrap()
		{
			Where.MaximumSize = new Size(ClientSize.Width - 30, 0);
		}

		int BestTab()
		{
			return Last == null ? HelpTab : 3;
		}

		void ShowDetails(bool show, int tab)
		{
			Tabs.Visible = show;
			Result.Visible = !show;
			if (show) Tabs.SelectedIndex = tab;
			Details.Text = show ? "Back" : "Show details";
			Details.Enabled = show || Last != null;
			OpenReport.Visible = show && Last != null && Last.ReportPath != null;
			Where.Text = show ? Totals : "";
		}

		static Button Button(Button b, string text, EventHandler click)
		{
			b.Text = text;
			b.AutoSize = true;
			b.MinimumSize = new Size(120, 30);
			b.Click += click;
			return b;
		}

		void AcceptDrops(Control c)
		{
			c.AllowDrop = true;
			c.DragEnter += (s, e) => e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
			c.DragDrop += (s, e) =>
			{
				var files = e.Data.GetData(DataFormats.FileDrop) as string[];
				if (files != null && files.Length > 0) BeginInvoke((Action)(() => Convert(files)));
			};
			foreach (Control child in c.Controls) AcceptDrops(child);
		}

		void BrowseFile()
		{
			using (var d = new OpenFileDialog { Filter = "Presets, settings and mod archives|*.toml;*.ini;*.zip;*.7z;*.rar|All files|*.*" })
				if (d.ShowDialog(this) == DialogResult.OK) Convert(d.FileName);
		}

		void BrowseFolder()
		{
			var folder = FolderPicker.Pick(Handle, "Pick a preset folder (a whole preset mod is fine)");
			if (folder != null) Convert(folder);
		}

		// Several dropped items: each is converted next to itself; the lists show all of them.
		void Convert(params string[] inputs)
		{
			Cursor = Cursors.WaitCursor;
			ShowDetails(false, 0);
			Errors.Visible = false;
			Notice.Dock = DockStyle.Fill;
			Notice.Say("Converting...", "One moment.", false);
			var runs = inputs.Select(i => Converter.Run(Knows, i, Settings)).ToList();
			Cursor = Cursors.Default;
			Last = runs[runs.Count - 1];
			Show(runs);
		}

		// The path below whatever was dropped.
		static string Short(List<RunResult> runs, string path)
		{
			var run = runs.FirstOrDefault(r => r.Input != null && path.StartsWith(r.Input + "\\", StringComparison.OrdinalIgnoreCase));
			return run != null ? path.Substring(run.Input.Length + 1) : Path.GetFileName(path);
		}

		// Advice only: features the converted preset leaves off, with where to find them.
		void FillNews(List<RunResult> runs, bool any)
		{
			Suggestions.Enabled = any;
			if (!any) { News.Show("Nothing was converted, so there is nothing to suggest."); return; }
			List<string[]> found;
			try { found = Converter.Suggest(Encoding.UTF8.GetString(Theme.Bytes("features.tsv")), runs); }
			catch (Exception e) { News.Show("The suggestions could not be worked out: " + e.Message); return; }
			var text = new StringBuilder("Your preset does not switch these on. Try any you like in the NVGX menu (End, unless your preset changes the key).\n" +
				"Nothing here was added to your files.\n");
			foreach (var f in found)
				text.Append("\n").Append(f[0].ToUpperInvariant()).Append(f[3] == "0" ? "  (still being tested)" : "")
					.Append("\n    ").Append(f[5]).Append("\n    Menu: ").Append(f[4]).Append("\n");
			News.Show(found.Count > 0 ? text.ToString() : "Your preset already switches on everything this page would suggest.");
		}

		void Show(List<RunResult> runs)
		{
			var converted = runs.SelectMany(r => r.Converted).ToList();
			var failed = runs.SelectMany(r => r.Failed).ToList();
			var files = runs.SelectMany(r => r.Files).ToList();
			Func<FileResult, string> name = f =>
			{
				string path = Short(runs, f.Input), folder = Path.GetFileName(Path.GetDirectoryName(path));
				return string.IsNullOrEmpty(folder) ? path : Path.GetFileName(path) + "  (in " + folder + ")";
			};
			Func<What[], List<string[]>> rows = what => converted
				.SelectMany(f => f.Items.Where(i => what.Contains(i.What)).Select(i => new[] { name(f), i.Key, i.Text })).ToList();

			var changed = rows(new[] { What.Renamed, What.Changed });
			var removed = rows(new[] { What.Removed });
			var warnings = rows(new[] { What.Warning });
			warnings.InsertRange(0, failed.Select(f => new[] { name(f), "failed", f.Error }));
			warnings.InsertRange(0, runs.Where(r => r.Error != null && !r.Failed.Any()).Select(r => new[] { Path.GetFileName(r.Input), "failed", r.Error }));

			var columns = new[] { "File", "Setting", "What happened" };
			var widths = new[] { 25, 33, 42 };
			Changed.Fill(columns, widths, changed);
			Removed.Fill(columns, widths, removed);
			Warnings.Fill(columns, widths, warnings);
			// converted files first; the name leads because every path in a mod starts the same
			Files.Fill(new[] { "File", "Result", "Folder" }, new[] { 34, 28, 38 }, files.OrderBy(f => f.Output == null).Select(f =>
			{
				string path = Short(runs, f.Input);
				return new[]
				{
					Path.GetFileName(path), f.Output != null ? "converted: " + f.KeysIn + " settings" : f.Error != null ? "FAILED: " + f.Error : "skipped: " + f.Skipped,
					Path.GetDirectoryName(path)
				};
			}));
			Tabs.SetTitle(0, "Renamed and fixed (" + changed.Count + ")");
			Tabs.SetTitle(1, "Not used (" + removed.Count + ")");
			Tabs.SetTitle(2, "Check these (" + warnings.Count + ")");
			Tabs.SetTitle(3, "Files (" + files.Count + ")");
			Totals = converted.Count + " file(s), " + converted.Sum(f => f.KeysIn) + " settings: " +
				converted.Sum(f => f.Count(What.Kept)) + " kept, " + converted.Sum(f => f.Count(What.Renamed)) + " renamed, " +
				converted.Sum(f => f.Count(What.Changed)) + " fixed, " + converted.Sum(f => f.Count(What.Removed)) + " not used by NVGX. Click a row to read it all.";

			FillNews(runs, converted.Count > 0);

			// only real failures are shown up front
			var errors = failed.Select(f => Short(runs, f.Input) + ": " + f.Error).ToList();
			errors.AddRange(runs.Where(r => r.Error != null && !r.Failed.Any()).Select(r => Path.GetFileName(r.Input) + ": " + r.Error));
			string saved = (Last.InPlace ? "Folder: " : "Saved to: ") + Last.OutputRoot;
			string kept = !Last.InPlace ? " Your archive was not changed." :
				Last.Files.Any(f => f.Original != null) ? " The originals are beside them, marked .original." : " They were already up to date.";
			if (converted.Count == 0)
				Notice.Say("Nothing was converted", "Your files were not changed.", true);
			else if (errors.Count > 0)
				Notice.Say("Some files failed", converted.Count + " converted, " + errors.Count + " failed.\n" + saved, true);
			else
				Notice.Say("Successful", converted.Count + (converted.Count == 1 ? " file converted." : " files converted.") +
					kept + "\n\n" + saved +
					"\n\nPress New in NVGX to see what your preset could also use.", false);
			Errors.Show(string.Join("\n\n", errors));
			Errors.Visible = errors.Count > 0;
			Notice.Dock = errors.Count > 0 ? DockStyle.Top : DockStyle.Fill;
			Open.Enabled = converted.Count > 0;
			Details.Enabled = true;
		}
	}

	// Windows' own Explorer-style window in "pick a folder" mode: it has the address bar and a box to paste a path into,
	// which the old tree-only folder window of .NET Framework lacks.
	static class FolderPicker
	{
		[ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")]
		class OpenDialog { }

		// the whole table in order up to the last call used; the unused ones are only place holders
		[ComImport, Guid("42f85136-db7e-439c-85f1-e4075d135fc8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
		interface IFileDialog
		{
			[PreserveSig] int Show(IntPtr owner);
			void SetFileTypes();
			void SetFileTypeIndex();
			void GetFileTypeIndex();
			void Advise();
			void Unadvise();
			void SetOptions(uint options);
			void GetOptions(out uint options);
			void SetDefaultFolder();
			void SetFolder();
			void GetFolder();
			void GetCurrentSelection();
			void SetFileName();
			void GetFileName();
			void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string title);
			void SetOkButtonLabel();
			void SetFileNameLabel();
			void GetResult(out IShellItem item);
		}

		[ComImport, Guid("43826d1e-e718-42ee-bc55-a1e261c37bfe"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
		interface IShellItem
		{
			void BindToHandler();
			void GetParent();
			void GetDisplayName(uint form, [MarshalAs(UnmanagedType.LPWStr)] out string name);
		}

		const uint PickFolders = 0x20, FileSystemOnly = 0x40, FileSystemPath = 0x80058000;

		// null when cancelled
		public static string Pick(IntPtr owner, string title)
		{
			var dialog = (IFileDialog)new OpenDialog();
			try
			{
				uint options;
				dialog.GetOptions(out options);
				dialog.SetOptions(options | PickFolders | FileSystemOnly);
				dialog.SetTitle(title);
				if (dialog.Show(owner) != 0) return null;
				IShellItem item;
				dialog.GetResult(out item);
				string path;
				item.GetDisplayName(FileSystemPath, out path);
				return path;
			}
			finally { Marshal.ReleaseComObject(dialog); }
		}
	}
}

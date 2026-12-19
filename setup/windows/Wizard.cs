using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Forms = System.Windows.Forms;
using Path = System.IO.Path;

namespace KeroseneSetup
{
    sealed partial class Wizard
    {
        readonly Discovery discovery;
        Release source = new Release();
        List<Target> targets = new List<Target>();
        readonly List<Target> selected = new List<Target>();
        readonly List<Addon> plugins = new List<Addon>();
        Mode mode;
        bool? updates, autoAddons;
        bool accepted, fromManage;
        Plan plan;
        string[] notices;

        void Welcome()
        {
            Begin(1, null, null);
            Add(Text("Welcome to", 40, true), 0, 0);
            var title = Text("Kerosene Setup", 40, true);
            title.Foreground = Sunset();
            Add(title, 0, 12);
            Add(Text(
                    "Get the story mode menu ready for your favourite emulator. Choose one or more locations in a single pass.",
                    16, false, Muted),
                0, 22);
            Card("＋", "Install Kerosene", "Include ViceHook, controller support and optional addons.",
                 () => Start(Mode.Install));
            Card("◇", "Install addons only", "Add plugins to Kerosene without replacing the menu.",
                 () => Start(Mode.Addons));
            Card("↻", "Manage installations", "Check for updates, repair or uninstall an existing copy.",
                 Manage);
            Add(Text(Count() + "  ·  Replaced files are backed up.", 13, false, Muted), 8);
            Next("Next   →", () => Start(Mode.Install));
        }

        string Count()
        {
            return targets.Count + (targets.Count == 1 ? " location found" : " locations found") + "  ·  " +
                   targets.Count(t => t.Installed) + " installed";
        }

        void Manage()
        {
            Begin(1, "Manage Kerosene", Count() + ". Setup has v" + source.Tag + " available.");
            Card("↓", "Update Kerosene", "Install the selected release over older copies.",
                 () => Start(Mode.Update, true));
            Card("✧", "Repair installation", "Verify files and restore missing components.",
                 () => Start(Mode.Repair, true));
            Card("◇", "Install addons only", "Keep the installed version and its settings.",
                 () => Start(Mode.Addons, true));
            Card("＋", "Add another emulator", "Choose another location to set up.",
                 () => Start(Mode.Install, true));
            Card("−", "Uninstall Kerosene", "Keep personal data, addons and shared loaders.",
                 () => Start(Mode.Remove, true));
            foreach (var t in targets.Where(t => t.Installed))
                Add(Text(t.Name + "  ·  " + t.Version + "\n" + t.Mods, 13, false, Muted));
            Next("Check for updates", async () => await CheckUpdate(), Welcome);
        }

        async Task CheckUpdate()
        {
            Working("Checking for updates",
                    "Checking ACDevkit/Kerosene releases on GitHub. No files will be changed.");
            try
            {
                var latest = await Task.Run(() => Release.Latest());
                source = latest;
                Manage();
                bool can = targets.Any(t => t.Installed && Release.Valid(t.Version) &&
                                            Release.Compare(t.Version, source.Tag) < 0);
                MessageBox.Show(this,
                                "Latest available package   v" + source.Tag + "\n\n" +
                                    (can ? "Choose Update Kerosene to review the older copies."
                                         : "No older, recognised versions were detected."),
                                Title);
            }
            catch (Exception e)
            {
                Manage();
                Error(e);
            }
            finally
            {
                busy = false;
            }
        }

        void Start(Mode choice, bool manage = false)
        {
            mode = choice;
            fromManage = manage;
            selected.Clear();
            plugins.Clear();
            accepted = false;
            if (targets.Count == 1 && mode != Mode.Remove &&
                (mode == Mode.Install ? !targets[0].Installed : targets[0].Installed))
                selected.Add(targets[0]);
            if (mode == Mode.Remove || mode == Mode.Addons)
                Locations();
            else
                Terms();
        }

        void Return()
        {
            if (fromManage)
                Manage();
            else
                Welcome();
        }
        void Terms()
        {
            Begin(2, "Licence & notices",
                  "For offline story mode. Read the included licences before continuing.");
            if (notices == null)
            {
                using (var zip = new ZipArchive(new MemoryStream(Release.Resource("larp.zip")),
                                                ZipArchiveMode.Read)) notices =
                    new[] { "Kerosene-LICENSE.txt", "ViceHook-LICENSE.txt", "THIRD-PARTY.txt",
                            "SDL3-LICENSE.txt", "ViceHook-NOTICE.md" }
                        .Select(name =>
                                {
                                    using (var r = new StreamReader(
                                               zip.GetEntry("licenses/" + name).Open())) return r.ReadToEnd();
                                })
                        .ToArray();
            }
            var doc = new TextBox { IsReadOnly = true,
                                    TextWrapping = TextWrapping.Wrap,
                                    VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                                    Background = Paint("#100D18"),
                                    Foreground = Paint("#DFDBED"),
                                    BorderBrush = Paint("#383244"),
                                    Padding = new Thickness(12),
                                    Text = notices[0],
                                    FontSize = 13,
                                    Height = Math.Min(244, Height * 0.35) };
            var tabs = new WrapPanel();
            int i = 0;
            foreach (var s in new[] { "Kerosene", "ViceHook", "Third parties", "SDL3", "Notice" })
            {
                int n = i++;
                var b = ButtonFor(s, () =>
                                     {
                                         doc.Text = notices[n];
                                         doc.ScrollToHome();
                                     });
                b.FontSize = 12;
                b.Padding = new Thickness(9, 6, 9, 6);
                tabs.Children.Add(b);
            }
            Add(tabs);
            Add(doc);
            Choice("I accept the licences and understand this is for story mode only.", accepted,
                   v =>
                   {
                       accepted = v == true;
                       primary.IsEnabled = accepted;
                   });
            Next("Next   →", Locations, Return);
            primary.IsEnabled = accepted;
        }

        string Browse(string title)
        {
            using (var f =
                       new Forms.FolderBrowserDialog { Description = title,
                                                       ShowNewFolderButton = false }) return f.ShowDialog() ==
                    Forms.DialogResult.OK
                ? f.SelectedPath
                : null;
        }
        void AddTarget(string folder)
        {
            if (folder == null)
                return;
            var t = discovery.Identify(folder.Trim().Trim('"'));
            Files.Require(
                t != null,
                "No supported emulator here. Choose the folder containing your emulator or its launcher.");
            Files.Require(mode == Mode.Install || t.Installed,
                          "Kerosene.asi is missing. Install Kerosene here first.");
            var match = targets.FirstOrDefault(x => Files.CI.Equals(x.Mods, t.Mods));
            if (match != null)
            {
                selected.Remove(match);
                targets.Remove(match);
            }
            targets.Insert(0, t);
            selected.Add(t);
            Locations();
        }
        async Task Scan(bool repeat)
        {
            Working("Looking for emulators",
                    "Checking saved launcher locations and common folders on this PC.");
            try
            {
                targets = await Task.Run(() => discovery.Find());
                selected.Clear();
                if (repeat)
                    Locations();
                else
                    Welcome();
            }
            catch (Exception e)
            {
                Welcome();
                Error(e);
            }
            finally
            {
                busy = false;
            }
        }
        void Locations()
        {
            string t = mode == Mode.Addons   ? "Install addons only"
                       : mode == Mode.Remove ? "Choose copies to remove"
                       : mode == Mode.Update ? "Choose copies to update"
                       : mode == Mode.Repair ? "Choose copies to repair"
                                             : "Choose emulators";
            Begin(
                3, t,
                mode == Mode.Addons
                    ? "Select one or more existing installations. Setup won’t change Kerosene or ViceHook."
                    : "Close your game. Select the locations you want to change. You’ll review every destination before Setup writes files.");
            var available = targets.Where(x => mode == Mode.Install || x.Installed).ToList();
            foreach (var item in available)
            {
                Choice(item.Name + "   ·   " + (item.Installed ? "Kerosene " + item.Version : "New install"),
                       selected.Contains(item),
                       value =>
                       {
                           if (value == true)
                               selected.Add(item);
                           else
                               selected.Remove(item);
                           primary.IsEnabled = selected.Count > 0;
                       });
                Add(Text(item.Mods, 13, false, Muted), 0, 10);
            }
            if (available.Count == 0)
                Note(mode == Mode.Install
                         ? "No matches yet. Browse to a supported emulator folder."
                         : "No installed copy found. Choose the emulator folder or install Kerosene first.",
                     Gold);
            var line = Bar();
            line.Children.Add(ButtonFor("Browse…", () => AddTarget(Browse("Choose an emulator folder"))));
            line.Children.Add(ButtonFor("Search again", async () => await Scan(true), false, true));
            Add(line, 5);
            var manual = new TextBox { Background = Paint("#100D18"),
                                       Foreground = Paint(Ink),
                                       BorderBrush = Paint("#40394E"),
                                       Padding = new Thickness(7),
                                       VerticalContentAlignment = VerticalAlignment.Center,
                                       ToolTip = "Paste a local emulator path" };
            var g = Columns(115);
            Put(g, ButtonFor("Use path", () => AddTarget(manual.Text)));
            Put(g, manual, 1);
            Add(g);
            Add(Text("You can also paste a folder or executable path above.", 13, false, Muted));
            Next(mode == Mode.Remove ? "Review   →" : "Next   →",
                 () =>
                 {
                     if (mode == Mode.Remove)
                     {
                         Review();
                         return;
                     }
                     updates = autoAddons = null;
                     if (mode != Mode.Addons)
                     {
                         updates = Common(false);
                         autoAddons = Common(true);
                     }
                     Options();
                 },
                 () =>
                 {
                     if (mode == Mode.Remove || mode == Mode.Addons)
                         Return();
                     else
                         Terms();
                 });
            primary.IsEnabled = selected.Count > 0;
        }

        bool? Common(bool addon)
        {
            var flags = selected.Select(t => Plan.CheckEnabled(t, addon)).Distinct().ToList();
            return flags.Count == 1 ? (bool ?) flags[0]: null;
        }

        static IEnumerable<string> Nearby()
        {
            string dir = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Addons");
            if (!Directory.Exists(dir))
                return new string[0];
            Files.NoLinks(dir);
            return Directory.EnumerateFileSystemEntries(dir)
                .Where(s => Directory.Exists(s) || Files.CI.Equals(Path.GetExtension(s), ".asi"))
                .Take(17)
                .ToArray();
        }
        void Import(IEnumerable<string> folders)
        {
            var next = new List<Addon>(plugins);
            foreach (var folder in folders)
            {
                if (folder == null || next.Any(p => Files.CI.Equals(p.Source, folder)))
                    continue;
                next.Add(Addon.Open(folder));
                Addon.Validate(next);
            }
            plugins.Clear();
            plugins.AddRange(next);
            Options();
        }

        void Options()
        {
            Begin(
                3, mode == Mode.Addons ? "Choose your addons" : "Addons & updates",
                (mode == Mode.Addons ? "" : "Addons are optional. ") +
                    "Drop extracted folders below or put them in an Addons folder beside Setup and choose Find nearby.");
            var zone = new Border { Background = Paint("#211C2E"),      BorderBrush = Paint("#534461"),
                                    BorderThickness = new Thickness(1), CornerRadius = new CornerRadius(10),
                                    Padding = new Thickness(12),        AllowDrop = true };
            var group = new StackPanel();
            group.Children.Add(Text("＋   Drop extracted folders or .asi files here", 15, true));
            var row = new WrapPanel { Margin = new Thickness(0, 8, 0, 0) };
            row.Children.Add(
                ButtonFor("Add folder…", () => Import(new[] { Browse("Choose one extracted addon") })));
            row.Children.Add(ButtonFor("Add files…", () =>
                                                     {
                                                         var picker = new Microsoft.Win32.OpenFileDialog {
                                                             Multiselect = true,
                                                             Filter = "Windows plugins|*.asi"
                                                         };
                                                         if (picker.ShowDialog(this) == true)
                                                             Import(picker.FileNames);
                                                     }));
            row.Children.Add(
                ButtonFor("Find nearby",
                          () =>
                          {
                              var paths = Nearby().ToList();
                              Files.Require(paths.Count > 0,
                                            "Put extracted addon folders inside\n" +
                                                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Addons"));
                              Import(paths);
                          }));
            group.Children.Add(row);
            zone.Child = group;
            zone.Drop += (s, e) =>
            {
                try
                {
                    if (e.Data.GetDataPresent(DataFormats.FileDrop))
                        Import((string[])e.Data.GetData(DataFormats.FileDrop));
                }
                catch (Exception ex)
                {
                    Error(ex);
                }
            };
            Add(zone);
            foreach (var plugin in plugins)
            {
                var line = Columns(100);
                Put(line, ButtonFor("Remove",
                                    () =>
                                    {
                                        plugins.Remove(plugin);
                                        Options();
                                    },
                                    false, true));
                Put(line,
                    Text(plugin.Name + "   ·   " + plugin.Data.Count + " file(s)\n" + plugin.Source, 13, false,
                         Muted),
                    1);
                Add(line);
            }
            if (mode != Mode.Addons)
            {
                Choice("Keep Kerosene up to date", updates, v => updates = v, !updates.HasValue);
                Add(Text("Check automatically in game. You choose when to install a new release in Setup.", 13,
                         false, Muted));
                Choice("Automatic updates for Workshop addons", autoAddons, v => autoAddons = v,
                       !autoAddons.HasValue);
                Add(Text(
                    "When Workshop is enabled it can install addon updates at startup. Local-only plugins are excluded.",
                    13, false, Muted));
                if (!updates.HasValue || !autoAddons.HasValue)
                    Add(Text("A dash keeps each installation’s current preference.", 13, false, Gold));
            }
            else
                Add(Text("Only the selected addon files will be added. Existing addon settings stay in place.",
                         14, false, Muted));
            Next("Review   →", Review, Locations);
            primary.IsEnabled = mode != Mode.Addons || plugins.Count != 0;
        }

        void Working(string headline, string message)
        {
            busy = true;
            Begin(4, headline, message);
            Add(new ProgressBar { IsIndeterminate = true, Height = 7, Foreground = Paint(Coral),
                                  Background = Paint("#342A46") },
                16);
        }
        void Stop()
        {
            if (cancellation != null)
                cancellation.Cancel();
        }
        void Revise()
        {
            if (mode == Mode.Remove)
                Locations();
            else
                Options();
        }

        async void Review()
        {
            Working("Preparing your review",
                    "Checking the selected files and package checksums. Nothing will be installed yet.");
            try
            {
                plan = await Task.Run(
                    () => new Plan(discovery.Home, source, mode, selected, plugins, updates, autoAddons));
                Summary();
            }
            catch (Exception e)
            {
                Revise();
                Error(e);
            }
            finally
            {
                busy = false;
            }
        }

        static string Flag(bool? f)
        {
            return f == null ? "unchanged" : f.Value ? "on" : "off";
        }
        void Summary()
        {
            var batch = plan.Batch;
            string verb = mode == Mode.Remove   ? "Uninstall"
                          : mode == Mode.Addons ? "Install addons"
                                                : mode.ToString();
            Begin(4, "Ready to " + verb.ToLowerInvariant(),
                  batch.Changes.Count + (batch.Changes.Count == 1 ? " file change." : " file changes.") +
                      " Setup backs up every file it replaces or removes.");
            foreach (var t in plan.Targets)
            {
                Add(Text(t.Name + "   ·   " +
                             (mode == Mode.Addons   ? "Keep " + t.Version
                              : mode == Mode.Remove ? "Remove " + t.Version
                                                    : (t.Installed ? t.Version + " → " : "") + "v" +
                                                          source.Tag + " with ViceHook"),
                         15, true));
                Add(Text(t.Mods + (t.Loader == null || mode == Mode.Addons ? "" : "\n" + t.Loader), 13, false,
                         Muted));
            }
            if (mode != Mode.Remove && mode != Mode.Addons)
                Add(Text("Update checks " + Flag(updates) + "   ·   Automatic Workshop addon updates " +
                             Flag(autoAddons),
                         13, false, Muted));
            var details = new List<string>();
            foreach (var plugin in plugins)
            {
                Add(Text("＋  " + plugin.Name + "   ·   " + plugin.Data.Count + " file(s)", 14, true, Mint));
                details.Add(plugin.Source + "\nSHA-256  " + plugin.Digest + "\n");
            }
            foreach (string s in batch.Notes.Distinct())
                Note(s);
            foreach (string s in batch.Warnings.Distinct())
                Note(s, Gold);
            details.AddRange(batch.Changes.Select(c => (c.After == null    ? "Remove   "
                                                        : c.Before == null ? "Add   "
                                                                           : "Replace   ") +
                                                       c.Path));
            var list = new TextBox { Text = String.Join("\r\n", details),
                                     TextWrapping = TextWrapping.Wrap,
                                     Height = 162,
                                     IsReadOnly = true,
                                     VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                                     Background = Paint("#100D18"),
                                     Foreground = Paint(Muted),
                                     BorderBrush = Paint("#413A50"),
                                     Padding = new Thickness(7),
                                     FontSize = 12 };
            Add(new Expander { Header = Text("File list and addon fingerprints", 14, true), Content = list,
                               Foreground = Paint(Ink) },
                4);
            bool trust = plugins.Count == 0, agree = batch.Warnings.Count == 0, remove = mode != Mode.Remove;
            Action allow = () => primary.IsEnabled = trust && agree && remove;
            if (!trust)
                Choice("I trust these addons. Native plugins can run code as my Windows account.", false,
                       v =>
                       {
                           trust = v == true;
                           allow();
                       });
            if (!agree)
                Choice("I approve the replacements listed in the warnings.", false,
                       v =>
                       {
                           agree = v == true;
                           allow();
                       });
            if (!remove)
                Choice("Remove Kerosene from the selected locations and keep my personal files.", false,
                       v =>
                       {
                           remove = v == true;
                           allow();
                       });
            Next(batch.Changes.Count == 0 ? "Finish" : verb, Commit, Revise);
            allow();
        }

        async void Commit()
        {
            if (busy)
                return;
            busy = true;
            Begin(4, "Applying changes",
                  "Please keep the game closed. Cancelling will restore the previous files.");
            var progress =
                new ProgressBar { Height = 8, Foreground = Paint(Coral), Background = Paint("#342A46") };
            Add(progress, 20);
            var status = Text("Preparing backups", 14, false, Muted);
            Add(status);
            cancellation = new CancellationTokenSource();
            buttons.Children.Add(ButtonFor("Cancel & roll back", Stop));
            try
            {
                await Task.Run(() =>
                               {
                                   foreach (var t in plan.Targets)
                                       t.CheckClosed();
                                   plan.Batch.Commit((p, m) => Dispatcher.Invoke(
                                                         new Action(() =>
                                                                    {
                                                                        progress.Value = p;
                                                                        status.Text = p + "%   ·   " + m;
                                                                    })),
                                                     cancellation.Token);
                               });
            }
            catch (Exception e)
            {
                Revise();
                Error(e);
                return;
            }
            finally
            {
                busy = false;
                cancellation.Dispose();
                cancellation = null;
            }
            Begin(5,
                  mode == Mode.Remove   ? "Kerosene removed"
                  : mode == Mode.Addons ? "Addons installed"
                                        : "You’re good to go!",
                  plan.Batch.Changes.Count == 0 ? "Your files already matched."
                                                : plan.Batch.Changes.Count + " file changes verified.");
            foreach (var t in plan.Targets)
            {
                Add(Text("✓   " + t.Name + (mode == Mode.Remove ? "" : "    ·    " + t.Key), 17, true, Mint));
                Add(Text(t.Mods, 13, false, Muted));
            }
            if (mode != Mode.Remove)
                Note(
                    "Launch the game as usual. In story mode use the default key above or RB + D-pad Left on Xbox and R1 + Left on PlayStation.");
            else
                Note("Your personal settings and addons were kept.");
            foreach (string note in plan.Batch.Notes.Distinct())
                Note(note);
            if (plan.Batch.Changes.Count != 0)
                Add(Text("Backup index and report\n" + plan.Batch.Backup + @"\files.txt", 13, false, Muted));
            buttons.Children.Add(ButtonFor("Manage installations", async () =>
                                                                   {
                                                                       await Scan(false);
                                                                       Manage();
                                                                   }));
            buttons.Children.Add(ButtonFor("Finish   ✓", Close, true));
        }
    }
}

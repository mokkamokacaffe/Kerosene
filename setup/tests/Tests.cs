using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace KeroseneSetup
{
    // Exercise the same pages without opening a window, scanning the PC or loading a plugin.
    sealed partial class Wizard
    {
        void Proceed()
        {
            if (primary == null || !primary.IsEnabled)
                throw new Exception("Expected an enabled forward button.");
            primary.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            var timeout = DateTime.UtcNow.AddSeconds(60);
            while (busy && DateTime.UtcNow < timeout)
            {
                var frame = new DispatcherFrame();
                Dispatcher.BeginInvoke(DispatcherPriority.Background, new Action(() => frame.Continue = false));
                Dispatcher.PushFrame(frame);
                Thread.Sleep(5);
            }
            if (busy)
                throw new TimeoutException("Desktop wizard did not finish.");
        }
        void Accept()
        {
            var check = page.Children.OfType<CheckBox>().Single();
            check.IsChecked = true;
            check.RaiseEvent(new RoutedEventArgs(CheckBox.ClickEvent));
        }
        internal void CheckNavigation(string folder)
        {
            Welcome();
            Proceed();
            Tests.Is(!primary.IsEnabled && steps.Children.OfType<TextBlock>().Single().Text.Contains("1  OF  5"),
                     "fresh install starts at the licence gate");
            Accept();
            Proceed();
            Tests.Is(!primary.IsEnabled, "an empty scan cannot continue");
            AddTarget(folder);
            AddTarget(folder);
            Tests.Is(targets.Count == 1 && selected.Count == 1, "duplicate folder choices select one copy");
            var original = selected.Single();
            RefreshTargets(IncludeManualFolders(new List<Target>()), true);
            Tests.Is(selected.Single() != original && selected.Single().Mods == original.Mods,
                     "a new scan revalidates a manually selected folder");
            RefreshTargets(IncludeManualFolders(new List<Target> { original }), true);
            Tests.Is(targets.Count == 1 && selected.Single() == original, "automatic and manual matches combine");
            Proceed();
            foreach (var box in page.Children.OfType<CheckBox>())
            {
                box.IsChecked = !box.IsChecked;
                box.RaiseEvent(new RoutedEventArgs(CheckBox.ClickEvent));
            }
            Tests.Is(updates == false && autoAddons == true, "the two update choices are independent");
            goBack.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            RefreshTargets(IncludeManualFolders(new List<Target>()), true);
            Proceed();
            Tests.Is(updates == false && autoAddons == true, "Back and search retain edited update choices");
            Directory.CreateDirectory(Path.GetDirectoryName(original.Settings));
            File.WriteAllText(original.Settings, "update_check=1\r\nworkshop_auto_addons=0\r\n");
            RefreshTargets(IncludeManualFolders(new List<Target>()), true);
            Proceed();
            Tests.Is(updates == true && autoAddons == false,
                     "rescan reloads update choices when settings changed outside Setup");
            RefreshTargets(new List<Target>(), true);
            Tests.Is(!primary.IsEnabled && selected.Count == 0, "a missing installation loses its selection");
            targets.Add(original);
            original.Version = source.Tag;
            Start(Mode.Update, true);
            Accept();
            Proceed();
            Tests.Is(!primary.IsEnabled && selected.Count == 0, "current copy excluded from Update");
            original.Version = "0.1.0";
            Tests.Is(Unavailable(original) == null, "Update offers an older copy");
            Start(Mode.Repair, true);
            Tests.Is(Unavailable(original) != null, "Repair explains an older copy");
            original.Version = source.Tag;
            Tests.Is(Unavailable(original) == null, "Repair offers a matching copy");
            Start(Mode.Install, true);
            Tests.Is(Unavailable(original) != null, "add another emulator skips installed copies");
            Start(Mode.Addons);
            Tests.Is(steps.Children.OfType<TextBlock>().Single().Text.Contains("1  OF  4"),
                     "addon flow starts at step one of four");
            Start(Mode.Remove);
            Tests.Is(!primary.IsEnabled && steps.Children.OfType<TextBlock>().Single().Text.Contains("1  OF  3"),
                     "uninstall has three steps and never preselects a copy");
            busy = true;
            Stop();
            Tests.Is(closeWhenIdle && buttons.Children.OfType<TextBlock>().Any(),
                     "close during a scan is acknowledged and deferred");
            busy = false;
            closeWhenIdle = false;
        }
        internal void CheckFlow(Target item, Addon plugin)
        {
            targets.Add(item);
            Welcome();
            Proceed();
            Accept();
            Proceed();
            Proceed();
            Import(new[] { plugin.Source });
            Proceed();
            Tests.Is(!primary.IsEnabled && !File.Exists(item.Asi), "native install waits for approval");
            Accept();
            Proceed();
            item.Refresh();
            Tests.Is(item.Installed && File.Exists(Path.Combine(item.Mods, plugin.Name + ".asi")),
                     "native wizard installs the selected addon with Kerosene");
            string original = Files.Digest(item.Asi);
            Start(Mode.Addons);
            Proceed();
            Tests.Is(!primary.IsEnabled, "native wizard blocks empty addon-only batch");
            var extra = Addon.Open(Tests.Plugin(@"another\Weather.asi"));
            Import(new[] { extra.Source });
            Proceed();
            Accept();
            Proceed();
            Tests.Is(Files.Digest(item.Asi) == original && File.Exists(Path.Combine(item.Mods, "Weather.asi")),
                     "native addon-only wizard preserves Kerosene");
        }
        void Snapshot(string file)
        {
            var root = (FrameworkElement)Content;
            root.Measure(new Size(970, 670));
            root.Arrange(new Rect(0, 0, 970, 670));
            root.UpdateLayout();
            var bmp = new RenderTargetBitmap(970, 670, 96, 96, PixelFormats.Pbgra32);
            bmp.Render(root);
            var enc = new PngBitmapEncoder();
            enc.Frames.Add(BitmapFrame.Create(bmp));
            using (var f = File.Create(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,
                                                    "desktop-" + file + ".png"))) enc.Save(f);
        }
        internal void CheckViews(Target item, Addon plugin)
        {
            targets.Add(item);
            Welcome();
            Snapshot("welcome");
            Start(Mode.Install);
            Tests.Is(!primary.IsEnabled && notices.All(t => t.Length > 100), "licences and gate");
            Snapshot("notices");
            accepted = true;
            selected.Clear();
            selected.Add(item);
            Locations();
            Snapshot("locations");
            updates = true;
            autoAddons = false;
            Import(new[] { plugin.Source });
            Snapshot("options");
            plan = new Plan(discovery.Home, source, mode, selected, plugins, updates, autoAddons);
            Summary();
            Tests.Is(!primary.IsEnabled, "review requires trust");
            Snapshot("review");
            Manage();
            Snapshot("manage");
            Start(Mode.Addons);
            Options();
            Tests.Is(!primary.IsEnabled, "addon only requires at least one addon");
            Start(Mode.Remove);
            Tests.Is(!primary.IsEnabled, "removal requires a selection");
        }
    }

    static class Tests
    {
        static int passed;
        static readonly List<Addon> none = new List<Addon>();
        static string dist = AppDomain.CurrentDomain.BaseDirectory;
        static string root = Path.Combine(dist, "fixture-" + Guid.NewGuid().ToString("N"));
        static string FileAt(string path, string value = "")
        {
            string p = Files.Under(root, path);
            Directory.CreateDirectory(Path.GetDirectoryName(p));
            File.WriteAllText(p, value, Files.Utf8);
            return p;
        }
        public static void Is(bool ok, string name)
        {
            if (!ok)
                throw new Exception("Failed: " + name);
            Console.WriteLine("PASS   " + name);
            passed++;
        }
        static void Block(Action test, string name)
        {
            try
            {
                test();
            }
            catch (InvalidDataException)
            {
                Is(true, name);
                return;
            }
            throw new Exception("Expected refusal: " + name);
        }
        static void Apply(Plan p)
        {
            p.Batch.Commit((n, s) =>
                           {},
                           CancellationToken.None);
            foreach (var t in p.Targets)
                t.Refresh();
        }
        internal static string Plugin(string path)
        {
            byte[] pe = new byte[128];
            pe[0] = 77;
            pe[1] = 90;
            pe[60] = 64;
            pe[64] = 80;
            pe[65] = 69;
            pe[68] = 0x64;
            pe[69] = 0x86;
            pe[87] = 32;
            string name = FileAt(path);
            File.WriteAllBytes(name, pe);
            return name;
        }
        static void Run()
        {
            var d = new Discovery(Path.Combine(root, "Local"));
            var release = new Release();
            var larp = release.Payload("larp");
            var vd = release.Payload("victory-darner");
            Is(larp.Loader != null && larp.Data.Count > 100 && vd.Data.Count > 100 && vd.Loader == null,
               "verified embedded release packages");
            Is(Release.Compare("0.14.0-alpha", "0.13.9") > 0 && Release.Compare("0.14.0", "0.14.0-alpha") > 0 &&
                   Release.Compare("0.14.0-alpha9", "0.14.0-alpha10") < 0,
               "release order");
            string exe = FileAt(@"LARP\bin\larp-setup-fixture.exe");
            string vok = FileAt(@"Vodka\vodka.exe");
            var a = d.Identify(exe);
            var b = d.Identify(vok);
            // Avoid interacting with a real emulator process if one is running.
            b.Exe = FileAt(@"Vodka\fixture-only.exe");
            Is(a.Name == "LARP" && a.Loader.EndsWith(@"bin\xinput1_4.dll") && !a.Installed, "LARP layout");
            Is(b.Name == "VODKA" && b.Loader == Path.Combine(b.Root, "xinput1_4.dll"), "VODKA layout");
            Is(d.Identify(FileAt(@"Nerr\runtime\bin\larp.exe")).Key == "F5", "Nerr controls");
            Is(d.Identify(FileAt(@"shadder\engine\shadder-foo-engine.exe")).Loader == null, "SHADDER loader");
            Is(d.Identify(FileAt(@"v\victory.exe")).Family == "victory-darner", "second package selection");
            Is(d.Identify(FileAt(@"game\unrelated.exe")) == null, "reject arbitrary folder");
            Block(() => Files.Under(root, @"a\..\Kerosene.asi"), "parent traversal");
            Block(() => Files.Under(root, @"C:\unrelated"), "absolute destination");
            Block(() => Files.Under(root, @"a.txt:stream"), "alternate stream");
            Block(() => Addon.Open(Plugin(@"bad\ViceHook.asi")), "reserved plugin");
            Block(() => Addon.Open(FileAt(@"bad\test.asi", "wrong")), "invalid plugin");
            var one = Addon.Open(Plugin(@"first\Rain.asi"));
            Plugin(@"wrapped\clouds-1\mods\Clouds.asi");
            FileAt(@"wrapped\clouds-1\mods\Kerosene\addons\clouds\values.ini", "default");
            FileAt(@"wrapped\clouds-1\mods\README.md", "readme");
            var two = Addon.Open(Path.Combine(root, "wrapped"));
            Is(two.Data.Count == 2, "wrapped Workshop addon with data");
            Block(() => Addon.Validate(new[] { two, two }), "duplicate destinations");
            Plugin(@"denied\Plugin.asi");
            FileAt(@"denied\Kerosene\settings.ini", "bad");
            Block(() => Addon.Open(Path.Combine(root, "denied")), "prevent addon settings overwrite");
            Plugin(@"scripts\Unsafe.asi");
            FileAt(@"scripts\setup.bat");
            Block(() => Addon.Open(Path.Combine(root, "scripts")), "reject installer scripts");
            var targets = new[] { a, b };
            Block(() => new Plan(d.Home, release, Mode.Addons, targets, new List<Addon> { one }, true),
                  "addon only requires existing Kerosene");
            FileAt(@"LARP\mods\Kerosene\settings.ini", "language=fr-FR\r\nupdate_check=1\r\nnew_tags=0\r\n");
            string save = FileAt(@"LARP\mods\Kerosene\places.ini", "mine");
            string external = FileAt(@"Vodka\xinput1_4.dll", "previous");
            string originalData = FileAt(@"LARP\mods\Kerosene\addons\clouds\values.ini", "keep");
            var p = new Plan(d.Home, release, Mode.Install, targets, new List<Addon> { two }, false, true);
            Is(p.Batch.Warnings.Count == 1 && !File.Exists(a.Asi) && !Directory.Exists(d.Home),
               "loader conflict flagged without writes");
            var w = new Wizard(d, true);
            w.CheckViews(a, one);
            w.Close();
            Apply(p);
            Is(targets.All(t => t.Version == release.Tag && File.Exists(t.Hook) && File.Exists(t.Loader)),
               "batch install and version readback");
            Is(targets.All(t => Files.Digest(t.Asi) == Files.Hash(larp.Data["Kerosene.asi"])),
               "official ASI hash");
            Is(targets.All(t => !Plan.CheckEnabled(t) && Plan.CheckEnabled(t, true)) &&
                   Files.Text(a.Settings).Contains("language=fr-FR"),
               "update preferences and personal settings");
            Is(Files.Text(originalData) == "keep" && File.Exists(Path.Combine(b.Mods, "Clouds.asi")),
               "bundle addons while preserving existing data");
            Is(File.Exists(Path.Combine(p.Batch.Backup, "files.txt")), "backup index");
            var backup = Directory.GetFiles(p.Batch.Backup, "*.bak").Any(s => Files.Text(s) == "previous");
            Is(backup, "backup of existing loader");
            var single = new[] { a };
            var extra = new Plan(d.Home, release, Mode.Addons, single, new List<Addon> { one }, true, false);
            Is(extra.Batch.Changes.Count == 1 && extra.Batch.Changes[0].Path.EndsWith("Rain.asi"),
               "addon only changes plugins exclusively");
            Apply(extra);
            Is(!Plan.CheckEnabled(a) && Plan.CheckEnabled(a, true), "addon only preserves in-game choices");
            var repeat = new Plan(d.Home, release, Mode.Addons, single, new List<Addon> { one }, null);
            Is(repeat.Batch.Changes.Count == 0, "matching files left untouched");
            File.Delete(a.Hook);
            Apply(new Plan(d.Home, release, Mode.Repair, single, none, true, false));
            Is(File.Exists(a.Hook) && Plan.CheckEnabled(a) && !Plan.CheckEnabled(a, true),
               "repair missing dependency and change preferences");
            Block(() => new Plan(d.Home, release, Mode.Update, single, none, null), "skip current version");
            File.WriteAllText(a.Asi, "KEROSENE-VERSION:9.0.0:");
            a.Refresh();
            Block(() => new Plan(d.Home, release, Mode.Install, single, none, null), "prevent downgrades");
            File.WriteAllText(a.Asi, "KEROSENE-VERSION:0.14.0-alpha:custom");
            a.Refresh();
            Is(new Plan(d.Home, release, Mode.Install, single, none, null).Batch.Warnings.Count > 0,
               "custom build warning");
            Block(() => new Plan(d.Home, release, Mode.Remove, single, none, null),
                  "do not uninstall custom build");
            File.WriteAllText(a.Asi, "KEROSENE-VERSION:0.13.1-alpha:");
            Apply(new Plan(d.Home, release, Mode.Update, single, none, null));
            Is(a.Version == release.Tag && Files.Text(save) == "mine", "upgrade keeps personal files");
            Apply(new Plan(d.Home, release, Mode.Remove, single, none, null));
            Is(!a.Installed && File.Exists(a.Hook) && File.Exists(a.Loader) && File.Exists(save) &&
                   File.Exists(Path.Combine(a.Mods, "Clouds.asi")),
               "shared uninstall preserves addons and loaders");
            File.Delete(Path.Combine(b.Mods, "Clouds.asi"));
            Apply(new Plan(d.Home, release, Mode.Remove, new[] { b }, none, null));
            Is(!b.Installed && Files.Text(external) == "previous" && !File.Exists(b.Hook),
               "restore original loader on last uninstall");
            var batch = new Batch(d.Home);
            var mod = FileAt(@"batch\old.txt", "older");
            var add = Path.Combine(root, "batch", "new.txt");
            batch.Put(mod, Files.Utf8.GetBytes("newer"));
            batch.Put(add, Files.Utf8.GetBytes("added"));
            var stop = new CancellationTokenSource();
            try
            {
                batch.Commit(
                    (n, s) =>
                    {
                        if (n > 25)
                            stop.Cancel();
                    },
                    stop.Token);
            }
            catch (IOException e)
            {
                Is(e.Message.Contains("rolled back"), "cancellation reported");
            }
            Is(Files.Text(mod) == "older" && !File.Exists(add), "rollback restores originals");
            var fail = new Batch(d.Home);
            fail.Put(add, Files.Utf8.GetBytes("added"));
            fail.Put(mod, null);
            try
            {
                fail.Commit(
                    (n, s) =>
                    {
                        if (n == 100)
                            throw new IOException("simulated interruption");
                    },
                    CancellationToken.None);
            }
            catch (IOException e)
            {
                Is(e.Message.Contains("rolled back"), "interruption reported");
            }
            Is(Files.Text(mod) == "older" && !File.Exists(add),
               "interruption rollback after deletion and addition");
            var changed = new Batch(d.Home);
            changed.Put(mod, null);
            File.WriteAllText(mod, "external edit");
            try
            {
                changed.Commit((n, s) =>
                               {},
                               CancellationToken.None);
            }
            catch (IOException)
            {
            }
            Is(Files.Text(mod) == "external edit", "preserve edits made during review");
            var navigation = new Wizard(d, true);
            navigation.CheckNavigation(FileAt(@"navigation\bin\larp-nav-fixture.exe"));
            navigation.Close();
            var ui = new Wizard(d, true);
            ui.CheckFlow(d.Identify(FileAt(@"ui\bin\larp-setup-ui.exe")), one);
            ui.Close();
        }
        [STAThread]
        public static int Main(string[] args)
        {
            try
            {
                if (args.SequenceEqual(new[] { "--release-check" }))
                {
                    System.Net.ServicePointManager.SecurityProtocol = System.Net.SecurityProtocolType.Tls12;
                    Console.WriteLine(Release.Latest().Tag);
                    return 0;
                }
                if (args.SequenceEqual(new[] { "--detect" }))
                {
                    var d = new Discovery(
                        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData));
                    foreach (var t in d.Find())
                        Console.WriteLine(t.Name + "  " + (t.Version ?? "fresh") + "  " + t.Key);
                    return 0;
                }
                SynchronizationContext.SetSynchronizationContext(new DispatcherSynchronizationContext());
                Run();
                Console.WriteLine("Passed " + passed + " checks");
                return 0;
            }
            catch (Exception e)
            {
                Console.Error.WriteLine(e);
                return 1;
            }
            finally
            {
                string full = Path.GetFullPath(root);
                if (Directory.Exists(full) && Path.GetDirectoryName(full) == dist.TrimEnd('\\') &&
                    System.Text.RegularExpressions.Regex.IsMatch(Path.GetFileName(full),
                                                                 @"^fixture-[0-9a-f]{32}$"))
                    Directory.Delete(full, true);
            }
        }
    }
}

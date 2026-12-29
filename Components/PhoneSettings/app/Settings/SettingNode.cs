/*++

Module Name:

    SettingNode.cs

Abstract:

    Connects a setting with the controls that show it.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.ComponentModel;
using System.Windows.Input;
using Windows.System;

namespace PhoneSettings;

/// <summary>
/// One setting as the templates see it: "{Binding [Name]}" is a named value of the setting, as in the original pages.
/// A value is read when something binds to it and again when the setting reports a change, never otherwise. That
/// matters: some handlers act when a value is read, for example an access point is saved by reading UpdateResult.
/// </summary>
public sealed partial class SettingNode : INotifyPropertyChanged
{
    private static readonly string[] States =
    [
        "IsApplicable",
        "IsEnabled",
        "IsUpdating",
        "Description",
    ];

    private readonly DispatcherQueue dispatcher;
    private readonly Dictionary<string, object?> values = []; // UI thread
    private readonly HashSet<string> waiting = []; // locked: values that are going to be read
    private readonly List<SettingNode> children = []; // settings thread
    private SettingItem? item; // settings thread
    private SimLocation? sim; // settings thread, captured when the connection appears
    private readonly SimSource? connections;
    private volatile bool closed;
    private bool selected;

    internal SimScope? Scope { get; private set; }
    internal bool Current => !closed && Scope?.Current != false;
    private bool CanAct() => Current && Scope?.Check() != false;

    public event PropertyChangedEventHandler? PropertyChanged;

    internal SettingNode(Entry entry, DispatcherQueue dispatcher, SimScope? scope = null)
    {
        Entry = entry;
        Scope = scope;
        if (entry.Id == "SystemSettings_Mobile_Cellular_Connections")
        {
            connections = new SimSource();
        }
        this.dispatcher = dispatcher;
        InvokeCommand = new Command(_ =>
        {
            PageActions.CommitFocused();
            Invoke();
        });
        OpenCommand = new Command(parameter => PageActions.Open(this, parameter as string));
        DialogCommand = new Command(parameter =>
        {
            PageActions.CommitFocused();
            PageActions.ShowDialog(this, (string)parameter!);
        });
    }

    internal Entry Entry { get; }
    internal int Error { get; private set; }
    internal SettingType Type { get; private set; }
    internal bool IsManaged { get; private set; }

    /// <summary>False until the setting has been looked for.</summary>
    internal bool IsLoaded { get; private set; }
    internal event Action? Loaded;

    public ICommand InvokeCommand { get; }

    /// <summary>Opens the page of the entry, or the one named by the parameter, with this setting as its source.</summary>
    public ICommand OpenCommand { get; }

    /// <summary>Opens the dialog of the entry. The parameter is the x:Uid of the dialog.</summary>
    public ICommand DialogCommand { get; }

    /// <summary>Set by the list that shows this entry.</summary>
    public bool IsSelected
    {
        get => selected;
        set
        {
            selected = value;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(IsSelected)));
        }
    }

    // ---- Settings thread ----

    /// <param name="addresses">What the page is called in the ms-settings: scheme.</param>
    internal void Load(SettingsDatabase? database, string[]? addresses)
    {
        Scope ??= database?.Scope;
        if (!Current)
        {
            return;
        }
        SettingItem? found = null;
        int hr =
            database != null ? database.GetSetting(Entry.Id, out found) : SettingsLibrary.NotFound;
        if (found == null && Current)
        {
            int other = SettingsLibrary.GetSetting(Entry.Id, out found);
            if (other != SettingsLibrary.NotFound || database == null)
            {
                hr = other;
            }
        }
        if (!Current)
        {
            found?.Close();
            return;
        }
        if (Entry.Id == PageCatalog.ExtensionApps && found != null)
        {
            // The first read makes the empty list. The names of the page start the search, which reports a change when it has
            // found apps, and which crashes when there is no list yet.
            found.Get("Value", out _);
            found.Set("PageUris", addresses ?? []);
        }
        Attach(found, hr);
    }

    private void Attach(SettingItem? found, int hr)
    {
        item = found;
        SettingType type = 0;
        bool managed = false,
            applicable = !Entry.HandlerRequired,
            enabled = !Entry.HandlerRequired;
        if (item != null)
        {
            hr = item.GetType(out type);
            item.GetIsApplicable(out applicable);
            item.GetIsEnabled(out enabled);
            managed = item.GetIsSetByGroupPolicy(out bool policy) >= 0 && policy;
            item.Subscribe(OnSettingChanged, OnListChanged);
        }
        dispatcher.TryEnqueue(() =>
        {
            Type = type;
            Error = hr;
            IsManaged = managed;
            IsLoaded = true;
            Store("IsApplicable", applicable);
            Store("IsEnabled", enabled);
            Loaded?.Invoke();
        });
    }

    internal void Close()
    {
        closed = true;
        connections?.Changed("Value");
        foreach (SettingNode child in children)
        {
            child.Close();
        }
        item?.Close();
        item = null;
    }

    private object? Read(string name)
    {
        if (!Current || item == null || (name == "UpdateResult" && !CanAct()))
        {
            return null;
        }
        switch (name)
        {
            case "IsApplicable":
                return item.GetIsApplicable(out bool applicable) >= 0 && applicable;
            case "IsEnabled":
                return item.GetIsEnabled(out bool enabled) >= 0 && enabled;
            case "IsUpdating":
                return item.GetIsUpdating(out bool updating) >= 0 && updating
                    || item.Get(name, out object? own) >= 0 && own is true;
            case "Description":
                item.GetDescription(out string description);
                return description;
        }
        var version = StartSimRead(name);
        return item.Get(name, out object? value) < 0 ? null : Convert(value, version);
    }

    private SimSource.Version? StartSimRead(string name)
    {
        if (connections == null || name != "Value")
        {
            return null;
        }
        // A vector notification and a setting notification can queue two
        // reads before either starts. Give each set of rows its own lifetime,
        // even if the second enumeration is incomplete or fails entirely.
        for (int i = children.Count - 1; i >= 0; --i)
        {
            SettingNode child = children[i];
            if (child.sim != null)
            {
                child.Scope?.Version.Retire();
                child.Close();
                children.RemoveAt(i);
            }
        }
        return connections.Active;
    }

    private object? Convert(object? value, SimSource.Version? version = null)
    {
        if (version != null && value is List<object> rows)
        {
            // A collection change can arrive while GetAt is running. Never
            // compact the remaining entries into a new set of SIM positions.
            if (!version.Current || !SettingValues.CompleteRows(rows))
            {
                SettingValues.ReleaseRows(rows);
                return new List<object>();
            }
        }
        return value switch
        {
            SettingItem setting => Wrap(setting),
            List<object> list => list.Select(
                    (element, position) =>
                        element is SettingItem setting
                            ? Wrap(setting, version, position, list.Count)
                            : element
                )
                .ToList(),
            _ => value,
        };
    }

    private bool SameRow(SettingItem original, int position, int count)
    {
        // Use the original observable vector. New GetSetting calls can create
        // entirely new native rows for the same SIM, including on 18362.
        if (closed || item?.ReadListAgain("Value") is not List<object> rows)
        {
            return false;
        }
        try
        {
            return rows.Count == count && position >= 0 && position < count
                && SettingValues.CompleteRows(rows)
                && original.SameRow((SettingItem)rows[position]);
        }
        finally
        {
            SettingValues.ReleaseRows(rows);
        }
    }

    private SettingNode Wrap(SettingItem setting, SimSource.Version? version = null,
        int position = 0, int count = 0)
    {
        setting.GetId(out string id);
        SimScope? scope = Scope;
        if (version != null)
        {
            scope = new SimScope(version, () => SameRow(setting, position, count),
                () => QueueListRead("Value"));
        }
        var node = new SettingNode(new Entry(id), dispatcher, scope);
        if (version != null)
        {
            node.sim = SimLocation.Capture(setting, position, count, scope);
        }
        node.Attach(setting, 0);
        children.Add(node);
        return node;
    }

    private void OnSettingChanged(string name)
    {
        // This runs on the notification thread. Invalidate before posting UI
        // work, even if nobody is bound to the dynamic database property.
        connections?.Changed(name);
        sim?.Scope?.Changed(name);
        dispatcher.TryEnqueue(() =>
        {
            if (!Current)
            {
                return;
            }
            // Handlers name a value, or nothing when everything may be different. Several leave out that their state changed.
            // One that names a state is taken at its word: the list of SIMs reports IsEnabled each time IsApplicable is read,
            // and reading all states again would never end.
            bool isState = States.Contains(name);
            foreach (string known in values.Keys.ToList())
            {
                if (name.Length == 0 || known == name || !isState && States.Contains(known))
                {
                    Request(known);
                }
            }
        });
    }

    // A list that is being filled reports each entry. One that is no longer shown is not read.
    private void OnListChanged(string name)
    {
        connections?.Changed(name);
        QueueListRead(name);
    }

    private void QueueListRead(string name) =>
        dispatcher.TryEnqueue(() =>
        {
            string key = name + " entries";
            if (!values.ContainsKey(name))
            {
                return;
            }
            lock (waiting)
            {
                if (!waiting.Add(key))
                {
                    return;
                }
            }
            SettingsThread.Post(() =>
            {
                lock (waiting)
                {
                    waiting.Remove(key);
                }
                if (!Current || item == null)
                {
                    return;
                }
                var version = StartSimRead(name);
                object? value = Convert(item.ReadListAgain(name), version);
                if (version != null && value == null)
                {
                    // This refresh already retired the old SIM controls.
                    value = new List<object>();
                }
                if (value != null)
                {
                    dispatcher.TryEnqueue(() => Store(name, value));
                }
            });
        });

    internal Task<SettingsDatabase?> GetDatabaseAsync(string name) =>
        SettingsThread.Run(() =>
        {
            if (item == null || !CanAct())
            {
                return null;
            }
            SettingsDatabase? database =
                item.Get(name, out object? value) >= 0 ? value as SettingsDatabase : null;
            if (
                database == null
                && name == "DynamicSettingsDatabaseValue"
                && sim is { } location
            )
            {
                SettingsLibrary.GetSimDatabase(location, out database);
            }
            if (database == null)
            {
                return null;
            }
            if (!CanAct())
            {
                database.Close();
                return null;
            }
            database.Scope = Scope;
            if (name == "DynamicSettingsDatabaseValue")
            {
                database.Sim = sim;
            }
            return database;
        });

    internal Task<object?> ReadAsync(string name) => SettingsThread.Run(() => Read(name));

    // ---- UI thread ----

    /// <summary>The name of a list entry for screen readers.</summary>
    public override string ToString() =>
        Texts.Resolve(
            this["Title"] as string is { Length: > 0 } title
                ? title
                : this["Description"] as string ?? ""
        );

    public object? this[string name]
    {
        get
        {
            if (
                name == "Description"
                && Entry.Uid != null
                && (
                    Texts.Find(Entry.Uid + "/DisplayName")
                    ?? Texts.Find(Entry.Uid + "/Text")
                    ?? Texts.Find(Entry.Uid + "/Description")
                )
                    is { } text
            )
            {
                return text;
            }
            if (values.TryGetValue(name, out object? value))
            {
                return value;
            }
            values[name] = null;
            Request(name);
            return null;
        }
        set
        {
            // Controls write null or -1 while their list is being replaced.
            if (
                !Current || value is null or int and < 0
                || !values.TryGetValue(name, out object? old)
                || Equals(old, value)
            )
            {
                return;
            }
            if (old is uint && value is int number)
            {
                value = (uint)number;
            }
            values[name] = value;
            Change(item => item.Set(name, value), name, value);
        }
    }

    private void Request(string name)
    {
        if (!IsLoaded || name is "IsLoaded")
        {
            Loaded += () => Request(name);
            return;
        }
        if (item == null && !Entry.HandlerRequired)
        {
            return;
        }
        lock (waiting)
        {
            if (!waiting.Add(name))
            {
                return;
            }
        }
        SettingsThread.Post(() =>
        {
            lock (waiting)
            {
                waiting.Remove(name); // before reading: a change from now on needs another read
            }
            object? value = Read(name);
            dispatcher.TryEnqueue(() => Store(name, value));
        });
    }

    private void Store(string name, object? value)
    {
        if (values.TryGetValue(name, out object? old) && Equals(old, value))
        {
            return;
        }
        values[name] = value;
        Notify(name);
        // A selection can only be shown once its list is there.
        if (value is List<object>)
        {
            foreach (string other in values.Keys.ToList())
            {
                if (values[other] is string or int or uint)
                {
                    Notify(other);
                }
            }
        }
    }

    private void Notify(string name) =>
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs($"Item[{name}]"));

    internal void Invoke() => Change(item => item.Invoke(), null);

    internal void Cancel() => Change(item => item.Set("TriggerCancel", true), null);

    private void Change(Func<SettingItem, int> change, string? name, object? wanted = null) =>
        SettingsThread.Post(() =>
        {
            if (item == null || !CanAct())
            {
                return;
            }
            int hr = SettingsLibrary.AllowChanges ? change(item) : unchecked((int)0x80070005);
            if (name == null)
            {
                return;
            }
            // The original also reads a value back after changing it. When the change wasn't accepted, the control goes back to
            // what the setting has.
            object? value = Read(name);
            dispatcher.TryEnqueue(() =>
            {
                if (!Equals(values[name], wanted))
                {
                    return; // changed again since, for example while typing
                }
                if (hr >= 0)
                {
                    Store(name, value);
                    return;
                }
                values[name] = value;
                Notify(name);
            });
        });

    internal IEnumerable<string> Dump(string indent)
    {
        yield return $"{indent}{Entry.Id} | {Type} | 0x{Error:X8} | "
            + string.Join(
                " | ",
                values
                    .Where(value =>
                        value.Value is not (null or List<object> or SettingNode or SettingsDatabase)
                    )
                    .Select(value =>
                        $"{value.Key}={(value.Value is string text ? "\"" + Texts.Resolve(text) + "\"" : value.Value)}"
                    )
            );
        foreach ((string name, object? value) in values)
        {
            if (value is not List<object> list)
            {
                continue;
            }
            yield return $"{indent}  {name}: {string.Join("; ", list.Where(element => element is not SettingNode).Select(element => Texts.Resolve(element.ToString()!)))}";
            foreach (SettingNode child in list.OfType<SettingNode>())
            foreach (string line in child.Dump(indent + "    "))
            {
                yield return line;
            }
        }
    }

    private sealed partial class Command(Action<object?> execute) : ICommand
    {
        public event EventHandler? CanExecuteChanged
        {
            add { }
            remove { }
        }

        public bool CanExecute(object? parameter) => true;

        public void Execute(object? parameter) => execute(parameter);
    }
}

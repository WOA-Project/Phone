# Messaging 4.1811.3181.0 XAML

The paths here follow [native/files](../native/files). Each original XBF has a readable
XAML file and a [compiler layout](compiler). The ARM64 application continues to package
the original XBFs. The recovery folder is outside the packaging inputs.

The two original [supplemental controls](../recovered-supplemental/README.md)
were separate files in the original app package. Their XAML and typed compiler
layouts remain in a sibling folder. Neither control is in the 45-file ARM64 set.

## What was checked

The 45 files comprise an application, 42 controls and pages, and two dictionaries.
All 228,496 bytes of the freshly assembled XBFs matched the originals, including the
paths under Microsoft.People.AutoSuggest. The XAML and saved compiler layouts together
reproduce this result. A plain XbfKit compilation produced 45 binaries and matched
none byte for byte. The original source stamp, table order, optimized instructions
and deferred streams are required for exact output.

[Recover.py](Recover.py) compares the app's original resources.pri, the original XBF
headers and the decoded instruction records with the readable source. Across 343
streams the checks cover 43 class names, 391 connector IDs, 748 names, 524 resource
keys, 80 deferred elements, 22 API conditions and 1,182 static and theme lookups.
The [shared formatter](../../CommsPhone/recovered/XamlFormat.py) preserves declarations
referenced by property values as well as element names.

In [ChatHeader](ChatHeader.xaml), for instance, the original type entry references
Microsoft.UI.Xaml.Controls.PersonPicture. Changing the control to the inbox class
would change that reference. The same issue applies to style target types in
[Generic](Microsoft.People.AutoSuggest/Themes/Generic.xaml) and
[SharedStyles](Styles/SharedStyles.xaml). The exporter restores those qualifiers
from local type indices. Attached setters and template bindings use their stable
property indices, including Canvas.Top in [EmoticonPicker](EmoticonPicker.xaml).

## What the binary retains

The original connection IDs identify the elements passed to the native connector.
The app supplies behavior through code such as [ViewParts.cpp](../src/ViewParts.cpp).
The source expressions, event method names and original formatting cannot generally
be recovered from those IDs. The generated XAML keeps the IDs for those callers.

In SharedStyles, stream 26 offsets 7 through 17 contain a Binding with path
`OnManipulationStarted` followed by ProvideValue. The stream records no receiving
property or event there. The saved layout keeps these instructions. The readable
template leaves out that unassigned binding so it can retain all 23 nested names.
The current app separately wires its handler in [Conversations.cpp](../src/Conversations.cpp).

The comparisons establish byte identity in the recovered build path. They do not
establish that every original connector or view model is implemented or that every
page can be opened on an ARM64 phone.

## Recheck from the workspace root

Run the common rebuild first. It compiles into a separate temporary directory.

```powershell
python -B base/CellManager/research/tools/xbf/Check.py temp
python -B base/Phone/Components/Messaging/recovered/Recover.py --original temp/messaging
```

With the stored decoder output and validation build available, the full comparison is

```powershell
python -B base/Phone/Components/Messaging/recovered/Recover.py `
    --model temp/phonecheck/xbf/model/Messaging `
    --original temp/messaging `
    --compare temp/phonecheck/xbf/Verified/Messaging
```

Add `--write` with `--model` to regenerate the readable sources from the original
records. It checks all pages before writing. Keep semantic edits in another tree.
[Rebuild.py](../../../../CellManager/research/tools/xbf/Rebuild.py) rejects a layout
whose recorded source no longer matches the markup.

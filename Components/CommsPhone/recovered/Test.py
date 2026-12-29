#++
#
# Module Name:
#
#     Test.py
#
# Abstract:
#
#     Exercise the Phone page checks with isolated changes to the XAML.
#     Each case uses the same original type table and instruction records.
#
# Environment:
#
#     Python 3, offline
#
#--

"""Check that changes to Phone page metadata are detected in memory."""

import argparse
import json
from pathlib import Path
import unittest

from Recover import HERE, NATIVE, Page, check_records, validate


CHANGES = (
    ("Views/Keypad", 'x:ConnectionId="1"', 'x:ConnectionId="17"'),
    ("Views/Keypad", "keypadRoot", "ChangedRoot"),
    ("Views/Keypad", "KeypadButton_2_Letters", "ChangedUid"),
    ("Views/Keypad", "{StaticResource MemoGlyph}", "{StaticResource OtherGlyph}"),
    ("Views/CommonStyles", 'x:Key="TitleFontSize"', 'x:Key="NewSize"'),
    ("Views/MainPage", "{ThemeResource SystemControlAcrylicWindowBrush}", "{ThemeResource OtherBrush}"),
    ("Views/MainPage", 'x:DeferLoadStrategy="Lazy"', 'x:Load="False"'),
    ("Themes/Generic", 'TargetType="local:KeypadButton"', 'TargetType="KeypadButton"'),
    ("App", 'x:Class="CallsApp.App"', 'x:Class="CallsApp.Other"'),
    ("App", "using:Microsoft.UI.Xaml.Controls", "using:Microsoft.UI.Xaml"),
)


def run(model):
    class PageCheck(unittest.TestCase):
        def test_changed_metadata(self):
            for name, old, new in CHANGES:
                with self.subTest(page=name, original=old):
                    page = Page(NATIVE / (name + ".xbf"))
                    text = (HERE / (name + ".xaml")).read_text(encoding="utf-8")
                    records = json.loads((model / (name + ".xbf.json")).read_bytes())

                    validate(text, page)
                    check_records(text, page, records)

                    changed = text.replace(old, new, 1)
                    self.assertNotEqual(changed, text)

                    with self.assertRaises(ValueError):
                        validate(changed, page)
                        check_records(changed, page, records)

    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(PageCheck))
    if not result.wasSuccessful():
        raise SystemExit(1)

    print(f"Rejected {len(CHANGES)} isolated changes to the Phone pages")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path, help="Common CommsPhone decompiler output")
    run(parser.parse_args().model)

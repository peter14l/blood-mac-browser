# BloodBrowser WPT integration

`blood_driver.py` is a W3C WebDriver proxy that fronts BloodBrowser's built-in
server and adds the window/element/timeout plumbing used by `wptrunner`.
`bloodbrowser_product` is the `wptrunner.products` entry point that launches the
adapter/browser and configures the WebDriver testharness executor.

Verified with WPT commit `2aa891eb3024f058cba64dd21b947b49320ecafd` and
BloodBrowser `dist/BloodBrowser.exe` (built from the committed tree).

## Run a smoke subset

```powershell
python -m venv .wpt-venv
.\.wpt-venv\Scripts\python.exe -m pip install -r wpt\tools\wptrunner\requirements.txt
.\.wpt-venv\Scripts\python.exe -m pip install -e tools\wpt\bloodbrowser_product
$env:VIRTUAL_ENV = (Resolve-Path .wpt-venv).Path
$env:PATH = "$env:VIRTUAL_ENV\Scripts;$env:PATH"

python wpt run bloodbrowser `
  dom/nodes/Element-childElementCount.html `
  dom/nodes/ChildNode-before.html `
  dom/nodes/Document-getElementById.html `
  html/semantics/interfaces.html `
  html/semantics/disabled-elements/disabledElement.html `
  css/selectors/active-after-relayouts.html `
  --binary dist\BrowserBrowser.exe --processes 1 `
  --no-manifest-update --no-manifest-download --yes
```

The current engine/build does not fire the window `load` event (and the test pages
do not include `testdriver.js`), so testharness completion never reaches the
adapter and these tests report `ERROR ... execute async script timed out`.
This is a browser/engine limitation, not a harness or product-registration
failure. No skips or result substitutions are used.

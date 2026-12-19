# Save to Rowseed for macOS

This unpacked extension captures a page title, HTTP or HTTPS address, optional tags and notes. It saves a bookmark, without downloading page assets. The popup reads the active tab when opened. Only a click on **Save link** sends page data to Rowseed.

## Setup

1. Open the new Rowseed app. Create a **Visual Library** from the template if you do not have one.
2. In Chrome open `chrome://extensions`, enable **Developer mode**, choose **Load unpacked**, and select the [extension folder](extension). In Brave use `brave://extensions`.
3. Copy the extension ID. From the repository root run the command below with your ID and actual bundle path. For Brave append `--browser brave`.

```sh
python3 tools/capture/install.py YOUR_EXTENSION_ID build/qt6/macos/Rowseed.app
```

4. Open a web page, choose **Save to Rowseed**, review the library and address, then save. Check the Source field in Rowseed. Close any open Rowseed dialog before saving. Reopen the popup after switching workspaces.

Keep Python 3.8 or later, the repository and the app in place. Rerun setup if a path changes. The registration is per macOS user. The [native messaging host](https://developer.chrome.com/docs/extensions/develop/concepts/native-messaging) accepts only library listing and link saving from the registered extension. It does not pass arbitrary workspace requests through. The target check helps detect a workspace switch between listing and saving.

## Removal

Remove the extension on the Extensions page. In Finder use **Go → Go to Folder** to visit `~/Library/Application Support`. Remove only the corresponding files.

| Browser | Registration | Launcher |
| --- | --- | --- |
| Chrome | `Google/Chrome/NativeMessagingHosts/app.rowseed.capture.json` | `Rowseed/capture-chrome` |
| Brave | `BraveSoftware/Brave-Browser/NativeMessagingHosts/app.rowseed.capture.json` | `Rowseed/capture-brave` |

## Checks

`python3 tools/capture/test_capture.py` tests the launcher and protocol with a temporary home and stub client. `node --test tools/capture/test_popup.js` checks the popup with simulated browser APIs. For an installed browser, check a page with a Unicode title, cancel by dismissing the popup and verify that no record was created, then save once and verify one new record.

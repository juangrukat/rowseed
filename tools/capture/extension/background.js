chrome.runtime.onInstalled.addListener(() => {
    chrome.contextMenus.create({
        id: "rowseed-save-image",
        title: "Save image to Rowseed",
        contexts: ["image"]
    });
});

chrome.contextMenus.onClicked.addListener(async (info, tab) => {
    if (info.menuItemId !== "rowseed-save-image" || !info.srcUrl) return;
    try {
        const libs = await chrome.runtime.sendNativeMessage("app.rowseed.capture", {
            method: "list_libraries",
            params: {}
        });
        const first = libs?.result?.libraries?.[0];
        if (!first) return;
        await chrome.runtime.sendNativeMessage("app.rowseed.capture", {
            method: "save_asset",
            params: {
                id: first.id,
                target: first.target,
                image_url: info.srcUrl,
                source_url: tab?.url || "",
                title: tab?.title || ""
            }
        });
    } catch (_) {
        // Ignored when Rowseed is closed or has no Visual Library.
    }
});

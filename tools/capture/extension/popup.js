const field = id => document.getElementById(id);
const button = document.querySelector("button");
const screenshotBtn = field("screenshotBtn");
const grabImagesBtn = field("grabImagesBtn");
const message = document.querySelector("p");
const libraries = [];
let activeTabId = null;

async function request(method, params = {}) {
    const reply = await chrome.runtime.sendNativeMessage("app.rowseed.capture", {method, params});
    if (reply.error) throw new Error(reply.error.message);
    return reply.result;
}

function setCaptureEnabled(enabled) {
    button.disabled = !enabled;
    if (screenshotBtn) screenshotBtn.disabled = !enabled;
    if (grabImagesBtn) grabImagesBtn.disabled = !enabled;
}

async function initialize() {
    const [page] = await chrome.tabs.query({active: true, currentWindow: true});
    if (!/^https?:\/\//i.test(page.url)) throw new Error("Open a web page to capture it.");
    activeTabId = page.id ?? null;
    field("title").value = page.title || page.url;
    field("url").value = page.url;
    const result = await request("list_libraries");
    for (const library of result.libraries) {
        libraries.push(library);
        field("library").add(new Option(library.name, String(library.id)));
    }
    if (!libraries.length) throw new Error("Create a Visual Library from a template in Rowseed first.");
    setCaptureEnabled(true);
    message.textContent = "";
}

document.querySelector("form").addEventListener("submit", async event => {
    event.preventDefault();
    if (button.disabled) return;
    setCaptureEnabled(false);
    message.textContent = "Saving…";
    try {
        const {id, target} = libraries[field("library").selectedIndex];
        await request("save_link", {
            id, target, title: field("title").value, url: field("url").value,
            tags: field("tags").value, notes: field("notes").value
        });
        message.textContent = "Saved to Rowseed.";
    } catch (error) {
        message.textContent = error.message;
        setCaptureEnabled(true);
    }
});

if (screenshotBtn && typeof screenshotBtn.addEventListener === "function") {
    screenshotBtn.addEventListener("click", async () => {
        if (screenshotBtn.disabled) return;
        setCaptureEnabled(false);
        message.textContent = "Capturing screenshot…";
        try {
            const dataUrl = await chrome.tabs.captureVisibleTab(null, {format: "png"});
            const {id, target} = libraries[field("library").selectedIndex];
            await request("save_screenshot", {
                id, target, data_url: dataUrl, title: field("title").value, url: field("url").value
            });
            message.textContent = "Screenshot saved to Rowseed.";
        } catch (error) {
            message.textContent = error.message;
        } finally {
            setCaptureEnabled(true);
        }
    });
}

if (grabImagesBtn && typeof grabImagesBtn.addEventListener === "function") {
    grabImagesBtn.addEventListener("click", async () => {
        if (grabImagesBtn.disabled || activeTabId === null) return;
        setCaptureEnabled(false);
        message.textContent = "Scanning page images…";
        try {
            const [{result: urls}] = await chrome.scripting.executeScript({
                target: {tabId: activeTabId},
                func: () => Array.from(document.images)
                    .filter(img => img.naturalWidth >= 120 && img.naturalHeight >= 120 && /^https?:\/\//i.test(img.currentSrc || img.src))
                    .map(img => img.currentSrc || img.src)
                    .filter((u, idx, arr) => arr.indexOf(u) === idx)
                    .slice(0, 12)
            });
            if (!urls || !urls.length) {
                message.textContent = "No large images found on this page.";
                return;
            }
            const {id, target} = libraries[field("library").selectedIndex];
            let saved = 0;
            for (const imageUrl of urls) {
                try {
                    await request("save_asset", {
                        id, target, image_url: imageUrl, source_url: field("url").value, title: field("title").value
                    });
                    saved += 1;
                } catch (_) {}
            }
            message.textContent = `Saved ${saved} of ${urls.length} page images to Rowseed.`;
        } catch (error) {
            message.textContent = error.message;
        } finally {
            setCaptureEnabled(true);
        }
    });
}

initialize().catch(error => { message.textContent = error.message; });

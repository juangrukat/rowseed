const field = id => document.getElementById(id);
const button = document.querySelector("button");
const message = document.querySelector("p");
const libraries = [];

async function request(method, params = {}) {
    const reply = await chrome.runtime.sendNativeMessage("app.rowseed.capture", {method, params});
    if (reply.error) throw new Error(reply.error.message);
    return reply.result;
}

async function initialize() {
    const [page] = await chrome.tabs.query({active: true, currentWindow: true});
    if (!/^https?:\/\//i.test(page.url)) throw new Error("Open a web page to capture it.");
    field("title").value = page.title || page.url;
    field("url").value = page.url;
    const result = await request("list_libraries");
    for (const library of result.libraries) {
        libraries.push(library);
        field("library").add(new Option(library.name, String(library.id)));
    }
    if (!libraries.length) throw new Error("Create a Visual Library from a template in Rowseed first.");
    button.disabled = false;
    message.textContent = "";
}

document.querySelector("form").addEventListener("submit", async event => {
    event.preventDefault();
    if (button.disabled) return;
    button.disabled = true;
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
        button.disabled = false;
    }
});
initialize().catch(error => { message.textContent = error.message; });

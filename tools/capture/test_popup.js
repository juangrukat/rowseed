// Run with Node. No browser, user profile or network access required.
const assert = require("node:assert/strict");
const {readFileSync} = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
const {test} = require("node:test");
const code = readFileSync(path.join(__dirname, "extension/popup.js"), "utf8");

async function popup(url) {
    const requests = [];
    const elements = {
        button: {disabled: true}, p: {}, title: {}, url: {}, tags: {}, notes: {},
        library: {add() {}, selectedIndex: 0},
        form: {addEventListener(name, fn) { this[name] = fn; }}
    };
    const lookup = key => elements[key];
    vm.runInNewContext(code, {
        document: {getElementById: lookup, querySelector: lookup},
        Option: class {},
        chrome: {
            tabs: {query: async () => [{title: "Original", url}]},
            runtime: {
                async sendNativeMessage(host, message) {
                    assert.equal(host, "app.rowseed.capture");
                    requests.push(message);
                    return {result: {libraries: [{name: "Research", id: 7, target: "library"}]}};
                }
            }
        }
    });
    await new Promise(resolve => setImmediate(resolve));
    return {requests, elements};
}

test("only sends the reviewed link once on submit", async () => {
    const {requests, elements} = await popup("https://example.org");
    assert.equal(requests.length, 1);
    assert.equal(requests[0].method, "list_libraries");
    assert.equal(Object.keys(requests[0].params).length, 0);
    assert.equal(elements.title.value, "Original");
    elements.title.value = "Edited";
    for (let i = 0; i < 2; ++i)
        await elements.form.submit({preventDefault() {}});
    assert.equal(requests.length, 2);
    assert.equal(requests[1].method, "save_link");
    assert.equal(requests[1].params.title, "Edited");
    assert.equal(requests[1].params.id, 7);
    assert.equal(requests[1].params.target, "library");
});

test("does not send local file information", async () => {
    const {requests, elements} = await popup("file:///local");
    assert.equal(requests.length, 0);
    assert.ok(elements.button.disabled);
});

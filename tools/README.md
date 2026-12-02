# Rowseed workspace automation

Open Rowseed with the workspace you want to use. Automation uses the open
desktop app's local user socket. Record and form changes appear in Rowseed,
and the file never needs to be opened separately by an AI client.

## MCP setup

Use Python 3.10 or later with `uv`. Add a local stdio server with `uv` as
its command and the following arguments. Replace the paths with the absolute
paths on your machine.

```json
{
  "mcpServers": {
    "rowseed": {
      "command": "uv",
      "args": [
        "run", "--script", "/path/to/Rowseed/tools/rowseed_mcp.py",
        "--app", "/path/to/Rowseed.app"
      ]
    }
  }
}
```

Some clients need the absolute path to `uv` as the command. On Linux and
Windows, pass the path to the executable as the `--app` argument. The client
can access the workspace of the Rowseed instance running as the same user.

Ask your client to create an inventory collection with a required text Item,
a strict numeric Quantity, and a strict Status pick list. It can position the
fields while creating the collection or use the form tools to change the
layout. Open the collection in the sidebar to see and edit the result.

## Local JSON interface

Use the executable inside the macOS application bundle. Send one compact
version 1 request on stdin and read the result or error from stdout.

```sh
printf '%s\n' '{"version":1,"method":"list_collections","params":{}}' |
  /path/to/Rowseed.app/Contents/MacOS/Rowseed --workspace-request
```

Use `describe_collection` to get fields and layout. Record values are keyed
by the returned field IDs. A pick-list value is the zero-based choice index.
Record and form updates require their most recently read revision so pending
work from another editor can be reconciled before retrying. Use
`preview_form` to validate one placement per field before saving a layout.
The origin of the form grid is at the upper left, with zero-based coordinates.

The first version supports creating collections and fields, listing and
editing records, and reading, validating, and applying a form layout.
Supported field types are `text`, `phone`, `markdown`, `location`, `section`,
`number`, `date`, `created`, `modified`, `checkbox`, `choice`, `cascade`,
`progress`, `rating`, `image`, `files`, `gallery`, `audio`, `url`, and `email`.
For cascading pick lists, each choice has a label and optional children.
Use the returned leaf ID when setting a cascading field.
Attachment contents remain managed through the desktop app.
Destructive actions (deleting collections, fields, or records) and raw SQL are
intentionally not exposed.

//! Exercise the actual helper without an installed desktop or Python runtime.
#![cfg(unix)]
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::{
    io::{BufRead, BufReader, Write},
    os::unix::net::UnixListener,
    process::{Command, Stdio},
};

#[test]
fn null_arguments_and_single_request_writes() {
    let dir = tempfile::tempdir_in("/tmp").unwrap();
    let home = dir.path();
    let digest = format!("{:x}", Sha256::digest(home.as_os_str().as_encoded_bytes()));
    let socket = UnixListener::bind(home.join(format!("rowseed-{}", &digest[..16]))).unwrap();
    socket.set_nonblocking(true).unwrap();
    let mut client = Command::new(env!("CARGO_BIN_EXE_rowseed-mcp"))
        .env_clear()
        .env("PATH", "/nonexistent")
        .env("HOME", home)
        .env("TMPDIR", home)
        .env("ROWSEED_REQUIRE_DIRECT", "1")
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let mut stdin = client.stdin.take().unwrap();
    let mut stdout = BufReader::new(client.stdout.take().unwrap());
    for (id, method) in ["insert_record", "update_record", "list_collections"]
        .into_iter()
        .enumerate()
    {
        let mut args = json!({"collection_id":2,"values":{"3":"2026","4":"Title"}});
        if method == "list_collections" {
            args = Value::Null;
        }
        if id == 1 {
            args["record_id"] = json!(1);
            args["revision"] = json!("v1");
        }
        writeln!(stdin,"{}",json!({"jsonrpc":"2.0","method":"tools/call","id":id,"params":{"name":method,"arguments":args}})).unwrap();
        let deadline = std::time::Instant::now() + std::time::Duration::from_secs(5);
        let mut peer = loop {
            match socket.accept() {
                Ok((stream, _)) => break stream,
                Err(e)
                    if e.kind() == std::io::ErrorKind::WouldBlock
                        && std::time::Instant::now() < deadline =>
                {
                    std::thread::sleep(std::time::Duration::from_millis(5))
                }
                Err(e) => panic!("No workspace request: {e}"),
            }
        };
        let mut line = String::new();
        BufReader::new(&peer).read_line(&mut line).unwrap();
        let req: Value = serde_json::from_str(&line).unwrap();
        assert_eq!(req["method"], method);
        if args.is_null() {
            assert_eq!(req["params"], json!({}));
        } else {
            assert_eq!(req["params"]["resolve_choice_labels"], true);
            assert_eq!(req["params"]["values"], args["values"]);
        }
        writeln!(peer, "{}", json!({"result":{"id":1}})).unwrap();
        line.clear();
        stdout.read_line(&mut line).unwrap();
        let response: Value = serde_json::from_str(&line).unwrap();
        assert_eq!(
            response["result"]["structuredContent"]["id"], 1,
            "{response}"
        );
    }
    drop(stdin);
    assert!(client.wait().unwrap().success());
    assert!(socket.accept().is_err());
}

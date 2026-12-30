use super::*;
use calamine::{Data, DataType, Reader, Xlsx};
use chrono::{DateTime, NaiveDate, NaiveDateTime};
use serde::{
    Deserialize, Deserializer,
    de::{Error, MapAccess, Visitor},
};

struct Row(V);
impl<'de> Deserialize<'de> for Row {
    fn deserialize<D: Deserializer<'de>>(d: D) -> std::result::Result<Self, D::Error> {
        struct Unique;
        impl<'de> Visitor<'de> for Unique {
            type Value = Row;
            fn expecting(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
                f.write_str("a JSON record")
            }
            fn visit_map<M: MapAccess<'de>>(
                self,
                mut map: M,
            ) -> std::result::Result<Row, M::Error> {
                let mut obj = j!({});
                while let Some((key, val)) = map.next_entry::<String, V>()? {
                    if obj.get(&key).is_some() {
                        return Err(M::Error::custom("Duplicate JSON keys"));
                    }
                    obj[key] = val;
                }
                Ok(Row(obj))
            }
        }
        d.deserialize_map(Unique)
    }
}
fn cell(r: u32, mut c: u32) -> String {
    let mut col = String::new();
    loop {
        col.insert(0, (65 + (c % 26) as u8) as char);
        if c < 26 {
            break;
        }
        c = c / 26 - 1
    }
    format!("{col}{}", r + 1)
}
fn excel(bytes: &[u8], a: &V, info: &mut V) -> Result<Vec<Vec<V>>> {
    let mut zip = zip::ZipArchive::new(io::Cursor::new(bytes))?;
    let mut size = 0u64;
    for i in 0..zip.len() {
        size = size.saturating_add(zip.by_index(i)?.size());
        ensure!(size <= 64 * 1024 * 1024, "Expanded workbook exceeds 64 MiB")
    }
    let mut book = Xlsx::new(io::Cursor::new(bytes))?;
    let sheets = book.sheet_names();
    let sheet = a["sheet"]
        .as_str()
        .or_else(|| sheets.first().map(String::as_str))
        .context("Missing worksheet")?;
    info["sheet"] = j!(sheet);
    info["sheets"] = j!(sheets);
    // Check sparse positions before calamine allocates a dense rectangle.
    let mut cells = book.worksheet_cells_reader(sheet)?;
    let (mut height, mut width) = (0, 0);
    while let Some(entry) = cells.next_formula()? {
        let (row, col) = entry.get_position();
        ensure!(row <= 100000 && col < 500, "Export a smaller worksheet");
        height = height.max(row + 1);
        width = width.max(col + 1);
        ensure!(width * height <= 500500, "Export a smaller worksheet");
        ensure!(
            entry.get_value().is_empty(),
            "Formula in {}. Paste values first.",
            cell(row, col)
        );
    }
    drop(cells);
    let range = book.worksheet_range(sheet)?;
    ensure!(
        range.width() <= 500
            && range.height() <= 100001
            && range.get_size().0 * range.width() <= 500500,
        "Export a smaller worksheet"
    );
    let (y, x) = range.start().unwrap_or_default();
    ensure!(y == 0 && x == 0, "Expected headers starting at A1");
    range
        .rows()
        .enumerate()
        .map(|(r, row)| {
            row.iter()
                .enumerate()
                .map(|(c, d)| {
                    Ok(match d {
                        Data::Error(_) => bail!("Error in {}", cell(y + r as u32, x + c as u32)),
                        Data::Empty => V::Null,
                        Data::Bool(b) => j!(b),
                        Data::Float(n) => {
                            if n.fract() == 0.0 && n.abs() <= 9007199254740991.0 {
                                j!(*n as i64)
                            } else {
                                j!(n)
                            }
                        }
                        Data::Int(n) => j!(n),
                        Data::DateTime(_) => j!(d
                            .as_datetime()
                            .context("Invalid Excel date")?
                            .format("%Y-%m-%dT%H:%M:%S")
                            .to_string()),
                        _ => j!(d.to_string()),
                    })
                })
                .collect()
        })
        .collect()
}
fn source(path: &str, a: &V) -> Result<(V, Vec<V>)> {
    let expanded;
    let file = if let Some(rest) = path.strip_prefix("~/") {
        expanded = env::home_dir()
            .context("Missing home directory")?
            .join(rest);
        expanded.as_path()
    } else {
        Path::new(path)
    };
    ensure!(
        file.is_absolute() && file.is_file(),
        "Use an absolute file path"
    );
    let mut bytes = vec![];
    fs::File::open(file)?
        .take(16777217)
        .read_to_end(&mut bytes)?;
    ensure!(bytes.len() <= 16777216, "Input exceeds 16 MiB");
    let ext = file
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("")
        .to_lowercase();
    ensure!(
        a["sheet"].is_null() || ext == "xlsx",
        "Only XLSX accepts sheet"
    );
    ensure!(
        a["delimiter"].is_null() || matches!(ext.as_str(), "csv" | "tsv"),
        "Only CSV and TSV accept delimiter"
    );
    let mut info = j!({});
    let mut cols = Vec::<String>::new();
    let mut rows = vec![];
    if ext == "xlsx" {
        let mut matrix = excel(&bytes, a, &mut info)?.into_iter();
        cols = matrix
            .next()
            .context("Missing headers")?
            .iter()
            .map(|v| text(v).into())
            .collect();
        for row in matrix {
            if row.iter().all(V::is_null) {
                continue;
            }
            rows.push(V::Object(cols.iter().cloned().zip(row).collect()))
        }
    } else {
        let enc = a["encoding"].as_str().unwrap_or("utf-8-sig");
        let encoding = if enc == "utf-8-sig" {
            encoding_rs::UTF_8
        } else {
            encoding_rs::Encoding::for_label(enc.as_bytes()).context("Unknown encoding")?
        };
        let (s, err) = encoding.decode_with_bom_removal(&bytes);
        ensure!(!err, "Invalid encoding");
        match ext.as_str() {
            "json" | "jsonl" | "ndjson" => {
                let records: Vec<Row> = if ext == "json" {
                    serde_json::from_str(&s)?
                } else {
                    s.lines()
                        .filter(|l| !l.trim().is_empty())
                        .map(serde_json::from_str)
                        .collect::<serde_json::Result<_>>()?
                };
                for Row(row) in records {
                    for key in row.as_object().unwrap().keys() {
                        if !cols.contains(key) {
                            cols.push(key.clone());
                            ensure!(cols.len() <= 500, "Too many columns")
                        }
                    }
                    rows.push(row)
                }
            }
            "csv" | "tsv" => {
                let sep = a["delimiter"]
                    .as_str()
                    .unwrap_or(if ext == "csv" { "," } else { "\t" });
                ensure!(matches!(sep, "," | ";" | "|" | "\t"), "Invalid delimiter");
                info["delimiter"] = j!(sep);
                let delim = sep.as_bytes()[0];
                let mut quoted = false;
                let mut start = true;
                let mut iter = s.bytes().peekable();
                while let Some(b) = iter.next() {
                    if quoted {
                        if b == b'"' {
                            if iter.peek() == Some(&b'"') {
                                iter.next();
                            } else {
                                quoted = false;
                                ensure!(
                                    iter.peek()
                                        .is_none_or(|&n| n == delim || n == 10 || n == 13),
                                    "Invalid CSV quote"
                                )
                            }
                        }
                    } else {
                        quoted = start && b == b'"';
                        start = b == delim || b == 10 || b == 13
                    }
                }
                ensure!(!quoted, "unexpected end of CSV");
                let mut reader = csv::ReaderBuilder::new()
                    .delimiter(delim)
                    .from_reader(s.as_bytes());
                cols = reader.headers()?.iter().map(String::from).collect();
                for row in reader.records() {
                    let row = row.context("Unexpected number of cells")?;
                    ensure!(
                        rows.len() < 100000 && (rows.len() + 1) * cols.len() <= 500000,
                        "Split the input"
                    );
                    rows.push(V::Object(
                        cols.iter().cloned().zip(row.iter().map(V::from)).collect(),
                    ))
                }
            }
            _ => bail!("Choose CSV, TSV, XLSX, JSON or JSONL"),
        }
    }
    ensure!(
        !cols.is_empty()
            && cols.len() <= 500
            && rows.len() <= 100000
            && rows.len() * cols.len() <= 500000,
        "Check headers or split the input"
    );
    let mut seen = HashSet::new();
    for k in &cols {
        ensure!(
            !k.trim().is_empty() && seen.insert(k.trim().to_lowercase()),
            "Headers must be nonempty and unique"
        )
    }
    for r in &rows {
        ensure!(
            r.as_object()
                .unwrap()
                .values()
                .all(|v| !v.is_object() && !v.is_array()),
            "Use scalar values"
        )
    }
    if let Some(map) = a["mapping"].as_object() {
        for k in map.keys() {
            ensure!(cols.contains(k), "Unknown source header {k}")
        }
    }
    info["columns"] = j!(cols);
    info["row_count"] = j!(rows.len());
    Ok((info, rows))
}
fn date(s: &str) -> Result<String> {
    if let Ok(d) = s.parse::<NaiveDate>() {
        return Ok(format!("{d}T00:00:00"));
    }
    if let Ok(d) = DateTime::parse_from_rfc3339(s) {
        return Ok(d.to_rfc3339());
    }
    Ok(s.replace(' ', "T")
        .parse::<NaiveDateTime>()?
        .format("%Y-%m-%dT%H:%M:%S%.f")
        .to_string())
}
fn profile(cols: &V, rows: &[V]) -> V {
    V::Array(
        arr(cols)
            .iter()
            .map(|k| {
                let name = text(k).trim();
                let values: Vec<_> = rows
                    .iter()
                    .map(|r| &r[text(k)])
                    .filter(|v| !v.is_null() && *v != "")
                    .map(string)
                    .collect();
                let kind = if values.is_empty()
                    || name.to_lowercase().split([' ', '_']).any(|s| {
                        matches!(
                            s,
                            "sku" | "id" | "phone" | "zip" | "barcode" | "code" | "postal"
                        )
                    }) {
                    "text"
                } else if values
                    .iter()
                    .all(|s| matches!(s.to_lowercase().as_str(), "yes" | "no" | "true" | "false"))
                {
                    "checkbox"
                } else if values.iter().all(|s| {
                    let raw = s.strip_prefix('-').unwrap_or(s);
                    let (whole, frac) = raw.split_once('.').unwrap_or((raw, "0"));
                    s.len() <= 15
                        && !whole.is_empty()
                        && !frac.is_empty()
                        && (whole == "0" || !whole.starts_with('0'))
                        && whole
                            .bytes()
                            .chain(frac.bytes())
                            .all(|b| b.is_ascii_digit())
                }) {
                    "number"
                } else if values.iter().all(|s| date(s).is_ok()) {
                    "date"
                } else {
                    "text"
                };
                j!({"name":name,"type":kind})
            })
            .collect(),
    )
}
fn leaves(nodes: &V, prefix: &str, s: &str, matches: &mut Vec<V>) {
    for n in arr(nodes) {
        let path = format!("{prefix}{}", text(&n["label"]));
        if arr(&n["children"]).is_empty() {
            if path == s || n["id"] == s {
                matches.push(n["id"].clone())
            }
        } else {
            leaves(&n["children"], &format!("{path} > "), s, matches)
        }
    }
}
pub fn convert(f: &V, v: &V) -> Result<V> {
    if v.is_null() {
        return Ok(V::Null);
    }
    ensure!(!v.is_array() && !v.is_object(), "Use scalar values");
    let val = string(v);
    let s = val.trim();
    Ok(match text(&f["type"]) {
        "checkbox" => match s.to_lowercase().as_str() {
            "true" | "yes" | "1" => j!(1),
            "false" | "no" | "0" => j!(0),
            _ => bail!("Expected yes or no"),
        },
        "choice" => {
            let choices = arr(&f["choices"]);
            let multi = f["multi_select"] == true;
            if multi && s.is_empty() {
                return Ok(j!(""));
            }
            let mut ids = vec![];
            for p in if multi {
                s.split(',').collect()
            } else {
                vec![s]
            } {
                let p = p.trim();
                let mut hits = choices.iter().enumerate().filter(|(_, x)| {
                    (multi || v.is_string()) && text(x).to_lowercase() == p.to_lowercase()
                });
                let idx = if let Some((i, _)) = hits.next() {
                    ensure!(hits.next().is_none(), "Ambiguous choice");
                    i
                } else {
                    p.parse::<usize>()
                        .ok()
                        .filter(|i| *i < choices.len())
                        .with_context(|| {
                            let options = choices
                                .iter()
                                .take(12)
                                .map(V::to_string)
                                .collect::<Vec<_>>()
                                .join(", ");
                            let more = if choices.len() > 12 {
                                format!(" ({} total)", choices.len())
                            } else {
                                String::new()
                            };
                            format!(
                                "Invalid choice {p:?} for {}. Expected {options}{more}",
                                f["name"]
                            )
                        })?
                };
                if !multi {
                    return Ok(j!(idx));
                }
                if !ids.contains(&idx.to_string()) {
                    ids.push(idx.to_string())
                }
            }
            j!(ids.join(","))
        }
        "cascade" => {
            let mut m = vec![];
            leaves(&f["choices"], "", s, &mut m);
            ensure!(m.len() == 1, "Expected one cascade leaf");
            m.remove(0)
        }
        "link" | "rating" | "progress" => j!(s.parse::<u64>()?),
        "number" | "currency" | "percent" => {
            ensure!(
                s.parse::<f64>()?.is_finite()
                    && (!s
                        .trim_start_matches(['+', '-'])
                        .bytes()
                        .all(|b| b.is_ascii_digit())
                        || s.parse::<i64>()?.unsigned_abs() <= 9007199254740991),
                "Invalid or unsafe number"
            );
            j!(s)
        }
        "date" => j!(date(s)?),
        _ => j!(val),
    })
}
fn prepare(fs: &V, mut rows: Vec<V>, a: &V, file: bool) -> Result<Vec<V>> {
    let mut mapped = HashMap::new();
    for (i, r) in rows.iter_mut().enumerate() {
        let mut vals = j!({});
        for (k, v) in r["values"].as_object().context("Missing values")? {
            let dest = a["mapping"].get(k).cloned().unwrap_or(j!(k));
            if dest.is_null() {
                continue;
            }
            let f = tools::field(fs, &dest, !file || a["mapping"].get(k).is_some())?;
            ensure!(
                !matches!(
                    text(&f["type"]),
                    "created"
                        | "modified"
                        | "image"
                        | "signature"
                        | "gallery"
                        | "files"
                        | "video"
                        | "audio"
                        | "calculation"
                        | "lookup"
                        | "rollup"
                        | "button"
                        | "section"
                ),
                "{k} is managed by Rowseed"
            );
            let id = f["id"].to_string();
            ensure!(
                mapped
                    .insert(id.clone(), k.clone())
                    .is_none_or(|old| old == *k),
                "Multiple columns map to {k}"
            );
            if file && (v.is_null() || v == "") {
                if a["skip_blank"] != false {
                    continue;
                }
                vals[id] = V::Null
            } else {
                vals[id] = convert(f, v).with_context(|| {
                    format!(
                        "Row {}, {k}",
                        1 + i + a["offset"].as_u64().unwrap_or(0) as usize
                    )
                })?
            }
        }
        ensure!(vals != j!({}), "Row {}: no mapped values", i + 1);
        r["values"] = vals;
        clean(r);
    }
    Ok(rows)
}
pub fn seed(fs: &V, a: &V) -> Result<Vec<V>> {
    let file = a["import_path"].is_string();
    ensure!(
        !(file && a["rows"].is_array()) && (file || a["mapping"].is_null()),
        "Check rows and import_path"
    );
    let rows = if file {
        source(text(&a["import_path"]), a)?.1
    } else {
        arr(&a["rows"]).to_vec()
    };
    ensure!(rows.len() <= 1000, "Seed at most 1000 records");
    prepare(
        fs,
        rows.into_iter().map(|v| j!({"values":v})).collect(),
        a,
        file,
    )
}
pub fn batch(name: &str, a: &V) -> Result<V> {
    let file = a["path"].is_string();
    let mut count = 0;
    let offset = a["offset"].as_u64().unwrap_or(0) as usize;
    let rows = if file {
        let (mut info, rows) = source(text(&a["path"]), a)?;
        if name == "inspect_import" {
            info["suggested_fields"] = profile(&info["columns"], &rows);
            let mut sample: Vec<_> = rows
                .into_iter()
                .take(a["sample_size"].as_i64().unwrap_or(5).clamp(0, 10) as usize)
                .collect();
            for r in &mut sample {
                for v in r.as_object_mut().unwrap().values_mut() {
                    if let Some(s) = v.as_str() {
                        *v = j!(s.chars().take(300).collect::<String>())
                    }
                }
            }
            info["sample"] = V::Array(sample);
            return Ok(info);
        }
        count = rows.len();
        let n = a["limit"].as_u64().unwrap_or(count as u64);
        ensure!(
            a["offset"].as_u64().is_some() && (a["limit"].is_null() || (1..=1000).contains(&n)),
            "Invalid offset or limit"
        );
        ensure!(
            a["update_only"] != true || !a["match_field"].is_null(),
            "Choose a match_field"
        );
        rows.into_iter()
            .skip(offset)
            .take(n as usize)
            .map(|v| j!({"values":v}))
            .collect::<Vec<_>>()
    } else if name == "bulk_update" {
        ensure!(
            arr(&a["record_ids"])
                .iter()
                .all(|id| id.as_u64().unwrap_or(0) > 0),
            "Expected positive IDs"
        );
        arr(&a["record_ids"])
            .iter()
            .map(|id| j!({"record_id":id,"values":a["values"]}))
            .collect()
    } else {
        arr(&a["rows"]).to_vec()
    };
    let n = rows.len();
    ensure!((1..=1000).contains(&n), "Supply 1–1000 rows");
    let s = tools::schema(&a["collection_id"])?;
    let fs = &s["fields"];
    let edits = prepare(fs, rows, a, file)?;
    let key = if a["match_field"].is_null() {
        V::Null
    } else {
        tools::field(fs, &a["match_field"], true)?["id"].clone()
    };
    let preview = a["preview_token"].is_null();
    let mut r = request(
        if preview {
            "preview_batch"
        } else {
            "apply_batch"
        },
        j!({"collection_id":s["id"],"target":s["target"],"rows":edits,"match_field_id":key,"update_only":name=="bulk_update"||a["update_only"]==true,"preview_token":a["preview_token"]}),
    )?;
    r["collection"] = s["name"].clone();
    if preview {
        r["field_names"] = j!({});
        for f in arr(fs) {
            r["field_names"][f["id"].to_string()] = f["name"].clone()
        }
    }
    if file {
        r["row_count"] = j!(count);
        r["offset"] = j!(offset);
        r["remaining"] = j!(count - offset - n)
    }
    Ok(r)
}

#[test]
fn clear_multi_choice() {
    let field = j!({"type":"choice","multi_select":true,"choices":["One","Two"]});
    for empty in ["", "  "] {
        assert_eq!(convert(&field, &j!(empty)).unwrap(), j!(""));
    }
    assert!(convert(&field, &j!("One,,Two")).is_err());
    assert_eq!(convert(&field, &j!("One,Two")).unwrap(), j!("0,1"));
}

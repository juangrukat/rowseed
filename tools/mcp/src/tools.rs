use super::*;
pub fn schema(cid: &V) -> Result<V> {
    request("describe_collection", j!({"collection_id":cid}))
}
pub fn field<'a>(fs: &'a V, key: &V, ids: bool) -> Result<&'a V> {
    let mut hits = arr(fs).iter().filter(|f| {
        if key.is_number() {
            f["id"] == *key
        } else {
            text(&f["name"]).trim().to_lowercase() == text(key).trim().to_lowercase()
        }
    });
    if let Some(f) = hits.next() {
        ensure!(hits.next().is_none(), "Ambiguous field {key}");
        return Ok(f);
    }
    if ids
        && let Ok(id) = text(key).parse::<u64>()
        && let Some(f) = arr(fs).iter().find(|f| f["id"] == id)
    {
        return Ok(f);
    }
    bail!("Unknown or ambiguous field {key}")
}
fn column(fs: &V, k: &V) -> Result<V> {
    if k.is_number() {
        return Ok(k.clone());
    }
    let f = field(fs, k, false)?;
    Ok(f.get("column_index").unwrap_or(&f["id"]).clone())
}
fn cascade(nodes: &mut V) -> Result<()> {
    for n in nodes.as_array_mut().context("Expected cascade tree")? {
        ensure!(n["label"].is_string(), "Expected cascade labels");
        n["id"] = j!(format!("c{}", uuid::Uuid::new_v4().simple()));
        put(n, "children", j!([]));
        cascade(&mut n["children"])?;
    }
    Ok(())
}
fn placement(p: &mut V) {
    for k in ["width", "height"] {
        put(p, k, j!(1))
    }
}
fn definition(f: &mut V, fs: &V, new: bool) -> Result<()> {
    clean(f);
    if f["placement"].is_object() {
        placement(&mut f["placement"])
    }
    for (key, cols) in [
        ("link_collection_id", vec!["link_display_column"]),
        (
            "rollup_collection_id",
            vec!["rollup_link_column", "rollup_target_column"],
        ),
    ] {
        if !f[key].is_null() {
            let s = schema(&f[key])?;
            f[key] = s["id"].clone();
            for col in cols {
                if f[col].is_string() {
                    f[col] = column(&s["fields"], &f[col])?
                }
            }
        }
    }
    if f["button_target_column"].is_string() {
        f["button_target_column"] = column(fs, &f["button_target_column"])?
    }
    if f["type"] == "lookup" && (!new || !f["lookup_link_field_id"].is_number()) {
        let link = field(fs, &f["lookup_link_field_id"], false)?;
        ensure!(link["type"] == "link", "Lookup must reference a link");
        if new {
            f.as_object_mut().unwrap().remove("lookup_link_field_id");
            f["lookup_link_column"] = link["id"].clone()
        } else {
            f["lookup_link_field_id"] = link["id"].clone()
        }
        if f["lookup_target_column"].is_string() {
            f["lookup_target_column"] = column(
                &schema(&link["link_collection_id"])?["fields"],
                &f["lookup_target_column"],
            )?
        }
    }
    if f["type"] == "cascade" {
        cascade(&mut f["choices"])?
    }
    Ok(())
}
fn view(fs: &V, v: &V) -> Result<V> {
    let mut rules = vec![];
    let resolve = |key: &V| -> Result<V> {
        let f = field(fs, key, false)?;
        ensure!(f["type"] != "secret", "Masked field");
        Ok(f.get("column_index").unwrap_or(&f["id"]).clone())
    };
    let mut query = text(&v["query"]).to_owned();
    ensure!(
        !query.starts_with("smart:") && (query.is_empty() || arr(&v["rules"]).is_empty()),
        "Supply plain search text or structured rules"
    );
    for rule in arr(&v["rules"]) {
        let f = field(fs, &rule["field"], false)?;
        let op = rule["op"].as_str().unwrap_or("eq");
        let val = &rule["value"];
        let value = if matches!(op, "empty" | "not_empty") {
            String::new()
        } else {
            ensure!(!val.is_null() && val != "", "Missing filter value");
            if matches!(text(&f["type"]), "choice" | "cascade" | "checkbox") {
                string(&data::convert(f, val)?)
            } else {
                string(val)
            }
        };
        rules.push(j!({"col":resolve(&rule["field"])?,"op":op,"val":value}))
    }
    if !rules.is_empty() {
        query = format!(
            "smart:{}",
            j!({"match":v["match"].as_str().unwrap_or("AND"),"rules":rules})
        )
    }
    let sort = if v["sort"].is_null() {
        j!(0)
    } else {
        resolve(&v["sort"])?
    };
    let mode = match text(&v["mode"]) {
        "cards" => 2,
        "form" => 0,
        _ => 1,
    };
    Ok(
        j!({"name":text(&v["name"]).trim(),"view":{"mode":mode,"query":query,"literal":true,"sort":sort,"descending":v["descending"]==true,"cardWidth":v["card_width"].as_u64().unwrap_or(232)}}),
    )
}
fn query(a: V) -> Result<V> {
    let r = request("query_view", a.clone())?;
    let rows: Vec<V> = arr(&r["rows"])
        .iter()
        .map(|row| {
            let mut o = j!({});
            for (k, v) in arr(&r["columns"]).iter().zip(arr(row)) {
                o[text(k)] = v.clone()
            }
            o
        })
        .collect();
    Ok(j!({"view_name":a["view_name"],"columns":r["columns"],"count":rows.len(),"rows":rows}))
}
pub fn run(name: &str, mut a: V) -> Result<V> {
    let cid = a["collection_id"].clone();
    match name {
        "query_view" => return query(a),
        "describe_schema" => {
            let filter = if cid.is_null() {
                String::new()
            } else {
                format!(
                    "collection_id = {}",
                    schema(&cid)?["id"].as_u64().context("Invalid ID")?
                )
            };
            let mut fields = vec![];
            for off in (0..5000).step_by(1000) {
                let page = query(
                    j!({"view_name":"rowseed_fields","where":filter,"order_by":"collection_id, column_index","limit":1000,"offset":off}),
                )?;
                fields.extend_from_slice(arr(&page["rows"]));
                if page["count"] != 1000 {
                    break;
                }
            }
            let c = query(
                j!({"view_name":"rowseed_collections","where":filter,"order_by":"c_order","limit":500}),
            )?;
            let d = query(
                j!({"view_name":"rowseed_schema_docs","columns":["topic","summary","example_sql"]}),
            )?;
            return Ok(j!({"collections":c["rows"],"fields":fields,"docs":d["rows"]}));
        }
        "save_link" => {
            a.as_object_mut().unwrap().remove("collection_id");
            a["id"] = cid
        }
        "create_collection" | "apply_spec" => {
            let mut fs = a["fields"].clone();
            for (i, f) in fs
                .as_array_mut()
                .context("Missing fields")?
                .iter_mut()
                .enumerate()
            {
                f["id"] = j!(i + 1)
            }
            let mut defs = fs.clone();
            for f in defs.as_array_mut().unwrap() {
                f.as_object_mut().unwrap().remove("id");
                definition(f, &fs, true)?
            }
            if name == "create_collection" {
                return request(name, j!({"name":a["name"],"fields":defs}));
            }
            for (dest, f) in fs.as_array_mut().unwrap().iter_mut().zip(arr(&defs)) {
                if f["type"] == "cascade" {
                    dest["choices"] = f["choices"].clone()
                }
            }
            let mut names = HashSet::new();
            for f in arr(&fs) {
                ensure!(
                    names.insert(text(&f["name"]).trim().to_lowercase()),
                    "Field names must be unique"
                )
            }
            let views = arr(&a["views"])
                .iter()
                .map(|v| view(&fs, v))
                .collect::<Result<Vec<_>>>()?;
            let rows = data::seed(&fs, &a)?;
            let mut plan = request(
                "preview_spec",
                j!({"name":a["name"],"fields":defs,"views":views,"rows":rows}),
            )?;
            if let Some(ps) = plan["form"]["placements"].as_array_mut() {
                for p in ps {
                    p["field"] = field(&fs, &p["column"], false)?["name"].clone()
                }
            }
            return Ok(plan);
        }
        "save_view" => {
            let s = schema(&cid)?;
            let mut v = view(&s["fields"], &a["view"])?;
            v["replace"] = a["replace"].clone();
            if let Some(rev) = a.get("revision") {
                v["revision"] = rev.clone();
            }
            v["collection_id"] = s["id"].clone();
            v["target"] = s["target"].clone();
            return request(name, v);
        }
        "add_field" => {
            let s = schema(&cid)?;
            definition(&mut a["field"], &s["fields"], false)?;
            a["collection_id"] = s["id"].clone();
            a["target"] = s["target"].clone()
        }
        "preview_form" | "apply_form" | "modify_field" | "delete_field" | "attach_files" => {
            let form = a["placements"].is_array();
            if form {
                a["version"] = j!(1)
            }
            let named = a["field_id"].is_string()
                || arr(&a["placements"])
                    .iter()
                    .any(|p| p["field_id"].is_string());
            let s = if named {
                let s = schema(&cid)?;
                a["target"] = s["target"].clone();
                a["collection_id"] = s["id"].clone();
                s
            } else {
                V::Null
            };
            let ps = if form {
                a["placements"].as_array_mut().unwrap().as_mut_slice()
            } else {
                std::slice::from_mut(&mut a)
            };
            for p in ps {
                if form {
                    placement(p)
                }
                if p["field_id"].is_string() {
                    p["field_id"] = field(&s["fields"], &p["field_id"], false)?["id"].clone()
                }
            }
        }
        "insert_record" | "update_record" => {
            let vals = a["values"].as_object().context("Missing values")?;
            let named = cid.is_string() || vals.keys().any(|k| k.parse::<u64>().is_err());
            if named {
                let s = schema(&cid)?;
                let mut normalized = j!({});
                for (k, v) in vals {
                    let key = k.parse::<u64>().map(V::from).unwrap_or(j!(k));
                    let f = field(&s["fields"], &key, false)?;
                    let id = f["id"].to_string();
                    ensure!(normalized.get(&id).is_none(), "Duplicate field {k}");
                    normalized[id] =
                        if key.is_number() && !matches!(text(&f["type"]), "choice" | "cascade") {
                            v.clone()
                        } else {
                            data::convert(f, v)?
                        }
                }
                a["values"] = normalized;
                a["collection_id"] = s["id"].clone();
                a["target"] = s["target"].clone()
            } else {
                a["resolve_choice_labels"] = j!(true)
            }
            let verbose = a["verbose"].as_bool().unwrap_or(!named);
            let mut saved = request(name, a)?;
            if !verbose {
                saved
                    .as_object_mut()
                    .context("Invalid record")?
                    .remove("values");
            }
            return Ok(saved);
        }
        "inspect_import" | "import_records" | "batch_records" | "bulk_update" => {
            return data::batch(name, &a);
        }
        "save_asset_from_url"
        | "save_web_clip"
        | "view_image"
        | "update_tags"
        | "search_by_color"
        | "find_duplicates" => return media::run(name, &a),
        _ => {}
    }
    request(name, a)
}

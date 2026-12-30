use super::*;
use base64::{Engine, engine::general_purpose::STANDARD};
fn attachments(r: &V) -> impl Iterator<Item = &V> {
    r["attachments"]
        .as_object()
        .into_iter()
        .flat_map(|m| m.values())
        .flat_map(arr)
}
fn mime(item: &V) -> Option<&'static str> {
    match text(&item["path"])
        .rsplit('.')
        .next()?
        .to_lowercase()
        .as_str()
    {
        "jpg" | "jpeg" => Some("image/jpeg"),
        "gif" => Some("image/gif"),
        "png" => Some("image/png"),
        "webp" => Some("image/webp"),
        _ => None,
    }
}
fn image_content(a: &V) -> Result<V> {
    let r = request(
        "get_record",
        j!({"collection_id":a["collection_id"],"record_id":a["record_id"]}),
    )?;
    let item = if let Some(id) = a.get("attachment_id") {
        attachments(&r)
            .find(|i| i["id"] == *id)
            .context("Attachment not found")?
    } else {
        let mut pics = attachments(&r).filter(|i| mime(i).is_some());
        let item = pics.next().context("No supported image")?;
        ensure!(pics.next().is_none(), "Multiple images, pass attachment_id");
        item
    };
    let kind = mime(item).context("Unsupported image format")?;
    let mut bytes = vec![];
    fs::File::open(text(&item["path"]))?
        .take(10485761)
        .read_to_end(&mut bytes)?;
    ensure!(bytes.len() <= 10485760, "Image exceeds 10 MiB");
    Ok(j!({"type":"image","mimeType":kind,"data":STANDARD.encode(bytes)}))
}
fn pick(fs: &V, names: &[&str], types: &[&str]) -> Option<String> {
    let fields = arr(fs);
    let f = fields
        .iter()
        .find(|f| {
            names
                .iter()
                .any(|n| text(&f["name"]).eq_ignore_ascii_case(n))
                && types.contains(&text(&f["type"]))
        })
        .or_else(|| {
            types
                .iter()
                .find_map(|t| fields.iter().find(|f| f["type"] == *t))
        })?;
    Some(f["id"].to_string())
}
fn palette(bytes: &[u8]) -> Result<(String, Vec<String>)> {
    let img = image::ImageReader::new(io::Cursor::new(bytes))
        .with_guessed_format()?
        .decode()?;
    let mut counts = HashMap::new();
    for px in img.thumbnail(96, 96).to_rgb8().pixels() {
        let [r, g, b] = px.0;
        let entry = counts.entry((r >> 4, g >> 4, b >> 4)).or_insert([0u32; 4]);
        entry[0] += 1;
        entry[1] += r as u32;
        entry[2] += g as u32;
        entry[3] += b as u32;
    }
    let mut bins: Vec<_> = counts.into_values().collect();
    bins.sort_unstable();
    Ok((
        format!("{}x{}", img.width(), img.height()),
        bins.into_iter()
            .rev()
            .take(5)
            .map(|[n, r, g, b]| format!("#{:02X}{:02X}{:02X}", r / n, g / n, b / n))
            .collect(),
    ))
}
fn download(raw: &str, dir: &Path) -> Result<(PathBuf, Vec<u8>)> {
    let url = url::Url::parse(raw.trim())?;
    ensure!(
        matches!(url.scheme(), "http" | "https"),
        "Use HTTP or HTTPS"
    );
    let config = ureq::Agent::config_builder()
        .timeout_global(Some(Duration::from_secs(20)))
        .build();
    let mut response = ureq::Agent::new_with_config(config)
        .get(url.as_str())
        .header("User-Agent", concat!("Rowseed/", env!("CARGO_PKG_VERSION")))
        .call()?;
    let mut name = url
        .path()
        .rsplit('/')
        .next()
        .unwrap_or("")
        .chars()
        .take(180)
        .map(|c| {
            if c.is_ascii_alphanumeric() || "._-".contains(c) {
                c
            } else {
                '_'
            }
        })
        .collect::<String>()
        .trim_matches(['.', '_'])
        .to_owned();
    if name.is_empty() {
        name = "asset".into()
    }
    if Path::new(&name).extension().is_none() {
        name.push_str(
            match response
                .headers()
                .get("content-type")
                .and_then(|v| v.to_str().ok())
                .unwrap_or("")
                .split(';')
                .next()
                .unwrap_or("")
            {
                "image/jpeg" => ".jpg",
                "image/png" => ".png",
                "image/webp" => ".webp",
                "image/gif" => ".gif",
                "application/pdf" => ".pdf",
                _ => ".bin",
            },
        )
    }
    let bytes = response
        .body_mut()
        .with_config()
        .limit(25 * 1024 * 1024)
        .read_to_vec()
        .context("Download failed or exceeds 25 MiB")?;
    ensure!(!bytes.is_empty(), "Empty download");
    let p = dir.join(name);
    fs::write(&p, &bytes)?;
    Ok((p, bytes))
}
fn save(name: &str, a: &V, s: &V) -> Result<V> {
    let fs = &s["fields"];
    let clip = name == "save_web_clip";
    let url = text(&a["url"]);
    let image_url = if clip { text(&a["image_url"]) } else { url };
    let tmp = tempfile::tempdir()?;
    let mut file = None;
    let mut title = text(&a["title"]).trim().to_owned();
    let mut notes = text(&a[if clip { "excerpt" } else { "notes" }])
        .trim()
        .to_owned();
    let mut out = j!({"collection_id":a["collection_id"]});
    let mut vals = j!({});
    if !clip || !image_url.trim().is_empty() {
        let (p, bytes) = download(image_url, tmp.path())?;
        if title.is_empty() {
            title = p
                .file_stem()
                .unwrap_or_default()
                .to_string_lossy()
                .into_owned()
        }
        let meta = palette(&bytes).ok();
        let types = if meta.is_some() {
            ["gallery", "image", "files"]
        } else {
            ["files", "gallery", "image"]
        };
        let fid = if a["field_id"].is_null() {
            pick(fs, &["Preview", "Files", "Image", "Photo"], &types)
                .context("No attachment field")?
                .parse::<u64>()?
        } else {
            tools::field(fs, &a["field_id"], false)?["id"]
                .as_u64()
                .context("Unknown field")?
        };
        ensure!(
            types.contains(&text(&tools::field(fs, &j!(fid), false)?["type"])),
            "Expected an attachment field"
        );
        let (dims, colors) = meta.unzip();
        let colors = colors.unwrap_or_default();
        if let Some(d) = &dims {
            if !notes.is_empty() {
                notes.push_str("\n\n")
            }
            notes.push_str(&format!("Dimensions: {d} · Size: {} bytes", bytes.len()))
        }
        if !colors.is_empty()
            && let Some(k) = pick(fs, &["Colors", "Color", "Palette"], &["color"])
        {
            vals[k] = j!(colors.join(", "))
        }
        out["filename"] = j!(p.file_name().unwrap().to_string_lossy());
        out["size_bytes"] = j!(bytes.len());
        out["sha256"] = j!(format!("{:x}", Sha256::digest(&bytes)));
        out["dimensions"] = j!(dims);
        out["dominant_colors"] = j!(colors);
        file = Some((p, fid));
    }
    if let Some(k) = pick(fs, &["Title", "Name"], &["text"]) {
        vals[k] = j!(title)
    }
    if let Some(k) = pick(fs, &["URL", "Source", "Source URL"], &["url"]) {
        vals[k] = j!(a["source_url"]
            .as_str()
            .filter(|x| !x.is_empty())
            .unwrap_or(url)
            .trim())
    }
    if !notes.is_empty()
        && let Some(k) = pick(
            fs,
            &["Notes", "Synopsis & Notes", "Description"],
            &["markdown"],
        )
    {
        vals[k] = j!(notes)
    }
    if !text(&a["tags"]).trim().is_empty()
        && let Some(k) = pick(fs, &["Tags"], &["tags"])
    {
        vals[k] = j!(text(&a["tags"]).trim())
    }
    let row = request(
        "insert_record",
        j!({"collection_id":s["id"],"target":s["target"],"values":vals}),
    )?;
    out["record_id"] = row["id"].clone();
    if let Some((p, id)) = file {
        let r=request("attach_files",j!({"collection_id":s["id"],"record_id":row["id"],"field_id":id,"revision":row["revision"],"paths":[p]})).with_context(||format!("Record {} created. Check attachments before retrying",row["id"]))?;
        out["attached_file_ids"] = r["attached_file_ids"].clone()
    } else {
        out["saved"] = j!(true)
    }
    Ok(out)
}
fn scan(cid: &V, mut visit: impl FnMut(&V) -> Result<()>) -> Result<()> {
    let mut offset = 0;
    loop {
        let p = request(
            "list_records",
            j!({"collection_id":cid,"limit":100,"offset":offset}),
        )?;
        for r in arr(&p["records"]) {
            visit(r)?
        }
        if arr(&p["records"]).len() < 100 {
            break;
        }
        offset += 100
    }
    Ok(())
}
fn duplicates(a: &V) -> Result<V> {
    let mut groups = HashMap::new();
    let ids = if a["collection_id"].is_null() {
        arr(&request("list_collections", j!({}))?["collections"])
            .iter()
            .map(|c| c["id"].clone())
            .collect()
    } else {
        vec![a["collection_id"].clone()]
    };
    for cid in ids {
        scan(&cid, |r| {
            let detail = request("get_record", j!({"collection_id":cid,"record_id":r["id"]}))?;
            for att in attachments(&detail) {
                let path = Path::new(text(&att["path"]));
                if !path.is_file() {
                    continue;
                }
                let mut h = Sha256::new();
                let size = io::copy(&mut fs::File::open(path)?, &mut h)?;
                let hash = format!("{:x}", h.finalize());
                let group = groups
                    .entry(hash.clone())
                    .or_insert_with(|| j!({"sha256":hash,"size_bytes":size,"occurrences":[]}));
                group["occurrences"].as_array_mut().unwrap().push(j!({"collection_id":cid,"record_id":r["id"],"attachment_id":att["id"],"name":att["name"],"path":path}))
            }
            Ok(())
        })?
    }
    let found: Vec<_> = groups
        .into_values()
        .filter(|g| arr(&g["occurrences"]).len() > 1)
        .collect();
    Ok(j!({"count":found.len(),"duplicate_groups":found}))
}
fn rgb(raw: &str) -> Option<u32> {
    let mut hex = raw.trim().trim_start_matches('#').to_owned();
    if hex.len() == 3 {
        hex = hex.chars().flat_map(|c| [c, c]).collect()
    }
    if hex.len() != 6 {
        return None;
    }
    u32::from_str_radix(&hex, 16).ok()
}
pub fn run(name: &str, a: &V) -> Result<V> {
    if name == "find_duplicates" {
        return duplicates(a);
    }
    if name == "view_image" {
        return image_content(a);
    }
    let s = tools::schema(&a["collection_id"])?;
    let fs = &s["fields"];
    let cid = &s["id"];
    if name == "update_tags" {
        let f = tools::field(fs, &a["field"], false)?;
        ensure!(
            matches!(text(&f["type"]), "tags" | "text"),
            "Choose a tags or text field"
        );
        let k = f["id"].to_string();
        let mut rows = vec![];
        let remove: HashSet<_> = arr(&a["remove"])
            .iter()
            .map(|v| text(v).trim().to_lowercase())
            .collect();
        ensure!(
            !arr(&a["record_ids"]).is_empty() && (!remove.is_empty() || !arr(&a["add"]).is_empty()),
            "Supply record IDs and tags"
        );
        for id in arr(&a["record_ids"]) {
            let r = request("get_record", j!({"collection_id":cid,"record_id":id}))?;
            let mut seen = remove.clone();
            let tags = text(&r["values"][&k])
                .split(',')
                .chain(arr(&a["add"]).iter().map(text))
                .map(str::trim)
                .filter(|t| !t.is_empty() && seen.insert(t.to_lowercase()))
                .collect::<Vec<_>>()
                .join(", ");
            request(
                "update_record",
                j!({"collection_id":cid,"record_id":id,"revision":r["revision"],"values":{(k.clone()):tags}}),
            )?;
            rows.push(j!({"record_id":id,"tags":tags}))
        }
        return Ok(j!({"records":rows,"updated":rows.len(),"collection_id":cid}));
    }
    if name != "search_by_color" {
        return save(name, a, &s);
    }
    let target = rgb(text(&a["hex_color"])).context("Expected hex color")?;
    let key = if a["field"].is_null() {
        pick(fs, &["Color", "Colors", "Palette"], &["color"]).context("No color field")?
    } else {
        tools::field(fs, &a["field"], false)?["id"].to_string()
    };
    let title = pick(fs, &["Title", "Name"], &["text"]);
    let mut matches = vec![];
    scan(cid, |r| {
        let raw = text(&r["values"][&key]);
        let best = raw
            .split(',')
            .filter_map(rgb)
            .map(|color| {
                let dist = [0, 8, 16]
                    .iter()
                    .map(|b| (((target >> b) & 255) as f64 - ((color >> b) & 255) as f64).powi(2))
                    .sum::<f64>()
                    .sqrt();
                (dist, color)
            })
            .min_by(|x, y| x.0.total_cmp(&y.0));
        if let Some((d, c)) = best
            && d <= a["tolerance"].as_f64().unwrap_or(65.0)
        {
            let label = title
                .as_ref()
                .map(|k| r["values"][k].clone())
                .unwrap_or(j!(format!("#{}", r["id"])));
            matches.push(j!({"record_id":r["id"],"title":label,"colors":raw,"matched_color":format!("#{c:06X}"),"distance":(d*100.).round()/100.}))
        }
        Ok(())
    })?;
    matches.sort_by(|a, b| {
        a["distance"]
            .as_f64()
            .partial_cmp(&b["distance"].as_f64())
            .unwrap_or(std::cmp::Ordering::Equal)
    });
    matches.truncate(a["limit"].as_u64().unwrap_or(1).max(1) as usize);
    Ok(j!({"collection_id":a["collection_id"],"query":a["hex_color"],"matches":matches}))
}

#[test]
fn media_roles_require_compatible_types() {
    for (name, role, bad) in [
        ("Title", "text", "video"),
        ("Title", "text", "calculation"),
        ("Tags", "tags", "number"),
        ("Tags", "tags", "choice"),
        ("Notes", "markdown", "audio"),
        ("Source", "url", "secret"),
        ("Colors", "color", "number"),
        ("Preview", "gallery", "text"),
    ] {
        let mut fs = j!([{"id":1,"name":name,"type":bad}]);
        assert_eq!(pick(&fs, &[name], &[role]), None);
        fs.as_array_mut()
            .unwrap()
            .push(j!({"id":2,"name":"Other","type":role}));
        assert_eq!(pick(&fs, &[name], &[role]).as_deref(), Some("2"));
    }
}

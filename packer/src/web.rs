//! The web pages: minified, and written as the C headers PrometheOS embeds (Assets/Web/index_html.h: const uint8_t index_html[]).
use oxc::{
    allocator::Allocator,
    codegen::{Codegen, CodegenOptions, CommentOptions},
    minifier::{CompressOptions, CompressOptionsUnused, MangleOptions, Minifier, MinifierOptions},
    parser::Parser,
    span::SourceType,
};
use std::{fmt::Write, fs, path::Path};

/// Every file in `from` as a header in `to`. Returns how many, and the bytes before and after.
pub fn build(from: &str, to: &str) -> Result<(usize, usize, usize), String> {
    let mut files: Vec<_> = fs::read_dir(from)
        .and_then(|entries| entries.map(|e| e.map(|e| e.path())).collect::<Result<_, _>>())
        .map_err(|e| format!("{from}: {e}"))?;
    files.retain(|f| f.is_file());
    files.sort();
    fs::create_dir_all(to).map_err(|e| format!("{to}: {e}"))?;
    let (mut before, mut after) = (0, 0);
    for file in &files {
        let shown = file.display();
        let name = file.file_name().and_then(|n| n.to_str()).ok_or(format!("{shown}: a name that is not text"))?;
        let mut data = fs::read(file).map_err(|e| format!("{shown}: {e}"))?;
        before += data.len();
        let kind = file.extension().and_then(|e| e.to_str()).unwrap_or("");
        if ["html", "css", "js"].contains(&kind) {
            let text = String::from_utf8(data).map_err(|_| format!("{shown}: not UTF-8"))?;
            let text = text.trim_start_matches('\u{feff}');
            data = match kind {
                "html" => html(text),
                "css" => css(text),
                _ => js(text),
            }
            .map_err(|e| format!("{shown}: {e}"))?
            .into_bytes();
        }
        after += data.len();
        let name = name.replace(['.', '-'], "_");
        let path = Path::new(to).join(format!("{name}.h"));
        let header = header(&name, &data);
        // An unchanged header keeps its time, so that nothing is compiled again for it.
        if fs::read(&path).ok().as_deref() != Some(header.as_bytes()) {
            fs::write(&path, header).map_err(|e| format!("{}: {e}", path.display()))?;
        }
    }
    Ok((files.len(), before, after))
}

fn header(name: &str, data: &[u8]) -> String {
    let mut out = format!("#pragma once\n\nconst uint8_t {name}[] = {{\n");
    for line in data.chunks(16) {
        out.push(' ');
        for b in line {
            write!(out, " 0x{b:02x},").unwrap();
        }
        out.push('\n');
    }
    out + "};\n"
}

/// Shorter code and local names. What is declared at the top level stays, names included: the pages' onclick="..." and the other scripts use it.
pub fn js(source: &str) -> Result<String, String> {
    let allocator = Allocator::default();
    let parsed = Parser::new(&allocator, source, SourceType::script()).parse();
    if let Some(e) = parsed.diagnostics.first() {
        return Err(e.to_string());
    }
    let mut program = parsed.program;
    let options = MinifierOptions {
        mangle: Some(MangleOptions { top_level: Some(false), ..Default::default() }),
        compress: Some(CompressOptions { unused: CompressOptionsUnused::Keep, ..CompressOptions::smallest() }),
        ..Default::default()
    };
    let minified = Minifier::new(options).minify(&allocator, &mut program);
    let options = CodegenOptions { minify: true, comments: CommentOptions::disabled(), ..Default::default() };
    Ok(Codegen::new().with_options(options).with_scoping(minified.scoping).build(&program).code)
}

/// Without comments and with each run of white space as one space, or none next to { } ; and commas. Strings stay as they are.
pub fn css(source: &str) -> Result<String, String> {
    let mut out = String::new();
    let mut space = false;
    let mut rest = source;
    while let Some(c) = rest.chars().next() {
        if let Some(comment) = rest.strip_prefix("/*") {
            rest = &comment[comment.find("*/").ok_or("a comment without an end")? + 2..];
            space = true;
            continue;
        }
        if c.is_ascii_whitespace() {
            space = true;
            rest = &rest[1..];
            continue;
        }
        if space && !out.is_empty() && !out.ends_with(['{', '}', ';', ',']) && !['{', '}', ';', ','].contains(&c) {
            out.push(' ');
        }
        space = false;
        let mut length = c.len_utf8();
        if c == '"' || c == '\'' {
            length = string_length(rest, c)?;
        }
        out.push_str(&rest[..length]);
        rest = &rest[length..];
    }
    Ok(out)
}

fn string_length(text: &str, quote: char) -> Result<usize, String> {
    let mut escaped = false;
    for (i, c) in text.char_indices().skip(1) {
        match c {
            _ if escaped => escaped = false,
            '\\' => escaped = true,
            _ if c == quote => return Ok(i + 1),
            _ => {}
        }
    }
    Err("a string without an end".into())
}

/// Without comments and with each run of white space between tags and in text as one space, which shows the same. Tags stay as they are, except for line
/// breaks; <pre> and <textarea> stay entirely; <style> and <script> are minified as such.
pub fn html(source: &str) -> Result<String, String> {
    let mut out = String::new();
    let mut rest = source;
    while !rest.is_empty() {
        if let Some(comment) = rest.strip_prefix("<!--") {
            rest = &comment[comment.find("-->").ok_or("a comment without an end")? + 3..];
        } else if rest.starts_with('<') {
            let end = tag_length(rest)?;
            let tag = &rest[..end];
            out.push_str(&tag.split(['\r', '\n']).map(str::trim).filter(|l| !l.is_empty()).collect::<Vec<_>>().join(" "));
            rest = &rest[end..];
            let name = tag[1..].split(|c: char| !c.is_ascii_alphanumeric()).next().unwrap_or("").to_ascii_lowercase();
            if ["pre", "textarea", "style", "script"].contains(&name.as_str()) {
                let end = rest.to_ascii_lowercase().find(&format!("</{name}")).ok_or(format!("<{name}> without an end"))?;
                let inside = &rest[..end];
                match name.as_str() {
                    "style" => out.push_str(&css(inside)?),
                    "script" if !inside.trim().is_empty() => out.push_str(js(inside)?.trim_end()),
                    "script" => {}
                    _ => out.push_str(inside),
                }
                rest = &rest[end..];
            }
        } else {
            let end = rest.find('<').unwrap_or(rest.len());
            for c in rest[..end].chars() {
                if !c.is_ascii_whitespace() {
                    out.push(c);
                } else if !out.is_empty() && !out.ends_with(' ') {
                    out.push(' ');
                }
            }
            rest = &rest[end..];
        }
    }
    Ok(out.trim_end().to_string())
}

fn tag_length(text: &str) -> Result<usize, String> {
    let mut quote = None;
    for (i, c) in text.char_indices() {
        match (quote, c) {
            (Some(q), _) if q == c => quote = None,
            (Some(_), _) => {}
            (None, '"' | '\'') => quote = Some(c),
            (None, '>') => return Ok(i + 1),
            _ => {}
        }
    }
    Err("a tag without an end".into())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn js_keeps_what_pages_and_other_scripts_use() {
        let out = js("// c\nlet state = 1;\nfunction upload(fileName) { const size = fileName.length; return size + state; }\nasync function unused() {}\n").unwrap();
        for kept in ["state", "function upload(", "function unused("] {
            assert!(out.contains(kept), "{out}");
        }
        assert!(!out.contains("fileName") && !out.contains("// c"), "{out}");
        assert!(js("function (").is_err());
    }

    #[test]
    fn css_keeps_strings_and_selectors() {
        let out = css("/* c */\na  b > c {\n  content: \"x  /* y */ ; \\\" z\";\n  margin: 0 -1px;\n}\n\n.d , .e:hover { width: calc(1px + 2px) }").unwrap();
        assert_eq!(out, "a b > c{content: \"x  /* y */ ; \\\" z\";margin: 0 -1px;}.d,.e:hover{width: calc(1px + 2px)}");
    }

    #[test]
    fn html_keeps_text_and_attributes() {
        let page = "<!DOCTYPE html>\n<p\n   title=\"a  > b\">\n  one <b>two</b>\n\n three</p><!-- c -->\n<pre> x\n  y </pre><style> a { b: c } </style>\n<script src=\"x.js\"></script>\n";
        assert_eq!(
            html(page).unwrap(),
            "<!DOCTYPE html> <p title=\"a  > b\"> one <b>two</b> three</p> <pre> x\n  y </pre><style>a{b: c}</style> <script src=\"x.js\"></script>"
        );
    }
}
